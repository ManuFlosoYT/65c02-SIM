#include "Interpreter.h"
#include <array>
#include <cstdint>

#include "Hardware/Core/Logger.h"

namespace System::Hardware::Scripting::Lang {

Interpreter::Interpreter()
    : globals(std::make_shared<Environment>()), environment(globals.get()) {
    envPool.reserve(16);
}

void Interpreter::defineBuiltin(std::string name, BuiltinFunc func) {
    auto [it, inserted] = builtins.insert_or_assign(std::move(name), std::move(func));
    if (std::string_view key = it->first; key.starts_with("emu.")) {
        emuBuiltins[key.substr(4)] = &it->second;
    }
}

void Interpreter::interpret(const std::vector<std::unique_ptr<Stmt>>& statements) {
    changedPrevValues_.clear();
    breakOut = false;
    continueLoop = false;
    try {
        for (const auto& statement : statements) {
            execute(statement.get());
        }
    } catch (RuntimeError& error) {
        std::string errStr = "Runtime Error: " + std::string(error.what()) + " [line " + std::to_string(error.token.line) + "]";
        if (printHandler) {
            printHandler(errStr);
        } else {
            Core::Logger::Error("{}", errStr);
        }
    }
}

Value Interpreter::evaluate(Expr* expr) {
    if (!expr) {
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

void Interpreter::execute(Stmt* stmt) {
    if (abortCheck && abortCheck()) {
        throw std::runtime_error("Script aborted");
    }

    if (breakOut || continueLoop) {
        return;
    }

    if (!stmt) {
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

void Interpreter::executeBlock(const std::vector<std::unique_ptr<Stmt>>& statements, Environment* env) {
    Environment* previous = this->environment;
    try {
        this->environment = env;
        for (const auto& statement : statements) {
            if (breakOut || continueLoop) {
                break;
            }
            execute(statement.get());
        }
    } catch (...) {
        this->environment = previous;
        throw;
    }
    this->environment = previous;
}

Value Interpreter::visitBinaryExpr(BinaryExpr* expr) {
    if (expr->op.type == TokenType::AndAnd) {
        Value left = evaluate(expr->left.get());
        if (!isTruthy(left)) {
            return false;
        }
        return isTruthy(evaluate(expr->right.get()));
    }
    if (expr->op.type == TokenType::OrOr) {
        Value left = evaluate(expr->left.get());
        if (isTruthy(left)) {
            return true;
        }
        return isTruthy(evaluate(expr->right.get()));
    }

    Value left = evaluate(expr->left.get());
    Value right = evaluate(expr->right.get());

    switch (expr->op.type) {
        case TokenType::Greater:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) > std::get<int64_t>(right);
        case TokenType::GreaterEqual:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) >= std::get<int64_t>(right);
        case TokenType::Less:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) < std::get<int64_t>(right);
        case TokenType::LessEqual:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) <= std::get<int64_t>(right);
        case TokenType::BangEqual: return !isEqual(left, right);
        case TokenType::EqualEqual: return isEqual(left, right);
        case TokenType::Minus:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) - std::get<int64_t>(right);
        case TokenType::Plus:
            if (std::holds_alternative<int64_t>(left) && std::holds_alternative<int64_t>(right)) {
                return std::get<int64_t>(left) + std::get<int64_t>(right);
            }
            if (std::holds_alternative<std::string>(left) && std::holds_alternative<std::string>(right)) {
                auto& lhs = std::get<std::string>(left);
                lhs += std::get<std::string>(right);
                return Value(std::move(lhs));
            }
            throw RuntimeError(expr->op, "Operands must be two numbers or two strings.");
        case TokenType::Slash:
            checkNumberOperands(expr->op, left, right);
            if (std::get<int64_t>(right) == 0) {
                throw RuntimeError(expr->op, "Division by zero.");
            }
            if (std::get<int64_t>(left) == INT64_MIN && std::get<int64_t>(right) == -1) {
                throw RuntimeError(expr->op, "Division overflow.");
            }
            return std::get<int64_t>(left) / std::get<int64_t>(right);
        case TokenType::Star:
            checkNumberOperands(expr->op, left, right);
            return std::get<int64_t>(left) * std::get<int64_t>(right);
        default: break;
    }

