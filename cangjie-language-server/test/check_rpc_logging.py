# Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
# This source file is part of the Cangjie project, licensed under Apache-2.0
# with Runtime Library Exception.
#
# See https://cangjie-lang.cn/pages/LICENSE for license information.

"""Run with python test/check_rpc_logging.py <path to LSPServer> in the SDK environment."""

import json
import os
from pathlib import Path
import select
import signal
import stat
import subprocess
import sys
import tempfile


def frame(body):
    return f"Content-Length: {len(body)}\r\n\r\n".encode() + body


def check_creation_mode(path):
    # A new log should inherit the same umask and directory defaults as a normal file.
    reference = path.with_suffix(".reference")
    reference.touch()
    assert stat.S_IMODE(path.stat().st_mode) == stat.S_IMODE(reference.stat().st_mode)


def check(server, enabled, crash_reporting, link=None):
    # A request before initialization returns an error with the original ID.
    # The ID must survive on the wire but must not appear in the transport log.
    source = "UNSAVED_DOCUMENT_MARKER"
    request_id = "PRIVATE_REQUEST_ID"
    document = {"jsonrpc": "2.0", "method": "textDocument/didOpen",
                "params": {"textDocument": {"languageId": "Cangjie", "version": 1,
                                             "uri": "file:///example.cj", "text": source}}}
    request = {"jsonrpc": "2.0", "id": request_id, "method": "textDocument/hover", "params": {}}
    invalid = {"jsonrpc": "2.0", "params": {"contents": source}}
    bodies = [json.dumps(item).encode() for item in (document, invalid, request)]
    bodies.insert(1, b'{"text":"PARSE_ERROR_MARKER')
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        log = root / "log.txt"
        crash_dir = root / ".log"
        if link:
            target = root / "existing.log"
            target.write_bytes(b"previous entry\n")
            link(target, log)
            if os.name == "posix":
                target.chmod(0o640)
            if sys.platform.startswith("linux"):
                reports = root / "reports"
                reports.mkdir()
                reports.chmod(0o750)
                crash_dir.symlink_to(reports, target_is_directory=True)
        args = [server, f"--log-path={root}"]
        if enabled:
            args.append("--enable-log=true")
        if crash_reporting:
            args.append("-V")
        run = subprocess.run(args, cwd=root, input=b"".join(map(frame, bodies)),
                             capture_output=True, timeout=20)
        assert run.returncode == 0, f"Unexpected exit code {run.returncode}"
        assert request_id.encode() in run.stdout, "No response to the test request"
        dump = crash_dir / "crash.dump"
        messages = crash_dir / "messageInfo.txt"
        kernel = crash_dir / "kernelLog.txt"
        assert not dump.exists() and not messages.exists() and not kernel.exists()
        assert log.exists() == enabled
        if link:
            assert log.samefile(target)
            assert target.read_bytes().startswith(b"previous entry\n")
            if os.name == "posix":
                assert stat.S_IMODE(target.stat().st_mode) == 0o640
        elif enabled and os.name == "posix":
            check_creation_mode(log)
        if sys.platform.startswith("linux") and crash_reporting and not link:
            assert not crash_dir.exists()
        if enabled:
            data = log.read_bytes()
            assert b"Received RPC bytes:" in data and b"Sent RPC bytes:" in data
            assert b"Invalid JSON at byte" in data
            assert b"No method and no response ID" in data
        for path in root.rglob("*"):
            if not path.is_file():
                continue
            data = path.read_bytes()
            for marker in (source, request_id, "PARSE_ERROR_MARKER"):
                assert marker.encode() not in data, f"RPC data leaked into {path.name}"


def check_clean_exit(server):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        subprocess.run([server, "-V", f"--log-path={root}"], cwd=root, input=b"", check=True, timeout=20)
        assert not (root / ".log").exists()


def check_crash(server, sig, rotate, negative=None, empty_path=False):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        reports = root / "reports"
        reports.mkdir()
        reports.chmod(0o750)
        log_dir = root / ".log"
        if negative == "symlink":
            log_dir.symlink_to(reports, target_is_directory=True)
        elif negative is None and not empty_path:
            log_dir.mkdir()
            log_dir.chmod(0o750)
        args = [server, "-V"]
        if negative != "missing-log-path":
            args.append("--log-path=" if empty_path else f"--log-path={root}")
        marker = b"PRIVATE_REQUEST_ID"
        body = b'{"jsonrpc":"2.0","id":"PRIVATE_REQUEST_ID","method":"textDocument/hover","params":{}}'
        dump = log_dir / "crash.dump"
        old_dump = log_dir / "old.dump"
        old_mode = None
        if negative is None and rotate:
            dump.write_bytes(b"old\n")
        with subprocess.Popen(args, cwd=root, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
            try:
                child.stdin.write(frame(body))
                child.stdin.flush()
                assert select.select([child.stdout], [], [], 20)[0], "LSP did not reply"
                assert child.poll() is None
                if negative is None and rotate:
                    dump.rename(old_dump)
                    old_mode = stat.S_IMODE(old_dump.stat().st_mode)
                    dump.write_bytes(b"current\n")
                    dump.chmod(0o640)
                elif negative is None:
                    assert not dump.exists()
                child.send_signal(sig)
                assert child.wait(timeout=20) == 1
                assert marker in child.stdout.read()
            finally:
                if child.poll() is None:
                    child.kill()
        if negative is not None:
            assert stat.S_IMODE(reports.stat().st_mode) == 0o750
            assert not any(reports.iterdir())
            if negative == "symlink":
                assert log_dir.is_symlink()
            else:
                assert not log_dir.exists()
            for name in ("crash.dump", "messageInfo.txt", "kernelLog.txt"):
                assert not list(root.rglob(name))
            return
        data = dump.read_bytes()
        assert sig.name.encode() in data and b"stack[0]:" in data
        if rotate:
            assert old_dump.read_bytes() == b"old\n"
            assert stat.S_IMODE(old_dump.stat().st_mode) == old_mode
            assert data.startswith(b"current\n")
        messages = log_dir / "messageInfo.txt"
        kernel = log_dir / "kernelLog.txt"
        for path in (dump, messages, kernel):
            assert path.is_file()
            assert stat.S_IMODE(path.stat().st_mode) == 0o600
        assert stat.S_IMODE(log_dir.stat().st_mode) == 0o700
        message_data = messages.read_bytes()
        kernel_data = kernel.read_bytes()
        assert f"Received RPC bytes: {len(body)}".encode() in message_data
        assert marker not in data + message_data + kernel_data


if __name__ == "__main__":
    binary = Path(sys.argv[1]).resolve(strict=True)
    check_clean_exit(binary)
    for logging in (False, True):
        for reporting in (False, True):
            check(binary, logging, reporting)
    check(binary, True, True, os.link)
    if os.name == "posix":
        check(binary, True, True, os.symlink)
    if sys.platform.startswith("linux"):
        check_crash(binary, signal.SIGSEGV, False)
        check_crash(binary, signal.SIGABRT, True)
        check_crash(binary, signal.SIGSEGV, False, empty_path=True)
        check_crash(binary, signal.SIGABRT, False, empty_path=True)
        for negative in ("symlink", "missing-log-path"):
            check_crash(binary, signal.SIGSEGV, False, negative)
            check_crash(binary, signal.SIGABRT, False, negative)
    print("RPC logging checks passed")
