#include "Scripting/Bindings/MemoryScriptBindings.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "Hardware/Core/Emulator/Emulator.h"
#include "Scripting/Bindings/BindingArgHelpers.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/Value.h"

namespace Hardware {

using System::Hardware::Scripting::Lang::BuiltinRegistry;
using System::Hardware::Scripting::Lang::Value;

void MemoryScriptBindings::Register(BuiltinRegistry& registry, Core::Emulator& emu) {
    auto& bus = emu.GetMem();

    registry.define("emu.write_mem", [&bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        const auto valOpt = ScriptingBindings::tryGetInt(args, 1);
        if (!addrOpt.has_value() || !valOpt.has_value()) {
            return std::monostate{};
        }
        const auto addr = static_cast<uint16_t>(*addrOpt);
        const auto val = static_cast<uint8_t>(*valOpt);
        bus.Write(addr, val);
        return std::monostate{};
    });

    registry.define("emu.read_mem", [&bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        if (!addrOpt.has_value()) {
            return std::monostate{};
        }
        const auto addr = static_cast<uint16_t>(*addrOpt);
        return static_cast<int64_t>(bus.Read(addr));
    });

    registry.define("emu.write_mem_direct", [&emu, &bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        const auto valOpt = ScriptingBindings::tryGetInt(args, 1);
        if (!addrOpt.has_value() || !valOpt.has_value()) {
            return std::monostate{};
        }
        const auto addr = static_cast<uint16_t>(*addrOpt);
        const auto val = static_cast<uint8_t>(*valOpt);
        emu.WaitUntilSafeToMutate();
        bus.WriteDirect(addr, val);
        return std::monostate{};
    });

    registry.define("emu.write_mem_block", [&bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        const auto* str = ScriptingBindings::tryGetString(args, 1);
        if (!addrOpt.has_value() || str == nullptr) {
            return std::monostate{};
        }
        auto addr = static_cast<uint16_t>(*addrOpt);
        for (const char c : *str) {
            bus.Write(addr++, static_cast<uint8_t>(c));
        }
        return std::monostate{};
    });

    registry.define("emu.write_mem_block_direct", [&emu, &bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        const auto* str = ScriptingBindings::tryGetString(args, 1);
        if (!addrOpt.has_value() || str == nullptr) {
            return std::monostate{};
        }
        auto addr = static_cast<uint16_t>(*addrOpt);
        emu.WaitUntilSafeToMutate();
        for (const char c : *str) {
            bus.WriteDirect(addr++, static_cast<uint8_t>(c));
        }
        return std::monostate{};
    });

    registry.define("emu.read_mem_block", [&bus](std::span<const Value> args) -> Value {
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 0);
        const auto sizeOpt = ScriptingBindings::tryGetInt(args, 1);
        if (!addrOpt.has_value() || !sizeOpt.has_value()) {
            return std::monostate{};
        }
        auto addr = static_cast<uint16_t>(*addrOpt);
        const auto size = static_cast<uint16_t>(*sizeOpt);

        std::string res;
        res.reserve(size);
        for (uint16_t i = 0; i < size; ++i) {
            res.push_back(static_cast<char>(bus.Read(addr++)));
        }
        return res;
    });

    registry.define("emu.load_bin", [&emu, &bus](std::span<const Value> args) -> Value {
        const auto* path = ScriptingBindings::tryGetString(args, 0);
        const auto addrOpt = ScriptingBindings::tryGetInt(args, 1);
        if (path == nullptr || !addrOpt.has_value()) {
            return false;
        }

        std::ifstream file(*path, std::ios::binary | std::ios::ate);
        if (!file) {
            return false;
        }
        const std::streamoff sz = file.tellg();
        if (sz < 0) {
            return false;
        }
        file.seekg(0);
        std::vector<char> buf(static_cast<std::size_t>(sz));
        if (!buf.empty() && !file.read(buf.data(), sz)) {
            return false;
        }

        emu.WaitUntilSafeToMutate();
        auto addr = static_cast<uint16_t>(*addrOpt);
        for (const char c : buf) {
            bus.WriteDirect(addr++, static_cast<uint8_t>(c));
        }
        return true;
    });
}

} // namespace Hardware