    return std::monostate{};
}

Value Interpreter::visitUnaryExpr(UnaryExpr* expr) {
    Value right = evaluate(expr->right.get());

    switch (expr->op.type) {
        case TokenType::Bang:
        case TokenType::BangEqual:
            return !isTruthy(right);
        case TokenType::Minus:
            checkNumberOperand(expr->op, right);
            return -std::get<int64_t>(right);
        default: break;
    }

    return std::monostate{};
}

Value Interpreter::visitLiteralExpr(LiteralExpr* expr) {
    return std::visit([](auto&& arg) -> Value { return arg; }, expr->value);
}

Value Interpreter::visitVariableExpr(VariableExpr* expr) {
    if (auto hwVal = context.ResolveVariable(expr->name.lexeme)) {
        return *hwVal;
    }
    if (EmulatorScriptContext::IsMemoryIdentifier(expr->name.lexeme)) {
        return std::string("MEM");
    }
    return environment->get(expr->name);
}

Value Interpreter::visitIndexExpr(IndexExpr* expr) {
    if (expr->object && expr->object->kind == ExprKind::Variable) {
        auto* varExpr = static_cast<VariableExpr*>(expr->object.get());
        if (EmulatorScriptContext::IsMemoryIdentifier(varExpr->name.lexeme)) {
            Value indexVal = evaluate(expr->index.get());
            if (!std::holds_alternative<int64_t>(indexVal)) {
                throw RuntimeError(expr->bracket, "Memory address index must be a number.");
            }
            auto addr = static_cast<uint16_t>(std::get<int64_t>(indexVal));
            return context.ReadMemory(addr);
        }
    }

    Value object = evaluate(expr->object.get());
    Value indexVal = evaluate(expr->index.get());

    if (std::holds_alternative<std::string>(object) && std::get<std::string>(object) == "MEM") {
        if (!std::holds_alternative<int64_t>(indexVal)) {
            throw RuntimeError(expr->bracket, "Memory address index must be a number.");
        }
        auto addr = static_cast<uint16_t>(std::get<int64_t>(indexVal));
        return context.ReadMemory(addr);
    }

    throw RuntimeError(expr->bracket, "Index operator not supported on this object.");
}

Value Interpreter::visitChangedExpr(ChangedExpr* expr) {
    Value current = evaluate(expr->expression.get());
    auto it = changedPrevValues_.find(expr);
    if (it == changedPrevValues_.end()) {
        changedPrevValues_.emplace(expr, std::move(current));
        return false;
    }

    bool changed = !isEqual(current, it->second);
    it->second = std::move(current);
    return changed;
}

Value Interpreter::visitAssignExpr(AssignExpr* expr) {
    Value value = evaluate(expr->value.get());
    environment->assign(expr->name, value);
    return value;
}

