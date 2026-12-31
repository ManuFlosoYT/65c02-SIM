#include "Scripting/Bindings/CpuScriptBindings.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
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

    auto bindRegister = [&registry](std::string_view name, auto getter, auto setter) {
        registry.define("emu.get_" + std::string(name), [getter](std::span<const Value>) -> Value {
            return static_cast<int64_t>(getter());
        });
        registry.define("emu.set_" + std::string(name), [setter](std::span<const Value> args) -> Value {
            const auto val = ScriptingBindings::tryGetInt(args, 0);
            if (!val.has_value()) {
                return std::monostate{};
            }
            setter(*val);
            return std::monostate{};
        });
    };

    bindRegister("pc", [&cpu]() { return cpu.PC; }, [&cpu, &bus](int64_t val) {
        cpu.PC = static_cast<uint16_t>(val);
        cpu.UpdatePagePtr(bus);
    });
    bindRegister("a", [&cpu]() { return cpu.A; }, [&cpu](int64_t val) { cpu.A = static_cast<uint8_t>(val); });
    bindRegister("x", [&cpu]() { return cpu.X; }, [&cpu](int64_t val) { cpu.X = static_cast<uint8_t>(val); });
    bindRegister("y", [&cpu]() { return cpu.Y; }, [&cpu](int64_t val) { cpu.Y = static_cast<uint8_t>(val); });
    bindRegister("sp", [&cpu]() { return cpu.SP; }, [&cpu](int64_t val) { cpu.SP = static_cast<uint16_t>(val); });
    bindRegister("status", [&cpu]() { return cpu.GetStatus(); }, [&cpu](int64_t val) {
        cpu.SetStatus(static_cast<uint8_t>(val));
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
