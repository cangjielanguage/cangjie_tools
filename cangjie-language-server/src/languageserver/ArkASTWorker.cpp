// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "ArkASTWorker.h"
#include <pthread.h>
#include "ArkAST.h"
#include "cangjie/Parse/Parser.h"
#include "capabilities/diagnostic/LSPDiagObserver.h"
#include "logger/Logger.h"

using namespace Cangjie;
namespace {
// The files of cjlibs only support SemanticTokens and Definition.
std::set<std::string> cjlibSupportFeatures = {"SemanticTokens", "Definition"};
std::set<std::string> hierarchyIgnoreRequest = {"SubTypes", "SuperTypes", "OnIncomingCalls", "OnOutgoingCalls"};
}
namespace ark {
ArkASTWorker *ArkASTWorker::Create(AsyncTaskRunner &asyncTaskRunner, Semaphore &semaphore, Callbacks *c)
{
    auto worker = new (std::nothrow) ArkASTWorker(semaphore, c);
    if (worker == nullptr) {
        return nullptr;
    }
    auto task = [worker]() { worker->Run(); };
    asyncTaskRunner.RunAsync("worker:", std::move(task), worker);

    return worker;
}

ArkASTWorker::ArkASTWorker(Semaphore &semaphore, Callbacks *c) : barrier(semaphore), done(false), callback(c) {}

ArkASTWorker::~ArkASTWorker() {}

void ArkASTWorker::Update(const ParseInputs &inputs, NeedDiagnostics needDiag)
{
    Trace::Log("ArkASTWorker::Update in.");
    std::string taskName = "Update " + inputs.fileName;

    auto task = [this, inputs]() mutable {
        std::string realName = inputs.fileName;
        if (inputs.forceRebuild) {
            std::stringstream log;
            // Check whether the newly opened file is in the current project.
            if (CompilerCangjieProject::GetInstance()->GetCangjieFileKind(realName).first == CangjieFileKind::MISSING) {
                return;
            }
            // ast is not in cache, need to compile separately
            CompilerCangjieProject::GetInstance()->CompilerOneFile(realName, inputs.contents);
        }

        std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(realName);
        callback->ReadyForDiagnostics(realName, inputs.version, diagnostics);
    };

    StartTask(taskName, std::move(task), needDiag, "");
}

void ArkASTWorker::Run()
{
    isRun = true;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex);
            for (auto dl = ScheduleLocked(); !dl.Expired(); dl = ScheduleLocked()) {
                if (done && requests.empty()) {
                    return;
                }
                Wait(lock, requestsCV, dl, [this] { return done || !requests.empty(); });
            }

            currentRequest = requests.front();
            requests.pop_front();
        }
        {
            std::unique_lock<Semaphore> sLock(barrier, std::try_to_lock);
            if (!sLock.owns_lock()) {
                sLock.lock();
            }
            currentRequest.action();
        }
    }
}

Deadline ArkASTWorker::ScheduleLocked()
{
    if (requests.empty()) {
        return Deadline::Infinity();
    }

    while (ShouldSkipHeadLocked()) {
        Logger &logger = Logger::Instance();
        logger.LogMessage(MessageType::MSG_INFO, "ASTWorker skipping " + requests.front().name);
        requests.pop_front();
    }
    return Deadline::Zero();
}

bool ArkASTWorker::ShouldSkipHeadLocked() const
{
    auto next = requests.begin();
    NeedDiagnostics updateType = next->updateType;
    ++next;

    if (next == requests.end()) {
        return false;
    }
    // The other way an update can be live is if its diagnostics might be used.
    switch (updateType) {
        case NeedDiagnostics::YES:
            return false; // Always used.
        case NeedDiagnostics::NO:
            return true; // Always dead.
        case NeedDiagnostics::AUTO:
            if (next->updateType == NeedDiagnostics::AUTO) {
                return true; // Prefer later diagnostics.
            }
            return false;
        default:
            return false;
    }
}

void ArkASTWorker::Stop() noexcept
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        done = true;
        requestsCV.notify_all();
    }
}

void ArkASTWorker::StartTask(std::string name, std::function<void()> task,
    NeedDiagnostics needDiag, std::string filePath)
{
    {
        std::lock_guard<std::mutex> lock(mutex);

        if (name != "SemanticTokens" && name != "DocumentSymbol") {
            requests.erase(
                std::remove_if(requests.begin(), requests.end(), [&name, &filePath](const Request& req) {
                    return req.name == name && req.filePath == filePath;
                }),
                requests.end()
            );
        }

        // Allow this request to be cancelled if invalidated.
        requests.push_back({std::move(task), std::move(name), filePath, needDiag});
    }
    requestsCV.notify_all();
}

