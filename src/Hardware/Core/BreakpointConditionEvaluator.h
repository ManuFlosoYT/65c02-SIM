#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace System::Hardware::Scripting::Lang {
struct Expr;
}

namespace Hardware {

class CPU;
class Bus;
class EmulatorInterpreter;

enum class BreakpointType : uint8_t {
    PCAddress,
    RegisterCondition,
    FlagCondition,
    MemoryCondition,
    MemoryWatchpoint,
    Expression
};

enum class CompareOp : uint8_t { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
enum class RegisterId : uint8_t { A, X, Y, SP, PC };
enum class FlagId : uint8_t { C, Z, I, D, B, V, N };
enum class LogicOp : uint8_t { And, Or };

struct RpnOp {
    enum class Kind : uint8_t {
        PushInt,
        LoadRegA,
        LoadRegX,
        LoadRegY,
        LoadRegSP,
        LoadRegPC,
        LoadFlagC,
        LoadFlagZ,
        LoadFlagI,
        LoadFlagD,
        LoadFlagB,
        LoadFlagV,
        LoadFlagN,
        ReadMem,
        Add,
        Sub,
        Mul,
        Div,
        Eq,
        Ne,
        Lt,
        Le,
        Gt,
        Ge,
        Not,
        Neg,
        ToBool,
        JumpIfFalseKeep,
        JumpIfTrueKeep,
        Changed
    };

    int64_t operand = 0;
    Kind kind = Kind::PushInt;
};

struct CompiledExpr {
    std::vector<RpnOp> ops;
    mutable std::vector<std::optional<int64_t>> changedSlots;
};

struct BreakCondition {
    BreakpointType type = BreakpointType::PCAddress;
    RegisterId reg = RegisterId::A;
    FlagId flag = FlagId::Z;
    CompareOp op = CompareOp::Equal;
    uint16_t address = 0;
    uint16_t value = 0;
    std::string expression;
    std::shared_ptr<System::Hardware::Scripting::Lang::Expr> ast;
    std::optional<CompiledExpr> compiledExpr;

    [[nodiscard]] std::string ToString() const;
};

struct Breakpoint {
    uint64_t hitCount = 0;
    std::string label;
    std::vector<BreakCondition> conditions;
    uint32_t id = 0;
    bool enabled = true;
    bool hitOnce = false;
    LogicOp compoundOp = LogicOp::And;

    [[nodiscard]] std::string Summary() const;
};

class BreakpointConditionEvaluator {
   public:
    BreakpointConditionEvaluator();
    ~BreakpointConditionEvaluator();

    BreakpointConditionEvaluator(const BreakpointConditionEvaluator&) = delete;
    BreakpointConditionEvaluator& operator=(const BreakpointConditionEvaluator&) = delete;
    BreakpointConditionEvaluator(BreakpointConditionEvaluator&&) noexcept;
    BreakpointConditionEvaluator& operator=(BreakpointConditionEvaluator&&) noexcept;

    [[nodiscard]] bool EvaluateCondition(const BreakCondition& cond, const CPU& cpu, const Bus& bus,
                                         bool watchpointTriggered = false, uint16_t watchpointAddress = 0) const;
    [[nodiscard]] bool CheckBreakpoint(const Breakpoint& breakpoint, const CPU& cpu, const Bus& bus,
                                       bool watchpointTriggered = false, uint16_t watchpointAddress = 0) const;

    static constexpr bool Compare(CompareOp compareOp, uint16_t lhs, uint16_t rhs) noexcept {
        switch (compareOp) {
            case CompareOp::Equal:
                return lhs == rhs;
            case CompareOp::NotEqual:
                return lhs != rhs;
            case CompareOp::Less:
                return lhs < rhs;
            case CompareOp::LessEqual:
                return lhs <= rhs;
            case CompareOp::Greater:
                return lhs > rhs;
            case CompareOp::GreaterEqual:
                return lhs >= rhs;
        }
        return false;
    }
    static bool ValidateExpression(std::string_view expr, std::string* outError = nullptr);
    static std::shared_ptr<System::Hardware::Scripting::Lang::Expr> ParseExpression(std::string_view expr);
    static std::optional<CompiledExpr> CompileExpression(const System::Hardware::Scripting::Lang::Expr* expr);
    void ClearChangedValues() noexcept;
    static std::string ConditionToString(const BreakCondition& cond);
    static std::string BreakpointSummary(const Breakpoint& bkpt);

   private:
    mutable std::unique_ptr<EmulatorInterpreter> interpreter;
};

inline std::string ConditionToString(const BreakCondition& cond) {
    return BreakpointConditionEvaluator::ConditionToString(cond);
}

inline std::string BreakpointSummary(const Breakpoint& bkpt) {
    return BreakpointConditionEvaluator::BreakpointSummary(bkpt);
}

}  // namespace Hardware
