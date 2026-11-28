#pragma once

#include <atomic>

namespace Core {
class Emulator;
}

namespace System::Hardware::Scripting::Lang {
class Interpreter;
}

namespace Hardware {

class EmulatorScriptBindings {
public:
    static void Register(
        System::Hardware::Scripting::Lang::Interpreter& interp,
        Core::Emulator& emu,
        const std::atomic<bool>* abortFlag = nullptr
    );
};

} // namespace Hardware
