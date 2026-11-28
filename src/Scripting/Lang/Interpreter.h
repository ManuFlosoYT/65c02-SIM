#pragma once

#include "AST.h"
#include "Environment.h"
#include "Value.h"
#include "EmulatorScriptContext.h"
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace Hardware {
class CPU;
class Bus;
}

namespace System::Hardware::Scripting::Lang {

using BuiltinFunc = std::function<Value(std::span<const Value>)>;

class Interpreter {
public:
    Interpreter();

    void interpret(const std::vector<std::unique_ptr<Stmt>>& statements);
    void defineBuiltin(std::string name, BuiltinFunc func);

    template <typename F>
        requires (!std::is_invocable_r_v<Value, F&, std::span<const Value>> &&
                  std::is_invocable_r_v<Value, F&, const std::vector<Value>&>)
    void defineBuiltin(std::string name, F func) {
        defineBuiltin(std::move(name), BuiltinFunc(
            [f = std::move(func)](std::span<const Value> args) -> Value {
                std::vector<Value> vec(args.begin(), args.end());
                return f(vec);
            }));
    }

    void setPrintHandler(std::function<void(const std::string&)> handler) {
        printHandler = std::move(handler);
    }
    void setAbortCheck(std::function<bool()> check) {
        abortCheck = std::move(check);
    }

    Value evaluate(Expr* expr);
    void clearChangedValues() {
        changedPrevValues_.clear();
    }
    void setContext(const ::Hardware::CPU* cpu, const ::Hardware::Bus* bus) {
        context.SetContext(cpu, bus);
    }
    void setContext(EmulatorScriptContext ctx) {
        context = std::move(ctx);
    }
    const EmulatorScriptContext& getContext() const {
        return context;
    }

    static bool isTruthy(const Value& value);
    static bool isEqual(const Value& a, const Value& b);
    static std::string stringify(const Value& value);

private:
    std::function<void(const std::string&)> printHandler;
    std::function<bool()> abortCheck;
    void execute(Stmt* stmt);
    void executeBlock(const std::vector<std::unique_ptr<Stmt>>& statements, Environment* environment);

    Value visitBinaryExpr(BinaryExpr* expr);
    Value visitUnaryExpr(UnaryExpr* expr);
    static Value visitLiteralExpr(LiteralExpr* expr);
    Value visitVariableExpr(VariableExpr* expr);
    Value visitAssignExpr(AssignExpr* expr);
    Value visitCallExpr(CallExpr* expr);
    Value visitGetExpr(GetExpr* expr);
    Value visitIndexExpr(IndexExpr* expr);
    Value visitChangedExpr(ChangedExpr* expr);

    void visitExpressionStmt(ExpressionStmt* stmt);
    void visitPrintStmt(PrintStmt* stmt);
    void visitVarStmt(VarStmt* stmt);
    void visitBlockStmt(BlockStmt* stmt);
    void visitIfStmt(IfStmt* stmt);
    void visitWhileStmt(WhileStmt* stmt);
    void visitBreakStmt(BreakStmt* stmt);
    void visitContinueStmt(ContinueStmt* stmt);

    static void checkNumberOperand(const Token& op, const Value& operand);
    static void checkNumberOperands(const Token& op, const Value& left, const Value& right);

    EmulatorScriptContext context;

    std::shared_ptr<Environment> globals;
    Environment* environment;
    std::vector<std::unique_ptr<Environment>> envPool;
    std::unordered_map<std::string, BuiltinFunc> builtins;
    // Views into builtins keys/values (std::unordered_map guarantees node pointer stability).
    std::unordered_map<std::string_view, const BuiltinFunc*> emuBuiltins;

    bool breakOut = false;
    bool continueLoop = false;
    std::unordered_map<const ChangedExpr*, Value> changedPrevValues_;
};

} // namespace System::Hardware::Scripting::Lang
