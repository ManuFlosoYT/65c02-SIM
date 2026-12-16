#include "Hardware/Core/BreakpointConditionEvaluator.h"

#include <array>
#include <format>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"
#include "Scripting/EmulatorInterpreter.h"
#include "Scripting/Lang/ScriptCompiler.h"

namespace Hardware {

BreakpointConditionEvaluator::BreakpointConditionEvaluator()
    : interpreter(std::make_unique<EmulatorInterpreter>()) {}

BreakpointConditionEvaluator::~BreakpointConditionEvaluator() = default;

BreakpointConditionEvaluator::BreakpointConditionEvaluator(BreakpointConditionEvaluator&&) noexcept = default;
BreakpointConditionEvaluator& BreakpointConditionEvaluator::operator=(BreakpointConditionEvaluator&&) noexcept = default;

bool BreakpointConditionEvaluator::CheckBreakpoint(const Breakpoint& breakpoint, const CPU& cpu, const Bus& bus,
                                                   bool watchpointTriggered, uint16_t watchpointAddress) const {
    bool result = (breakpoint.compoundOp == LogicOp::And);
    for (const auto& cond : breakpoint.conditions) {
        bool condResult = EvaluateCondition(cond, cpu, bus, watchpointTriggered, watchpointAddress);
        if (breakpoint.compoundOp == LogicOp::And) {
            if (!condResult) {
                return false;
            }
        } else {
            if (condResult) {
                return true;
            }
        }
    }
    return result;
}

bool BreakpointConditionEvaluator::EvaluateCondition(const BreakCondition& cond, const CPU& cpu, const Bus& bus,
                                                     bool watchpointTriggered, uint16_t watchpointAddress) const {
    switch (cond.type) {
        case BreakpointType::PCAddress: {
            return cpu.PC == cond.address;
        }

        case BreakpointType::RegisterCondition: {
            uint16_t regVal = 0;
            switch (cond.reg) {
                case RegisterId::A:
                    regVal = cpu.A;
                    break;
                case RegisterId::X:
                    regVal = cpu.X;
                    break;
                case RegisterId::Y:
                    regVal = cpu.Y;
                    break;
                case RegisterId::SP:
                    regVal = cpu.SP;
                    break;
                case RegisterId::PC:
                    regVal = cpu.PC;
                    break;
            }
            return Compare(cond.op, regVal, cond.value);
        }

        case BreakpointType::FlagCondition: {
            uint16_t flagVal = 0;
            switch (cond.flag) {
                case FlagId::C:
                    flagVal = cpu.C;
                    break;
                case FlagId::Z:
                    flagVal = cpu.Z;
                    break;
                case FlagId::I:
                    flagVal = cpu.I;
                    break;
                case FlagId::D:
                    flagVal = cpu.D;
                    break;
                case FlagId::B:
                    flagVal = cpu.B;
                    break;
                case FlagId::V:
                    flagVal = cpu.V;
                    break;
                case FlagId::N:
                    flagVal = cpu.N;
                    break;
            }
            return Compare(cond.op, flagVal, cond.value);
        }

        case BreakpointType::MemoryCondition: {
            uint16_t memVal = bus.ReadDirect(cond.address);
            return Compare(cond.op, memVal, cond.value);
        }

        case BreakpointType::MemoryWatchpoint:
            return watchpointTriggered && watchpointAddress == cond.address;

        case BreakpointType::Expression: {
            if (!cond.ast) {
                return false;
            }
            if (!interpreter) {
                interpreter = std::make_unique<EmulatorInterpreter>();
            }
            interpreter->setContext(&cpu, &bus);
            try {
                auto val = interpreter->evaluate(cond.ast.get());
                return System::Hardware::Scripting::Lang::isTruthy(val);
            } catch (...) {
                return false;
            }
        }
    }
    return false;
}

std::shared_ptr<System::Hardware::Scripting::Lang::Expr> BreakpointConditionEvaluator::ParseExpression(std::string_view expr) {
    if (expr.empty()) {
        return nullptr;
    }
    try {
        return System::Hardware::Scripting::Lang::ScriptCompiler::compileExpression(expr);
    } catch (...) {
        return nullptr;
    }
}

bool BreakpointConditionEvaluator::ValidateExpression(std::string_view expr, std::string* outError) {
    return System::Hardware::Scripting::Lang::ScriptCompiler::validateExpression(expr, outError);
}

namespace {
constexpr std::array<const char*, 6> kOpNames = {"==", "!=", "<", "<=", ">", ">="};
constexpr std::array<const char*, 5> kRegNames = {"A", "X", "Y", "SP", "PC"};
constexpr std::array<const char*, 7> kFlagNames = {"C", "Z", "I", "D", "B", "V", "N"};
}  // namespace

std::string BreakpointConditionEvaluator::ConditionToString(const BreakCondition& cond) {
    switch (cond.type) {
        case BreakpointType::PCAddress:
            return std::format("PC == 0x{:04X}", cond.address);
        case BreakpointType::RegisterCondition: {
            const char* regName = kRegNames.at(static_cast<size_t>(cond.reg));
            const char* opName = kOpNames.at(static_cast<size_t>(cond.op));
            if (cond.reg >= RegisterId::SP) {
                return std::format("{} {} 0x{:04X}", regName, opName, cond.value);
            }
            return std::format("{} {} 0x{:02X}", regName, opName, cond.value);
        }
        case BreakpointType::FlagCondition:
            return std::format("{} {} {:X}", kFlagNames.at(static_cast<size_t>(cond.flag)),
                               kOpNames.at(static_cast<size_t>(cond.op)), cond.value);
        case BreakpointType::MemoryCondition:
            return std::format("[0x{:04X}] {} 0x{:02X}", cond.address, kOpNames.at(static_cast<size_t>(cond.op)),
                               cond.value);
        case BreakpointType::MemoryWatchpoint:
            return std::format("write @ 0x{:04X}", cond.address);
        case BreakpointType::Expression:
            return cond.expression;
    }
    return {};
}

std::string BreakpointConditionEvaluator::BreakpointSummary(const Breakpoint& bkpt) {
    std::string result;
    const char* joiner = (bkpt.compoundOp == LogicOp::And) ? " AND " : " OR ";
    for (size_t index = 0; index < bkpt.conditions.size(); index++) {
        if (index > 0) {
            result += joiner;
        }
        result += ConditionToString(bkpt.conditions[index]);
    }
    return result;
}

std::string BreakCondition::ToString() const {
    return BreakpointConditionEvaluator::ConditionToString(*this);
}

std::string Breakpoint::Summary() const {
    return BreakpointConditionEvaluator::BreakpointSummary(*this);
}

}  // namespace Hardware
