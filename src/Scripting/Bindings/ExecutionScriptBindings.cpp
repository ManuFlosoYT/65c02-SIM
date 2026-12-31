#include "Scripting/Bindings/ExecutionScriptBindings.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <variant>

#include "Hardware/Core/ByteUtils.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Scripting/Bindings/BindingArgHelpers.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/Value.h"

namespace Hardware {

using System::Hardware::Scripting::Lang::BuiltinRegistry;
using System::Hardware::Scripting::Lang::isAborted;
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
        const uint16_t low = bus.Read(kVectorReset);
        const uint16_t high = bus.Read(static_cast<Word>(kVectorReset + 1U));
        cpu.PC = ByteUtils::MakeWord(static_cast<Byte>(low), static_cast<Byte>(high));
        cpu.UpdatePagePtr(bus);
        return std::monostate{};
    });

    registry.define("emu.step", [&emu, abortFlag](std::span<const Value>) -> Value {
        if (isAborted(abortFlag)) {
            throw std::runtime_error("Script aborted");
        }
        emu.Step<true>();
        while (emu.GetCPU().remainingCycles > 0) {
            if (isAborted(abortFlag)) {
                throw std::runtime_error("Script aborted");
            }
            emu.Step<true>();
        }
        return std::monostate{};
    });

    auto runChunkedWait = [&emu, abortFlag](auto getCurrent, uint64_t target, auto computeMaxSteps) {
        static constexpr uint64_t kMaxChunk = 4096ULL;
        while (getCurrent() < target) {
            if (isAborted(abortFlag) || emu.IsHalted()) {
                throw std::runtime_error("Script aborted or Emulator halted");
            }
            const uint64_t rem = target - getCurrent();
            const int chunk = static_cast<int>(std::min(computeMaxSteps(rem), kMaxChunk));
            if (emu.StepBatch(chunk) < chunk) {
                break;
            }
        }
    };

    registry.define("emu.wait_cycles", [&emu, runChunkedWait](std::span<const Value> args) -> Value {
        const auto cyclesOpt = ScriptingBindings::tryGetInt(args, 0);
        if (!cyclesOpt.has_value() || *cyclesOpt <= 0) {
            return std::monostate{};
        }

        const uint64_t targetCycles = emu.GetTotalCycles() + static_cast<uint64_t>(*cyclesOpt);
        const bool cycleAccurate = emu.IsCycleAccurate();
        runChunkedWait(
            [&emu]() { return emu.GetTotalCycles(); },
            targetCycles,
            [cycleAccurate](uint64_t rem) {
                return cycleAccurate ? rem : std::max<uint64_t>(rem / kMaxInstructionCycles, 1ULL);
            });
        return std::monostate{};
    });

    registry.define("emu.wait_instructions", [&emu, runChunkedWait](std::span<const Value> args) -> Value {
        const auto instsOpt = ScriptingBindings::tryGetInt(args, 0);
        if (!instsOpt.has_value() || *instsOpt <= 0) {
            return std::monostate{};
        }

        const uint64_t targetInsts = emu.GetTotalInstructions() + static_cast<uint64_t>(*instsOpt);
        runChunkedWait(
            [&emu]() { return emu.GetTotalInstructions(); },
            targetInsts,
            [](uint64_t rem) { return rem; });
        return std::monostate{};
    });
}

} // namespace Hardware
