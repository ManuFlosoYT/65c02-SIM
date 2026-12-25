#include "Hardware/Core/BreakpointConditionEvaluator.h"

#include <array>
#include <climits>
#include <format>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"
#include "Scripting/EmulatorInterpreter.h"
#include "Scripting/Lang/ScriptCompiler.h"

namespace Hardware {

namespace {

enum class ExprType : uint8_t { Int, Bool };

struct CompileState {
    CompiledExpr compiled;
    std::size_t currentDepth = 0;
    std::size_t maxDepth = 0;

    static constexpr std::size_t kMaxStackDepth = 32;

    void Emit(RpnOp::Kind kind, int64_t operand = 0) {
        compiled.ops.push_back(RpnOp{.operand = operand, .kind = kind});
    }

    bool TrackPush(std::size_t count = 1) noexcept {
        currentDepth += count;
        if (currentDepth > maxDepth) {
            maxDepth = currentDepth;
        }
        return maxDepth <= kMaxStackDepth;
    }

    void TrackPop(std::size_t count = 1) noexcept {
        currentDepth -= count;
    }
};

std::optional<RpnOp::Kind> ResolveVariableOp(std::string_view name) noexcept {
    if (name.empty() || name.size() > 2) {
        return std::nullopt;
    }
    const auto c0 = static_cast<unsigned char>(name[0]) | 0x20U;
    if (name.size() == 1) {
        switch (c0) {
            case 'a': return RpnOp::Kind::LoadRegA;
            case 'x': return RpnOp::Kind::LoadRegX;
            case 'y': return RpnOp::Kind::LoadRegY;
            case 'c': return RpnOp::Kind::LoadFlagC;
            case 'z': return RpnOp::Kind::LoadFlagZ;
            case 'i': return RpnOp::Kind::LoadFlagI;
            case 'd': return RpnOp::Kind::LoadFlagD;
            case 'b': return RpnOp::Kind::LoadFlagB;
            case 'v': return RpnOp::Kind::LoadFlagV;
            case 'n': return RpnOp::Kind::LoadFlagN;
            default: return std::nullopt;
        }
    }
    if (name == "PC" || name == "pc") {
        return RpnOp::Kind::LoadRegPC;
    }
    if (name == "SP" || name == "sp") {
        return RpnOp::Kind::LoadRegSP;
    }
    return std::nullopt;
}

std::optional<ExprType> CompileNode(const System::Hardware::Scripting::Lang::Expr* expr, CompileState& state) {
    using namespace System::Hardware::Scripting::Lang;
    if (expr == nullptr) {
        return std::nullopt;
    }

    switch (expr->kind) {
        case ExprKind::Literal: {
            const auto* lit = static_cast<const LiteralExpr*>(expr);
            if (std::holds_alternative<int64_t>(lit->value)) {
                state.Emit(RpnOp::Kind::PushInt, std::get<int64_t>(lit->value));
                return state.TrackPush() ? std::optional<ExprType>(ExprType::Int) : std::nullopt;
            }
            if (std::holds_alternative<bool>(lit->value)) {
                state.Emit(RpnOp::Kind::PushInt, std::get<bool>(lit->value) ? 1 : 0);
                return state.TrackPush() ? std::optional<ExprType>(ExprType::Bool) : std::nullopt;
            }
            return std::nullopt;
        }
        case ExprKind::Variable: {
            const auto* var = static_cast<const VariableExpr*>(expr);
            const auto op = ResolveVariableOp(var->name.lexeme);
            if (!op.has_value()) {
                return std::nullopt;
            }
            state.Emit(*op);
            return state.TrackPush() ? std::optional<ExprType>(ExprType::Int) : std::nullopt;
        }
        case ExprKind::Index: {
            const auto* idx = static_cast<const IndexExpr*>(expr);
            if (!idx->object || idx->object->kind != ExprKind::Variable) {
                return std::nullopt;
            }
            const auto* objVar = static_cast<const VariableExpr*>(idx->object.get());
            if (objVar->name.lexeme != "MEM" && objVar->name.lexeme != "mem") {
                return std::nullopt;
            }
            const auto indexType = CompileNode(idx->index.get(), state);
            if (!indexType.has_value() || *indexType != ExprType::Int) {
                return std::nullopt;
            }
            state.Emit(RpnOp::Kind::ReadMem);
            return ExprType::Int;
        }
        case ExprKind::Unary: {
            const auto* un = static_cast<const UnaryExpr*>(expr);
            const auto rightType = CompileNode(un->right.get(), state);
            if (!rightType.has_value()) {
                return std::nullopt;
            }
            switch (un->op.type) {
                case TokenType::Minus:
                    if (*rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Neg);
                    return ExprType::Int;
                case TokenType::Bang:
                case TokenType::BangEqual:
                    state.Emit(RpnOp::Kind::Not);
                    return ExprType::Bool;
                default:
                    return std::nullopt;
            }
        }
        case ExprKind::Binary: {
            const auto* bin = static_cast<const BinaryExpr*>(expr);
            if (bin->op.type == TokenType::AndAnd || bin->op.type == TokenType::OrOr) {
                if (!CompileNode(bin->left.get(), state).has_value()) {
                    return std::nullopt;
                }
                const auto jumpIdx = state.compiled.ops.size();
                state.Emit(bin->op.type == TokenType::AndAnd ? RpnOp::Kind::JumpIfFalseKeep
                                                             : RpnOp::Kind::JumpIfTrueKeep);
                // Fallthrough pops the left-hand value before evaluating the right-hand side
                state.TrackPop();
                if (!CompileNode(bin->right.get(), state).has_value()) {
                    return std::nullopt;
                }
                state.Emit(RpnOp::Kind::ToBool);
                state.compiled.ops[jumpIdx].operand = static_cast<int64_t>(state.compiled.ops.size());
                return ExprType::Bool;
            }

            const auto leftType = CompileNode(bin->left.get(), state);
            const auto rightType = CompileNode(bin->right.get(), state);
            if (!leftType.has_value() || !rightType.has_value()) {
                return std::nullopt;
            }
            state.TrackPop();

            switch (bin->op.type) {
                case TokenType::Plus:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Add);
                    return ExprType::Int;
                case TokenType::Minus:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Sub);
                    return ExprType::Int;
                case TokenType::Star:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Mul);
                    return ExprType::Int;
                case TokenType::Slash:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Div);
                    return ExprType::Int;
                case TokenType::Greater:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Gt);
                    return ExprType::Bool;
                case TokenType::GreaterEqual:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Ge);
                    return ExprType::Bool;
                case TokenType::Less:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Lt);
                    return ExprType::Bool;
                case TokenType::LessEqual:
                    if (*leftType != ExprType::Int || *rightType != ExprType::Int) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Le);
                    return ExprType::Bool;
                case TokenType::EqualEqual:
                    if (*leftType != *rightType) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Eq);
                    return ExprType::Bool;
                case TokenType::BangEqual:
                    if (*leftType != *rightType) {
                        return std::nullopt;
                    }
                    state.Emit(RpnOp::Kind::Ne);
                    return ExprType::Bool;
                default:
                    return std::nullopt;
            }
        }
        case ExprKind::Changed: {
            const auto* ch = static_cast<const ChangedExpr*>(expr);
            if (!CompileNode(ch->expression.get(), state).has_value()) {
                return std::nullopt;
            }
            const auto slotIdx = static_cast<int64_t>(state.compiled.changedSlots.size());
            state.compiled.changedSlots.emplace_back(std::nullopt);
            state.Emit(RpnOp::Kind::Changed, slotIdx);
            return ExprType::Bool;
        }
        case ExprKind::Assign:
        case ExprKind::Call:
        case ExprKind::Get:
            return std::nullopt;
    }
    return std::nullopt;
}

