#include "Scripting/Bindings/ExecutionScriptBindings.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <variant>

#include "Hardware/Core/Emulator/Emulator.h"
#include "Scripting/Bindings/BindingArgHelpers.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/Value.h"

namespace Hardware {

using System::Hardware::Scripting::Lang::BuiltinRegistry;
using System::Hardware::Scripting::Lang::Value;

void ExecutionScriptBindings::Register(
    BuiltinRegistry& registry,
    Core::Emulator& emu,
    const std::atomic<bool>* abortFlag
) {
    registry.define("emu.pause", [&emu](std::span<const Value>) -> Value {
        emu.Pause();
        return std::monostate{};
    });

    registry.define("emu.resume", [&emu](std::span<const Value>) -> Value {
        emu.Resume();
        return std::monostate{};
    });

    registry.define("emu.reset", [&emu](std::span<const Value>) -> Value {
        emu.Reset();
        auto& cpu = emu.GetCPU();
        auto& bus = emu.GetMem();
        const uint16_t low = bus.Read(0xFFFC);
        const uint16_t high = bus.Read(0xFFFD);
        cpu.PC = static_cast<uint16_t>(low | (high << 8));
        cpu.UpdatePagePtr(bus);
        return std::monostate{};
    });

    registry.define("emu.step", [&emu, abortFlag](std::span<const Value>) -> Value {
        if (ScriptingBindings::isAborted(abortFlag)) {
            throw std::runtime_error("Script aborted");
        }
        emu.Step<true>();
        while (emu.GetCPU().remainingCycles > 0) {
            if (ScriptingBindings::isAborted(abortFlag)) {
                throw std::runtime_error("Script aborted");
            }
            emu.Step<true>();
        }
        return std::monostate{};
    });

    registry.define("emu.wait_cycles", [&emu, abortFlag](std::span<const Value> args) -> Value {
        const auto cyclesOpt = ScriptingBindings::tryGetInt(args, 0);
        if (!cyclesOpt.has_value()) {
            return std::monostate{};
        }
        const int64_t cycles = *cyclesOpt;
        if (cycles <= 0) {
            return std::monostate{};
        }

        const uint64_t targetCycles = emu.GetTotalCycles() + static_cast<uint64_t>(cycles);
        const bool cycleAccurate = emu.IsCycleAccurate();
        static constexpr uint64_t kMaxChunk = 4096ULL;

        while (emu.GetTotalCycles() < targetCycles) {
            if (ScriptingBindings::isAborted(abortFlag) || emu.IsHalted()) {
                throw std::runtime_error("Script aborted or Emulator halted");
            }
            const uint64_t rem = targetCycles - emu.GetTotalCycles();
            const uint64_t maxSteps = cycleAccurate ? rem : std::max<uint64_t>(rem / 7ULL, 1ULL);
            const int chunk = static_cast<int>(std::min(maxSteps, kMaxChunk));
            if (emu.StepBatch(chunk) < chunk) {
                break;
            }
        }
        return std::monostate{};
    });

    registry.define("emu.wait_instructions", [&emu, abortFlag](std::span<const Value> args) -> Value {
        const auto instsOpt = ScriptingBindings::tryGetInt(args, 0);
        if (!instsOpt.has_value()) {
            return std::monostate{};
        }
        const int64_t insts = *instsOpt;
        if (insts <= 0) {
            return std::monostate{};
        }

        const uint64_t targetInsts = emu.GetTotalInstructions() + static_cast<uint64_t>(insts);
        static constexpr uint64_t kMaxChunk = 4096ULL;

        while (emu.GetTotalInstructions() < targetInsts) {
            if (ScriptingBindings::isAborted(abortFlag) || emu.IsHalted()) {
                throw std::runtime_error("Script aborted or Emulator halted");
            }
            const uint64_t rem = targetInsts - emu.GetTotalInstructions();
            const int chunk = static_cast<int>(std::min(rem, kMaxChunk));
            if (emu.StepBatch(chunk) < chunk) {
                break;
            }
        }
        return std::monostate{};
    });
}

} // namespace Hardware
