#pragma once

#include "AST.h"
#include "BuiltinRegistry.h"
#include "ChangeTracker.h"
#include "HostContext.h"
#include "ScopeStack.h"
#include "Value.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace System::Hardware::Scripting::Lang {

template <HostContext Context = NullHostContext>
class BasicInterpreter {
public:
    BasicInterpreter() = default;

    void interpret(const std::vector<std::unique_ptr<Stmt>>& statements);

    void defineBuiltin(std::string name, BuiltinFunc func) {
        builtins_.define(std::move(name), std::move(func));
    }

    [[nodiscard]] BuiltinRegistry& builtinRegistry() noexcept { return builtins_; }

    void setPrintHandler(std::function<void(const std::string&)> handler) {
        printHandler_ = std::move(handler);
    }

    void setAbortFlag(const std::atomic<bool>* flag) noexcept {
        abortFlag_ = flag;
    }

    Value evaluate(Expr* expr);

    void clearChangedValues() noexcept {
        changeTracker_.clear();
    }

    [[nodiscard]] Context& hostContext() noexcept { return hostContext_; }

private:
    void execute(Stmt* stmt);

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

    Context hostContext_{};
    ScopeStack scopes_;
    BuiltinRegistry builtins_;
    ChangeTracker changeTracker_;
    std::function<void(const std::string&)> printHandler_;
    const std::atomic<bool>* abortFlag_ = nullptr;
    bool breakOut_ = false;
    bool continueLoop_ = false;
};

extern template class BasicInterpreter<NullHostContext>;
using Interpreter = BasicInterpreter<NullHostContext>;

} // namespace System::Hardware::Scripting::Lang
