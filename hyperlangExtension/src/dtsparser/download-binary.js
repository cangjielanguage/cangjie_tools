// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

const fs = require('fs');
const path = require('path');
const https = require('https');
const crypto = require('crypto');
const { URL } = require('url');
const { HttpsProxyAgent } = require('https-proxy-agent');

const RELEASE_TAG = 'v0.4.0';
const BINARY_URLS = {
    linux: 'https://gitcode.com/Cangjie-TPC/cjbind/releases/download/v0.4.0/cjbind-linux-x64-static',
    win32: 'https://gitcode.com/Cangjie-TPC/cjbind/releases/download/v0.4.0/cjbind-windows-x64-static.exe',
    darwin: 'https://gitcode.com/Cangjie-TPC/cjbind/releases/download/v0.4.0/cjbind-darwin-arm64-static'
};
const BINARY_SHA256 = {
    linux: 'ff31f0e6dcda80af1f92a78977cb28bd429ad56314fe2a6f8d904766e2c1a0f7',
    win32: 'f6a69ca51a2d012bb0edc9082a40fc35796183f06fd84ce4f7c10c996f7600e9',
    darwin: '519944ff7a03e732fb9f891663e912957290199618c733031980576c947bb52d'
};
const ALLOWED_DOWNLOAD_HOSTS = new Set(['gitcode.com', 'file-cdn.gitcode.com']);


const BIN_DIR = path.resolve(__dirname, './node_modules/.bin');
const BINARY_NAME = process.platform === 'win32' ? 'cjbind.exe' : 'cjbind';
const DOWNLOAD_FILE = path.resolve(BIN_DIR, BINARY_NAME);

if (!fs.existsSync(BIN_DIR)) fs.mkdirSync(BIN_DIR, { recursive: true });

const platform = process.platform;
const binaryUrl = BINARY_URLS[platform];
if (!binaryUrl) {
    console.error(`unsupported system: ${platform}`);
    process.exit(1);
}

function isAllowedDownloadUrl(url) {
    try {
        const parsed = new URL(url);
        return parsed.protocol === 'https:' && ALLOWED_DOWNLOAD_HOSTS.has(parsed.hostname);
    } catch (_) {
        return false;
    }
}

function removePartialFile() {
    try {
        if (fs.existsSync(DOWNLOAD_FILE)) {
            fs.unlinkSync(DOWNLOAD_FILE);
        }
    } catch (_) {
        // Ignore cleanup errors and preserve the original failure.
    }
}

if (!isAllowedDownloadUrl(binaryUrl)) {
    console.error(`unsupported download URL: ${binaryUrl}`);
    process.exit(1);
}

console.log(`download ${RELEASE_TAG} binary (${platform}): ${binaryUrl} to ${DOWNLOAD_FILE}`);

const writeStream = fs.createWriteStream(DOWNLOAD_FILE);
let redirectCount = 0;
let downloadCompleted = false;

function failDownload(message) {
    writeStream.destroy();
    removePartialFile();
    console.error(message);
    process.exit(1);
}

function verifyDownload() {
    const actualHash = crypto.createHash('sha256').update(fs.readFileSync(DOWNLOAD_FILE)).digest('hex');
    const expectedHash = BINARY_SHA256[platform];
    if (actualHash !== expectedHash) {
        console.error(`download failed: sha256 mismatch (expected ${expectedHash}, got ${actualHash})`);
        removePartialFile();
        process.exit(1);
    }
    fs.chmodSync(DOWNLOAD_FILE, 0o755);
    console.log(`write success: ${DOWNLOAD_FILE}`);
}

function fetchUrl(currentUrl, options = {}) {

    const { token, timeout = 300000, maxRedirects = 5 } = options;

    if (!isAllowedDownloadUrl(currentUrl)) {
        failDownload(`download failed: disallowed URL ${currentUrl}`);
        return;
    }

    const requestOptions = {
        timeout,
        headers: {}
    };

    const proxyUrl = process.env.HTTP_PROXY || process.env.HTTPS_PROXY
    if (proxyUrl) {
        requestOptions.agent = new HttpsProxyAgent(proxyUrl);
    }

    if (token) {
        requestOptions.headers.Authorization = `token ${token}`;
    }

    https.get(currentUrl, requestOptions, (res) => {
        switch (res.statusCode) {
            case 301:
            case 302: {
                redirectCount++;
                if (redirectCount > maxRedirects) {
                    failDownload(`download failed, after (${maxRedirects}) times.`);
                    return;
                }

                // 从响应头获取新的重定向 URL
                const location = res.headers.location;
                if (!location) {
                    failDownload('download failed:302, response has no redirect location.');
                    return;
                }

                const redirectUrl = new URL(location, currentUrl).toString();
                if (!isAllowedDownloadUrl(redirectUrl)) {
                    failDownload(`download failed: disallowed redirect URL ${redirectUrl}`);
                    return;
                }

                res.resume();
                console.log(`redirect (${res.statusCode}), to ${redirectUrl}`);
                fetchUrl(redirectUrl);
                break;
            }

            case 200: {
                console.log(`begin downd: ${currentUrl}`);
                const totalSize = parseInt(res.headers['content-length'], 10) || 0;
                let downloadedSize = 0;
                console.log(`file size:${totalSize ? (totalSize / 1024 / 1024).toFixed(2) + ' MB' : 'unknown'}`);

                res.on('data', (chunk) => {
                    downloadedSize += chunk.length;
                    if (totalSize) {
                        const progress = (downloadedSize / totalSize) * 100;
                        process.stdout.write(`\rdownload progress:${progress.toFixed(2)}%(${(downloadedSize / 1024 / 1024).toFixed(2)} MB)`);
                    }
                });

                downloadCompleted = true;
                res.pipe(writeStream);
                break;
            }

            default: {
                failDownload(`download failed, status code: ${res.statusCode}, URL: ${currentUrl}`);
                break;
            }
        }
    })
        .on('error', (err) => {
            failDownload(`download error:${err.message}, URL: ${currentUrl}`);
        })
        .on('timeout', () => {
            failDownload(`download timeout (${timeout}ms), URL:${currentUrl}`);
        });
}

writeStream.on('close', () => {
    if (!downloadCompleted) {
        return;
    }
    process.stdout.write('\n');
    verifyDownload();
});

writeStream.on('error', (err) => {
    failDownload(`file write failed: ${err.message}`);
});

fetchUrl(binaryUrl)
