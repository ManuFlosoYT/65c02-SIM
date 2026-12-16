#include "Scripting/EmulatorScriptBindings.h"

#include <atomic>

#include "Scripting/Bindings/CpuScriptBindings.h"
#include "Scripting/Bindings/ExecutionScriptBindings.h"
#include "Scripting/Bindings/HardwareScriptBindings.h"
#include "Scripting/Bindings/MemoryScriptBindings.h"

namespace Hardware {

void EmulatorScriptBindings::Register(
    System::Hardware::Scripting::Lang::BuiltinRegistry& registry,
    Core::Emulator& emu,
    const std::atomic<bool>* abortFlag
) {
    ExecutionScriptBindings::Register(registry, emu, abortFlag);
    MemoryScriptBindings::Register(registry, emu);
    CpuScriptBindings::Register(registry, emu);
    HardwareScriptBindings::Register(registry, emu);
}

} // namespace Hardware
