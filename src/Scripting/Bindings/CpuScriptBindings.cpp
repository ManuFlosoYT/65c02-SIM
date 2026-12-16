#include "Scripting/Bindings/CpuScriptBindings.h"

#include <cstdint>
#include <span>
#include <variant>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Scripting/Bindings/BindingArgHelpers.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/Value.h"

namespace Hardware {

using System::Hardware::Scripting::Lang::BuiltinRegistry;
using System::Hardware::Scripting::Lang::Value;

void CpuScriptBindings::Register(BuiltinRegistry& registry, Core::Emulator& emu) {
    auto& cpu = emu.GetCPU();
    auto& bus = emu.GetMem();

    registry.define("emu.get_pc", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.PC);
    });

    registry.define("emu.set_pc", [&cpu, &bus](std::span<const Value> args) -> Value {
        const auto pc = ScriptingBindings::tryGetInt(args, 0);
        if (!pc.has_value()) {
            return std::monostate{};
        }
        cpu.PC = static_cast<uint16_t>(*pc);
        cpu.UpdatePagePtr(bus);
        return std::monostate{};
    });

    registry.define("emu.get_a", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.A);
    });

    registry.define("emu.set_a", [&cpu](std::span<const Value> args) -> Value {
        const auto val = ScriptingBindings::tryGetInt(args, 0);
        if (!val.has_value()) {
            return std::monostate{};
        }
        cpu.A = static_cast<uint8_t>(*val);
        return std::monostate{};
    });

    registry.define("emu.get_x", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.X);
    });

    registry.define("emu.set_x", [&cpu](std::span<const Value> args) -> Value {
        const auto val = ScriptingBindings::tryGetInt(args, 0);
        if (!val.has_value()) {
            return std::monostate{};
        }
        cpu.X = static_cast<uint8_t>(*val);
        return std::monostate{};
    });

    registry.define("emu.get_y", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.Y);
    });

    registry.define("emu.set_y", [&cpu](std::span<const Value> args) -> Value {
        const auto val = ScriptingBindings::tryGetInt(args, 0);
        if (!val.has_value()) {
            return std::monostate{};
        }
        cpu.Y = static_cast<uint8_t>(*val);
        return std::monostate{};
    });

    registry.define("emu.get_sp", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.SP);
    });

    registry.define("emu.set_sp", [&cpu](std::span<const Value> args) -> Value {
        const auto val = ScriptingBindings::tryGetInt(args, 0);
        if (!val.has_value()) {
            return std::monostate{};
        }
        cpu.SP = static_cast<uint16_t>(*val);
        return std::monostate{};
    });

    registry.define("emu.get_status", [&cpu](std::span<const Value>) -> Value {
        return static_cast<int64_t>(cpu.GetStatus());
    });

    registry.define("emu.set_status", [&cpu](std::span<const Value> args) -> Value {
        const auto val = ScriptingBindings::tryGetInt(args, 0);
        if (!val.has_value()) {
            return std::monostate{};
        }
        cpu.SetStatus(static_cast<uint8_t>(*val));
        return std::monostate{};
    });

    registry.define("emu.trigger_irq", [&emu](std::span<const Value>) -> Value {
        emu.TriggerIRQ();
        return std::monostate{};
    });

    registry.define("emu.trigger_nmi", [&emu](std::span<const Value>) -> Value {
        emu.TriggerNMI();
        return std::monostate{};
    });
}

} // namespace Hardware
