#pragma once

#include "Interpreter.h"
#include "ValueOperations.h"
#include "Hardware/Core/Logger.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace System::Hardware::Scripting::Lang {

template <HostContext Context>
bool BasicInterpreter<Context>::isAborted() const noexcept {
    return abortFlag_ != nullptr && abortFlag_->load(std::memory_order_relaxed);
}

template <HostContext Context>
void BasicInterpreter<Context>::interpret(const std::vector<std::unique_ptr<Stmt>>& statements) {
    changeTracker_.clear();
    breakOut_ = false;
    continueLoop_ = false;
    try {
        for (const auto& statement : statements) {
            execute(statement.get());
        }
    } catch (const RuntimeError& error) {
        const std::string errStr = "Runtime Error: " + std::string(error.what()) + " [line " + std::to_string(error.token.line) + "]";
        if (printHandler_) {
            printHandler_(errStr);
        } else {
            Core::Logger::Error("{}", errStr);
        }
    }
}

template <HostContext Context>
Value BasicInterpreter<Context>::evaluate(Expr* expr) {
    if (expr == nullptr) {
        throw std::runtime_error("Null expression");
    }

    switch (expr->kind) {
        case ExprKind::Binary:
            return visitBinaryExpr(static_cast<BinaryExpr*>(expr));
        case ExprKind::Unary:
            return visitUnaryExpr(static_cast<UnaryExpr*>(expr));
        case ExprKind::Literal:
            return visitLiteralExpr(static_cast<LiteralExpr*>(expr));
        case ExprKind::Variable:
            return visitVariableExpr(static_cast<VariableExpr*>(expr));
        case ExprKind::Assign:
            return visitAssignExpr(static_cast<AssignExpr*>(expr));
        case ExprKind::Call:
            return visitCallExpr(static_cast<CallExpr*>(expr));
        case ExprKind::Get:
            return visitGetExpr(static_cast<GetExpr*>(expr));
        case ExprKind::Index:
            return visitIndexExpr(static_cast<IndexExpr*>(expr));
        case ExprKind::Changed:
            return visitChangedExpr(static_cast<ChangedExpr*>(expr));
    }

    throw std::runtime_error("Unknown expression type");
}