void ArkASTWorker::RunWithAST(const std::string &name,
    const std::string &file,
    std::function<void(InputsAndAST)> action,
    NeedDiagnostics needDiag)
{
    if (IsInCjlibDir(file) && cjlibSupportFeatures.find(name) == cjlibSupportFeatures.end()) {
        return;
    }

    if (name == "DocumentLink") {
        std::unique_lock<std::mutex> lock(editMutex);
        this->onEditName = file;
    }

    StartTask(name, CreateASTTask(name, file, std::move(action)), needDiag, file);
}

void ArkASTWorker::PublishSemanticTokenDiagnostics(const std::string &file, int64_t version, ArkAST *ast)
{
    if (FileUtil::FileExist(file)) {
        if (ast && ast->file && ast->packageInstance &&
            ast->packageInstance->package) {
            CompilerCangjieProject::GetInstance()->AnalyzeUnusedSymbolsForFile(
                file, *ast->file, *ast->packageInstance->package.get());
        }
        std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(file);
        callback->ReadyForDiagnostics(file, version, diagnostics);
    } else {
        callback->ReadyForDiagnostics(file, version, {});
    }
}

std::function<void()> ArkASTWorker::CreateASTTask(const std::string &name, const std::string &file,
    std::function<void(InputsAndAST)> action)
{
    return [this, file, action = std::move(action), name]() mutable {
        bool needReParser = this->callback->NeedReParser(file);
        bool useASTCache = true;
        ParseInputs inputs;
        inputs.fileName = file;
        inputs.contents = this->callback->GetContentsByFile(file);
        inputs.version = this->callback->GetVersionByFile(file);
        if (needReParser) {
            std::vector<TextDocumentContentChangeEvent> contentChanges;
            // Do incremental build for defined file first
            if (this->callback->isRenameDefined && this->callback->NeedReParser(this->callback->path) &&
                this->callback->path != file) {
                // LCOV_EXCL_START
                CompilerCangjieProject::GetInstance()->CompilerOneFile(
                    this->callback->path, this->callback->GetContentsByFile(this->callback->path));
                this->callback->UpdateDocNeedReparse(this->callback->path,
                    this->callback->GetVersionByFile(this->callback->path), false);
                this->callback->isRenameDefined = false;
                this->callback->path = "";
                // LCOV_EXCL_STOP
            }
            CompilerCangjieProject::GetInstance()->CompilerOneFile(file, this->callback->GetContentsByFile(file));
            this->callback->UpdateDocNeedReparse(file, inputs.version, false);
            std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(file);
            callback->ReadyForDiagnostics(file, inputs.version, diagnostics);
            useASTCache = false;
        }
        if (hierarchyIgnoreRequest.find(name) == hierarchyIgnoreRequest.end() &&
            (!CompilerCangjieProject::GetInstance()->FileHasSemaCache(file) ||
                CompilerCangjieProject::GetInstance()->CheckNeedCompiler(file))) {
            CompilerCangjieProject::GetInstance()->IncrementOnePkgCompile(file, inputs.contents);
            std::vector<DiagnosticToken> diagnostics = callback->GetDiagsOfCurFile(file);
            callback->ReadyForDiagnostics(file, inputs.version, diagnostics);
            useASTCache = false;
        }
        ArkAST *ast = CompilerCangjieProject::GetInstance()->GetArkAST(file);
        // Run the user-provided action.
        std::string curOnEditName = file;
        {
            std::unique_lock<std::mutex> lock(editMutex);
            curOnEditName = this->onEditName;
        }
        if (name == "SemanticTokens") {
            PublishSemanticTokenDiagnostics(file, inputs.version, ast);
        }
        action(InputsAndAST{inputs, ast, curOnEditName, useASTCache});
    };
}

void ArkASTWorker::RunWithASTCache(
    const std::string &name, const std::string &file, Position pos, std::function<void(InputsAndAST)> action)
{
    if (IsInCjlibDir(file)) {
        return;
    }

    auto task = [this, action = std::move(action), file, pos, name]() mutable {
        DoCompletionWithASTCache(name, file, pos, std::move(action));
        if (Options::GetInstance().IsOptionSet("test")) {
            return;
        }
        {
            std::unique_lock<std::mutex> lock(completionMtx);
            if (waitingCompletionTask != nullptr) {
                std::thread thread(std::move(waitingCompletionTask));
                waitingCompletionTask = nullptr;
                thread.detach();
            } else {
                isCompleteRunning = false;
            }
        }
    };

    if (Options::GetInstance().IsOptionSet("test")) {
        std::thread thread(std::move(task));
        thread.join();
    } else {
        // LCOV_EXCL_START
        std::unique_lock<std::mutex> lock(completionMtx);
        if (isCompleteRunning) {
            waitingCompletionTask = std::move(task);
        } else {
            lock.unlock();
            std::thread thread(std::move(task));
            thread.detach();
        }
        // LCOV_EXCL_STOP
    }
}

