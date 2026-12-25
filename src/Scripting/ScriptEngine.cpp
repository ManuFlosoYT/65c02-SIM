#include "Scripting/ScriptEngine.h"

#include <atomic>
#include <deque>
#include <exception>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "Hardware/Core/Emulator/Emulator.h"
#include "Scripting/EmulatorInterpreter.h"
#include "Scripting/EmulatorScriptBindings.h"
#include "Scripting/Lang/ScriptCompiler.h"
#include "Scripting/ScriptOutputBuffer.h"

using namespace Hardware;
using namespace System::Hardware::Scripting::Lang;

struct ScriptEngine::Impl {
    Core::Emulator* emulator = nullptr;
    ScriptOutputBuffer outputBuffer;
    std::unique_ptr<EmulatorInterpreter> interpreter;
    std::vector<std::unique_ptr<Stmt>> pendingStmts;
    std::mutex scriptMutex;
    std::atomic<bool> abortRequested{false};

    explicit Impl(Core::Emulator& emu) : emulator(&emu) {}

    void EnsureInitialized() {
        if (interpreter) {
            return;
        }
        interpreter = std::make_unique<EmulatorInterpreter>();
        interpreter->setContext(&emulator->GetCPU(), &emulator->GetMem());
        interpreter->setAbortFlag(&abortRequested);
        interpreter->setPrintHandler([this](const std::string& text) {
            outputBuffer.Append(text);
        });
        EmulatorScriptBindings::Register(interpreter->builtinRegistry(), *emulator, &abortRequested);
    }
};

ScriptEngine::ScriptEngine(Core::Emulator& emulator)
    : emulatorRef(emulator), pImpl(std::make_unique<Impl>(emulator)) {}

ScriptEngine::~ScriptEngine() {
    Stop();
}

std::deque<std::string> ScriptEngine::GetOutput() const {
    return pImpl->outputBuffer.Snapshot();
}

void ScriptEngine::ClearOutput() {
    pImpl->outputBuffer.Clear();
}

void ScriptEngine::AppendOutput(const std::string& text) {
    pImpl->outputBuffer.Append(text);
}

void ScriptEngine::SetMirrorToStdout(bool enabled) {
    pImpl->outputBuffer.SetMirrorToStdout(enabled);
}

bool ScriptEngine::LoadAndRun(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.good()) {
        return false;
    }

    std::string source((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    try {
        auto stmts = ScriptCompiler::compileProgram(source);

        Stop();

        {
            std::lock_guard<std::mutex> lock(pImpl->scriptMutex);
            pImpl->pendingStmts = std::move(stmts);
            hasPending.store(true, std::memory_order_release);
            pImpl->abortRequested = false;
            isRunning = true;
        }

        emulatorRef.Resume();
        return true;
    } catch (const std::exception& e) {
        AppendOutput(std::string("Script Parse Error: ") + e.what() + "\n");
        return false;
    }
}

void ScriptEngine::Stop() {
    if (pImpl) {
        pImpl->abortRequested = true;
    }
    isRunning = false;
}

void ScriptEngine::ExecutePendingScript() {
    std::vector<std::unique_ptr<Stmt>> stmts;
    {
        std::lock_guard<std::mutex> lock(pImpl->scriptMutex);
        if (!hasPending.load(std::memory_order_relaxed)) {
            return;
        }
        stmts = std::move(pImpl->pendingStmts);
        hasPending.store(false, std::memory_order_relaxed);
    }

    try {
        pImpl->EnsureInitialized();
        pImpl->interpreter->interpret(stmts);
    } catch (const std::exception& e) {
        if (!pImpl->abortRequested.load(std::memory_order_relaxed)) {
            AppendOutput(std::string("Runtime Error: ") + e.what() + "\n");
        }
    }

    isRunning = false;
}