bool EvalCompiled(const CompiledExpr& compiled, const CPU& cpu, const Bus& bus) noexcept {
    std::array<int64_t, CompileState::kMaxStackDepth> stack{};
    std::size_t sp = 0;
    const auto& ops = compiled.ops;
    std::size_t pc = 0;

    while (pc < ops.size()) {
        const RpnOp& op = ops[pc++];
        switch (op.kind) {
            case RpnOp::Kind::PushInt:
                stack[sp++] = op.operand;
                break;
            case RpnOp::Kind::LoadRegA:
                stack[sp++] = static_cast<int64_t>(cpu.A);
                break;
            case RpnOp::Kind::LoadRegX:
                stack[sp++] = static_cast<int64_t>(cpu.X);
                break;
            case RpnOp::Kind::LoadRegY:
                stack[sp++] = static_cast<int64_t>(cpu.Y);
                break;
            case RpnOp::Kind::LoadRegSP:
                stack[sp++] = static_cast<int64_t>(cpu.SP);
                break;
            case RpnOp::Kind::LoadRegPC:
                stack[sp++] = static_cast<int64_t>(cpu.PC);
                break;
            case RpnOp::Kind::LoadFlagC:
                stack[sp++] = static_cast<int64_t>(cpu.C);
                break;
            case RpnOp::Kind::LoadFlagZ:
                stack[sp++] = static_cast<int64_t>(cpu.Z);
                break;
            case RpnOp::Kind::LoadFlagI:
                stack[sp++] = static_cast<int64_t>(cpu.I);
                break;
            case RpnOp::Kind::LoadFlagD:
                stack[sp++] = static_cast<int64_t>(cpu.D);
                break;
            case RpnOp::Kind::LoadFlagB:
                stack[sp++] = static_cast<int64_t>(cpu.B);
                break;
            case RpnOp::Kind::LoadFlagV:
                stack[sp++] = static_cast<int64_t>(cpu.V);
                break;
            case RpnOp::Kind::LoadFlagN:
                stack[sp++] = static_cast<int64_t>(cpu.N);
                break;
            case RpnOp::Kind::ReadMem:
                stack[sp - 1] = static_cast<int64_t>(bus.ReadDirect(static_cast<uint16_t>(stack[sp - 1])));
                break;
            case RpnOp::Kind::Add: {
                const int64_t rhs = stack[--sp];
                const int64_t lhs = stack[sp - 1];
                stack[sp - 1] = static_cast<int64_t>(static_cast<uint64_t>(lhs) + static_cast<uint64_t>(rhs));
                break;
            }
            case RpnOp::Kind::Sub: {
                const int64_t rhs = stack[--sp];
                const int64_t lhs = stack[sp - 1];
                stack[sp - 1] = static_cast<int64_t>(static_cast<uint64_t>(lhs) - static_cast<uint64_t>(rhs));
                break;
            }
            case RpnOp::Kind::Mul: {
                const int64_t rhs = stack[--sp];
                const int64_t lhs = stack[sp - 1];
                stack[sp - 1] = static_cast<int64_t>(static_cast<uint64_t>(lhs) * static_cast<uint64_t>(rhs));
                break;
            }
            case RpnOp::Kind::Div: {
                const int64_t rhs = stack[--sp];
                const int64_t lhs = stack[sp - 1];
                if (rhs == 0 || (lhs == INT64_MIN && rhs == -1)) {
                    return false;
                }
                stack[sp - 1] = lhs / rhs;
                break;
            }
            case RpnOp::Kind::Eq: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] == rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Ne: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] != rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Lt: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] < rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Le: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] <= rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Gt: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] > rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Ge: {
                const int64_t rhs = stack[--sp];
                stack[sp - 1] = (stack[sp - 1] >= rhs) ? 1 : 0;
                break;
            }
            case RpnOp::Kind::Not:
                stack[sp - 1] = (stack[sp - 1] == 0) ? 1 : 0;
                break;
            case RpnOp::Kind::Neg:
                stack[sp - 1] = static_cast<int64_t>(0ULL - static_cast<uint64_t>(stack[sp - 1]));
                break;
            case RpnOp::Kind::ToBool:
                stack[sp - 1] = (stack[sp - 1] != 0) ? 1 : 0;
                break;
            case RpnOp::Kind::JumpIfFalseKeep:
                if (stack[sp - 1] == 0) {
                    pc = static_cast<std::size_t>(op.operand);
                } else {
                    --sp;
                }
                break;
            case RpnOp::Kind::JumpIfTrueKeep:
                if (stack[sp - 1] != 0) {
                    stack[sp - 1] = 1;
                    pc = static_cast<std::size_t>(op.operand);
                } else {
                    --sp;
                }
                break;
            case RpnOp::Kind::Changed: {
                auto& slot = compiled.changedSlots[static_cast<std::size_t>(op.operand)];
                const int64_t current = stack[sp - 1];
                if (!slot.has_value()) {
                    slot = current;
                    stack[sp - 1] = 0;
                } else {
                    const bool changed = (current != *slot);
                    slot = current;
                    stack[sp - 1] = changed ? 1 : 0;
                }
                break;
            }
        }
    }
    return sp > 0 && stack[sp - 1] != 0;
}

}  // namespace

BreakpointConditionEvaluator::BreakpointConditionEvaluator() = default;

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
            if (cond.compiledExpr.has_value()) {
                return EvalCompiled(*cond.compiledExpr, cpu, bus);
            }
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

std::optional<CompiledExpr> BreakpointConditionEvaluator::CompileExpression(
    const System::Hardware::Scripting::Lang::Expr* expr) {
    if (expr == nullptr) {
        return std::nullopt;
    }
    CompileState state;
    if (!CompileNode(expr, state).has_value() || state.currentDepth != 1) {
        return std::nullopt;
    }
    return std::move(state.compiled);
}

void BreakpointConditionEvaluator::ClearChangedValues() noexcept {
    if (interpreter) {
        interpreter->clearChangedValues();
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