int ArkASTWorker::GetFileIDForCompletion(const std::string &file) const
{
    auto *project = CompilerCangjieProject::GetInstance();
    if (Options::GetInstance().IsOptionSet("test")) {
        auto fileID = project->GetFileID(file);
        if (fileID && *fileID != 0) {
            return static_cast<int>(*fileID);
        }
    }
    // A shared source can still have a semantic AST after its package cache misses.
    std::lock_guard<std::recursive_mutex> lock(project->fileCacheMtx);
    int cachedID = project->GetFileIDForCompete(file);
    return cachedID > 0 ? cachedID : -1;
}

bool ArkASTWorker::ParseAndInvokeWithASTCache(const std::string &name,
    const std::string &file,
    Position pos,
    const ParseInputs &inputs,
    const std::function<void(InputsAndAST)> &action)
{
    bool needReParser = this->callback->NeedReParser(file);
    this->callback->UpdateDocNeedReparse(file, inputs.version, needReParser);
    CompilerCangjieProject::GetInstance()->ParseOneFile(
        file, this->callback->GetContentsByFile(file), pos, name);
    ArkAST *ast = CompilerCangjieProject::GetInstance()->GetParseArkAST(name, file);
    if (!ast) { return false; }
    {
        std::unique_lock<std::recursive_mutex> lck(CompilerCangjieProject::GetInstance()->fileCacheMtx);
        ArkAST *astCache = CompilerCangjieProject::GetInstance()->GetArkAST(file);
        if (!astCache) {
            return false;
        }
        ast->semaCache = astCache;
        action(InputsAndAST{inputs, ast, "", false});
    }
    CompilerCangjieProject::GetInstance()->ClearParseCache(name);
    // LCOV_EXCL_START
    if (CompilerCangjieProject::GetUseDB()) {
        lsp::BackgroundIndexDB *indexDB = CompilerCangjieProject::GetInstance()->GetBgIndexDB();
        if (!indexDB) {
            return false;
        }
        indexDB->EraseThreadCache();
    }
    // LCOV_EXCL_STOP
    return true;
}
void ArkASTWorker::DoCompletionWithASTCache(
    const std::string &name, const std::string &file, Position pos, std::function<void(InputsAndAST)> action)
{
    if (!Options::GetInstance().IsOptionSet("test")) {
        std::unique_lock<std::mutex> lock(completionMtx);
        isCompleteRunning = true;
    }
    auto inputs =
        ParseInputs(file, this->callback->GetContentsByFile(file), this->callback->GetVersionByFile(file));
    std::string absName = Cangjie::FileUtil::Normalize(file);
    auto fullPkgName = CompilerCangjieProject::GetInstance()->GetFullPkgName(file);
    auto cacheKey = CompilerCangjieProject::GetInstance()->GetCacheKeyForFile(file);
    bool shouldIncrementCompile = !CompilerCangjieProject::GetInstance()->pLRUCache->HasCache(cacheKey);
    if (shouldIncrementCompile) {
        CompilerCangjieProject::GetInstance()->IncrementOnePkgCompile(absName, inputs.contents);
    }

    if (!IsFromCIMap(fullPkgName) && !IsFromCIMapNotInSrc(cacheKey)) {
        return;
    }
    int fileID = GetFileIDForCompletion(file);
    if (fileID == -1) {
        std::unique_lock<std::mutex> lock(completionMtx);
        isCompleteRunning = false;
        return;
    }
    pos.fileID = static_cast<unsigned int>(fileID);
    std::vector<TextDocumentContentChangeEvent> contentChanges;
    ParseAndInvokeWithASTCache(name, file, pos, inputs, action);
}

AsyncTaskRunner::AsyncTaskRunner() : inFlightTasks(0) {}

AsyncTaskRunner::~AsyncTaskRunner() noexcept { Wait(); }

void AsyncTaskRunner::Wait(const Deadline &deadline) const
{
    std::unique_lock<std::mutex> lock(mutex);
    ark::Wait(lock, tasksReachedZero, deadline, [this] { return inFlightTasks == 0; });
}

void AsyncTaskRunner::RunAsync(const std::string &name, std::function<void()> action, ArkASTWorker *worker)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        ++inFlightTasks;
    }
#ifndef __APPLE__
    auto task = [name, action = std::move(action), worker, this]() mutable {
        action();
        // Make sure function stored by ThreadFunc is destroyed before Cleanup runs.
        if (worker) {
            delete worker;
            worker = nullptr;
        }
        action = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex);
            --inFlightTasks;
            if (!inFlightTasks) {
                tasksReachedZero.notify_all();
            }
        }
    };
    std::thread thread(std::move(task));
    thread.detach();
#else
    auto *data = new ThreadData();
    data->worker = worker;
    data->runner = this;
    data->action = std::move(action);
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, CONSTANTS::MAC_THREAD_STACK_SIZE);
    pthread_create(&thread, &attr, thread_routine, data);
    int waitTime = 1000;
    while (!worker->GetStatus()) {
        usleep(waitTime);
    }
    pthread_detach(thread);
#endif
}
} // namespace ark
