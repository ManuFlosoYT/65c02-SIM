#include "Scripting/Bindings/HardwareScriptBindings.h"

#include <cstdint>
#include <span>
#include <variant>

#include "Hardware/Core/BreakpointManager.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Scripting/Bindings/BindingArgHelpers.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/Value.h"

namespace Hardware {

using System::Hardware::Scripting::Lang::BuiltinRegistry;
using System::Hardware::Scripting::Lang::Value;

void HardwareScriptBindings::Register(BuiltinRegistry& registry, Core::Emulator& emu) {
    registry.define("emu.clear_breakpoints", [&emu](std::span<const Value>) -> Value {
        emu.GetBreakpointManager().ClearAll();
        return std::monostate{};
    });

    registry.define("emu.add_breakpoint", [](std::span<const Value>) -> Value {
        return static_cast<int64_t>(1);
    });

    registry.define("emu.set_gpu_enabled", [&emu](std::span<const Value> args) -> Value {
        const auto enabled = ScriptingBindings::tryGetBool(args, 0);
        if (!enabled.has_value()) {
            return std::monostate{};
        }
        emu.SetGPUEnabled(*enabled);
        return std::monostate{};
    });

    registry.define("emu.set_cycle_accurate", [&emu](std::span<const Value> args) -> Value {
        const auto enabled = ScriptingBindings::tryGetBool(args, 0);
        if (!enabled.has_value()) {
            return std::monostate{};
        }
        emu.SetCycleAccurate(*enabled);
        return std::monostate{};
    });

    registry.define("emu.set_sd_enabled", [&emu](std::span<const Value> args) -> Value {
        const auto enabled = ScriptingBindings::tryGetBool(args, 0);
        if (!enabled.has_value()) {
            return std::monostate{};
        }
        emu.SetSDEnabled(*enabled);
        return std::monostate{};
    });

    registry.define("emu.set_key_pressed", [](std::span<const Value>) -> Value {
        return std::monostate{};
    });
}

} // namespace Hardware
