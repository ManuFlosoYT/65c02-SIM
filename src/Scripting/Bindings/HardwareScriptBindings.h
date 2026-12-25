#pragma once

namespace Core {
class Emulator;
}

namespace System::Hardware::Scripting::Lang {
class BuiltinRegistry;
}

namespace Hardware {

class HardwareScriptBindings {
public:
    static void Register(
        System::Hardware::Scripting::Lang::BuiltinRegistry& registry,
        Core::Emulator& emu
    );
};

} // namespace Hardware