Value Interpreter::visitCallExpr(CallExpr* expr) {
    bool isDirectEmu = false;
    std::string_view directEmuName;
    const BuiltinFunc* directFunc = nullptr;
    Value callee;

    if (expr->callee && expr->callee->kind == ExprKind::Get) {
        auto* getExpr = static_cast<GetExpr*>(expr->callee.get());
        if (getExpr->object && getExpr->object->kind == ExprKind::Variable &&
            static_cast<VariableExpr*>(getExpr->object.get())->name.lexeme == "emu") {
            isDirectEmu = true;
            directEmuName = getExpr->name.lexeme;
            auto it = emuBuiltins.find(directEmuName);
            if (it != emuBuiltins.end()) {
                directFunc = it->second;
            }
        }
    }

    if (!isDirectEmu) {
        callee = evaluate(expr->callee.get());
    }

    const size_t argCount = expr->arguments.size();
    std::array<Value, 4> stackArgs;
    std::vector<Value> heapArgs;
    std::span<const Value> argSpan;
    if (argCount <= stackArgs.size()) {
        for (size_t i = 0; i < argCount; ++i) {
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

    if (isDirectEmu) {
        if (directFunc != nullptr) {
            return (*directFunc)(argSpan);
        }
        throw RuntimeError(expr->paren, "Unknown builtin function 'emu." + std::string(directEmuName) + "'.");
    }

    if (std::holds_alternative<Callable>(callee)) {
        const auto& funcName = std::get<Callable>(callee).name;
        auto it = builtins.find(funcName);
        if (it != builtins.end()) {
            return it->second(argSpan);
        }
        throw RuntimeError(expr->paren, "Unknown builtin function '" + funcName + "'.");
    }

    throw RuntimeError(expr->paren, "Can only call functions and classes.");
}

Value Interpreter::visitGetExpr(GetExpr* expr) {
    if (expr->object && expr->object->kind == ExprKind::Variable) {
        auto* varExpr = static_cast<VariableExpr*>(expr->object.get());
        if (varExpr->name.lexeme == "emu") {
            return Callable{"emu." + expr->name.lexeme};
        }
    }
    
    Value object = evaluate(expr->object.get());
    throw RuntimeError(expr->name, "Property access not supported on this object.");
}


void Interpreter::visitExpressionStmt(ExpressionStmt* stmt) {
    evaluate(stmt->expression.get());
}

void Interpreter::visitPrintStmt(PrintStmt* stmt) {
    Value value = evaluate(stmt->expression.get());
    std::string text = stringify(value);
    if (printHandler) {
        printHandler(text);
    } else {
        Core::Logger::Info("{}", text);
    }
}

void Interpreter::visitVarStmt(VarStmt* stmt) {
    Value value = std::monostate{};
    if (stmt->initializer != nullptr) {
        value = evaluate(stmt->initializer.get());
    }

    environment->define(stmt->name.lexeme, std::move(value));
}

void Interpreter::visitBlockStmt(BlockStmt* stmt) {
    std::unique_ptr<Environment> pooled;
    if (!envPool.empty()) {
        pooled = std::move(envPool.back());
        envPool.pop_back();
        pooled->reset(environment);
    } else {
        pooled = std::make_unique<Environment>(environment);
    }

    struct PoolReturnGuard {
        std::vector<std::unique_ptr<Environment>>& pool;
        std::unique_ptr<Environment>& env;
        ~PoolReturnGuard() {
            if (env) {
                env->reset(nullptr);
                if (pool.size() < pool.capacity()) {
                    pool.push_back(std::move(env));
                }
            }
        }
    } guard{envPool, pooled};

    executeBlock(stmt->statements, pooled.get());
}

void Interpreter::visitIfStmt(IfStmt* stmt) {
    if (isTruthy(evaluate(stmt->condition.get()))) {
        execute(stmt->thenBranch.get());
    } else if (stmt->elseBranch != nullptr) {
        execute(stmt->elseBranch.get());
    }
}

void Interpreter::visitWhileStmt(WhileStmt* stmt) {
    while (true) {
        if (abortCheck && abortCheck()) {
            throw std::runtime_error("Script aborted");
        }
        if (!isTruthy(evaluate(stmt->condition.get()))) {
            break;
        }
        execute(stmt->body.get());
        
        if (breakOut) {
            breakOut = false;
            break;
        }
        if (continueLoop) {
            continueLoop = false;
        }
    }
}

void Interpreter::visitBreakStmt(BreakStmt* stmt) {
    breakOut = true;
}

void Interpreter::visitContinueStmt(ContinueStmt* stmt) {
    continueLoop = true;
}

bool Interpreter::isTruthy(const Value& value) {
    return Lang::isTruthy(value);
}

bool Interpreter::isEqual(const Value& a, const Value& b) {
    return Lang::isEqual(a, b);
}

std::string Interpreter::stringify(const Value& value) {
    return Lang::stringify(value);
}

void Interpreter::checkNumberOperand(const Token& op, const Value& operand) {
    if (std::holds_alternative<int64_t>(operand)) {
        return;
    }
    throw RuntimeError(op, "Operand must be a number.");
}

void Interpreter::checkNumberOperands(const Token& op, const Value& left, const Value& right) {
    if (std::holds_alternative<int64_t>(left) && std::holds_alternative<int64_t>(right)) {
        return;
    }
    throw RuntimeError(op, "Operands must be numbers.");
}

} // namespace System::Hardware::Scripting::Lang