template <HostContext Context>
void BasicInterpreter<Context>::execute(Stmt* stmt) {
    if (isAborted()) {
        throw std::runtime_error("Script aborted");
    }

    if (breakOut_ || continueLoop_) {
        return;
    }

    if (stmt == nullptr) {
        throw std::runtime_error("Null statement");
    }

    switch (stmt->kind) {
        case StmtKind::Expression:
            visitExpressionStmt(static_cast<ExpressionStmt*>(stmt));
            break;
        case StmtKind::Print:
            visitPrintStmt(static_cast<PrintStmt*>(stmt));
            break;
        case StmtKind::Var:
            visitVarStmt(static_cast<VarStmt*>(stmt));
            break;
        case StmtKind::Block:
            visitBlockStmt(static_cast<BlockStmt*>(stmt));
            break;
        case StmtKind::If:
            visitIfStmt(static_cast<IfStmt*>(stmt));
            break;
        case StmtKind::While:
            visitWhileStmt(static_cast<WhileStmt*>(stmt));
            break;
        case StmtKind::Break:
            visitBreakStmt(static_cast<BreakStmt*>(stmt));
            break;
        case StmtKind::Continue:
            visitContinueStmt(static_cast<ContinueStmt*>(stmt));
            break;
    }
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitBinaryExpr(BinaryExpr* expr) {
    if (expr->op.type == TokenType::AndAnd) {
        const Value left = evaluate(expr->left.get());
        if (!isTruthy(left)) {
            return false;
        }
        return isTruthy(evaluate(expr->right.get()));
    }
    if (expr->op.type == TokenType::OrOr) {
        const Value left = evaluate(expr->left.get());
        if (isTruthy(left)) {
            return true;
        }
        return isTruthy(evaluate(expr->right.get()));
    }

    Value left = evaluate(expr->left.get());
    Value right = evaluate(expr->right.get());
    return evalBinaryOp(expr->op, std::move(left), std::move(right));
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitUnaryExpr(UnaryExpr* expr) {
    return evalUnaryOp(expr->op, evaluate(expr->right.get()));
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitLiteralExpr(LiteralExpr* expr) {
    return std::visit([](const auto& arg) -> Value { return arg; }, expr->value);
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitVariableExpr(VariableExpr* expr) {
    if (const auto hwVal = hostContext_.resolveVariable(expr->name.lexeme); hwVal.has_value()) {
        return *hwVal;
    }
    if (hostContext_.isIndexedSource(expr->name.lexeme)) {
        return expr->name.lexeme;
    }
    return scopes_.get(expr->name);
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitIndexExpr(IndexExpr* expr) {
    if (expr->object && expr->object->kind == ExprKind::Variable) {
        const auto* varExpr = static_cast<const VariableExpr*>(expr->object.get());
        if (hostContext_.isIndexedSource(varExpr->name.lexeme)) {
            const Value indexVal = evaluate(expr->index.get());
            if (!std::holds_alternative<int64_t>(indexVal)) {
                throw RuntimeError(expr->bracket, "Memory address index must be a number.");
            }
            const auto addr = static_cast<uint16_t>(std::get<int64_t>(indexVal));
            return hostContext_.readIndexed(varExpr->name.lexeme, addr);
        }
    }

    const Value object = evaluate(expr->object.get());
    const Value indexVal = evaluate(expr->index.get());

    if (std::holds_alternative<std::string>(object) &&
        hostContext_.isIndexedSource(std::get<std::string>(object))) {
        if (!std::holds_alternative<int64_t>(indexVal)) {
            throw RuntimeError(expr->bracket, "Memory address index must be a number.");
        }
        const auto addr = static_cast<uint16_t>(std::get<int64_t>(indexVal));
        return hostContext_.readIndexed(std::get<std::string>(object), addr);
    }

    throw RuntimeError(expr->bracket, "Index operator not supported on this object.");
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitChangedExpr(ChangedExpr* expr) {
    return changeTracker_.checkAndUpdate(expr, evaluate(expr->expression.get()));
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitAssignExpr(AssignExpr* expr) {
    Value value = evaluate(expr->value.get());
    scopes_.assign(expr->name, value);
    return value;
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitCallExpr(CallExpr* expr) {
    bool isDirectNsCall = false;
    std::string_view directNs;
    std::string_view directMember;
    const BuiltinFunc* directFunc = nullptr;
    Value callee;

    if (expr->callee && expr->callee->kind == ExprKind::Get) {
        const auto* getExpr = static_cast<const GetExpr*>(expr->callee.get());
        if (getExpr->object && getExpr->object->kind == ExprKind::Variable) {
            const auto* varExpr = static_cast<const VariableExpr*>(getExpr->object.get());
            if (builtins_.hasNamespace(varExpr->name.lexeme)) {
                isDirectNsCall = true;
                directNs = varExpr->name.lexeme;
                directMember = getExpr->name.lexeme;
                directFunc = builtins_.findMember(directNs, directMember);
            }
        }
    }

    if (!isDirectNsCall) {
        callee = evaluate(expr->callee.get());
    }

    const std::size_t argCount = expr->arguments.size();
    std::array<Value, 4> stackArgs{};
    std::vector<Value> heapArgs;
    std::span<const Value> argSpan;
    if (argCount <= stackArgs.size()) {
        for (std::size_t i = 0; i < argCount; ++i) {
            stackArgs[i] = evaluate(expr->arguments[i].get());
        }
        argSpan = std::span<const Value>(stackArgs.data(), argCount);
    } else {
        heapArgs.reserve(argCount);
        for (const auto& arg : expr->arguments) {
            heapArgs.push_back(evaluate(arg.get()));
        }
        argSpan = heapArgs;
    }

    if (isDirectNsCall) {
        if (directFunc != nullptr) {
            return (*directFunc)(argSpan);
        }
        throw RuntimeError(expr->paren, "Unknown builtin function '" + std::string(directNs) + "." + std::string(directMember) + "'.");
    }

    if (std::holds_alternative<Callable>(callee)) {
        const auto& funcName = std::get<Callable>(callee).name;
        if (const BuiltinFunc* func = builtins_.find(funcName); func != nullptr) {
            return (*func)(argSpan);
        }
        throw RuntimeError(expr->paren, "Unknown builtin function '" + funcName + "'.");
    }

    throw RuntimeError(expr->paren, "Can only call functions and classes.");
}

template <HostContext Context>
Value BasicInterpreter<Context>::visitGetExpr(GetExpr* expr) {
    if (expr->object && expr->object->kind == ExprKind::Variable) {
        const auto* varExpr = static_cast<const VariableExpr*>(expr->object.get());
        if (builtins_.hasNamespace(varExpr->name.lexeme)) {
            return Callable{varExpr->name.lexeme + "." + expr->name.lexeme};
        }
    }

    evaluate(expr->object.get());
    throw RuntimeError(expr->name, "Property access not supported on this object.");
}

template <HostContext Context>
void BasicInterpreter<Context>::visitExpressionStmt(ExpressionStmt* stmt) {
    evaluate(stmt->expression.get());
}

template <HostContext Context>
void BasicInterpreter<Context>::visitPrintStmt(PrintStmt* stmt) {
    const Value value = evaluate(stmt->expression.get());
    const std::string text = stringify(value);
    if (printHandler_) {
        printHandler_(text);
    } else {
        Core::Logger::Info("{}", text);
    }
}

template <HostContext Context>
void BasicInterpreter<Context>::visitVarStmt(VarStmt* stmt) {
    Value value = std::monostate{};
    if (stmt->initializer != nullptr) {
        value = evaluate(stmt->initializer.get());
    }

    scopes_.define(stmt->name.lexeme, std::move(value));
}

template <HostContext Context>
void BasicInterpreter<Context>::visitBlockStmt(BlockStmt* stmt) {
    const auto guard = scopes_.enterScope();
    for (const auto& statement : stmt->statements) {
        if (breakOut_ || continueLoop_) {
            break;
        }
        execute(statement.get());
    }
}

template <HostContext Context>
void BasicInterpreter<Context>::visitIfStmt(IfStmt* stmt) {
    if (isTruthy(evaluate(stmt->condition.get()))) {
        execute(stmt->thenBranch.get());
    } else if (stmt->elseBranch != nullptr) {
        execute(stmt->elseBranch.get());
    }
}

template <HostContext Context>
void BasicInterpreter<Context>::visitWhileStmt(WhileStmt* stmt) {
    while (true) {
        if (isAborted()) {
            throw std::runtime_error("Script aborted");
        }
        if (!isTruthy(evaluate(stmt->condition.get()))) {
            break;
        }
        execute(stmt->body.get());

        if (breakOut_) {
            breakOut_ = false;
            break;
        }
        if (continueLoop_) {
            continueLoop_ = false;
        }
    }
}

template <HostContext Context>
void BasicInterpreter<Context>::visitBreakStmt([[maybe_unused]] BreakStmt* stmt) {
    breakOut_ = true;
}

template <HostContext Context>
void BasicInterpreter<Context>::visitContinueStmt([[maybe_unused]] ContinueStmt* stmt) {
    continueLoop_ = true;
}

} // namespace System::Hardware::Scripting::Lang
