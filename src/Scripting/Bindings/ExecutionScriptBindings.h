#pragma once

#include <atomic>

namespace Core {
class Emulator;
}

namespace System::Hardware::Scripting::Lang {
class BuiltinRegistry;
}

namespace Hardware {

class ExecutionScriptBindings {
public:
    static void Register(
        System::Hardware::Scripting::Lang::BuiltinRegistry& registry,
        Core::Emulator& emu,
        const std::atomic<bool>* abortFlag = nullptr
    );
};

} // namespace Hardware
