#pragma once

#include "Token.h"
#include "Value.h"
#include <climits>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>

namespace System::Hardware::Scripting::Lang {

inline void checkNumberOperand(const Token& op, const Value& operand) {
    if (std::holds_alternative<int64_t>(operand)) {
        return;
    }
    throw RuntimeError(op, "Operand must be a number.");
}

inline void checkNumberOperands(const Token& op, const Value& left, const Value& right) {
    if (std::holds_alternative<int64_t>(left) && std::holds_alternative<int64_t>(right)) {
        return;
    }
    throw RuntimeError(op, "Operands must be numbers.");
}

[[nodiscard]] inline Value evalUnaryOp(const Token& op, const Value& right) {
    switch (op.type) {
        case TokenType::Bang:
        case TokenType::BangEqual:
            return !isTruthy(right);
        case TokenType::Minus:
            checkNumberOperand(op, right);
            return -std::get<int64_t>(right);
        default:
            return std::monostate{};
    }
}

[[nodiscard]] inline Value evalBinaryOp(const Token& op, Value left, Value right) {
    switch (op.type) {
        case TokenType::Greater:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) > std::get<int64_t>(right);
        case TokenType::GreaterEqual:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) >= std::get<int64_t>(right);
        case TokenType::Less:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) < std::get<int64_t>(right);
        case TokenType::LessEqual:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) <= std::get<int64_t>(right);
        case TokenType::BangEqual:
            return !isEqual(left, right);
        case TokenType::EqualEqual:
            return isEqual(left, right);
        case TokenType::Minus:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) - std::get<int64_t>(right);
        case TokenType::Star:
            checkNumberOperands(op, left, right);
            return std::get<int64_t>(left) * std::get<int64_t>(right);
        case TokenType::Plus: {
            if (std::holds_alternative<int64_t>(left) && std::holds_alternative<int64_t>(right)) {
                return std::get<int64_t>(left) + std::get<int64_t>(right);
            }
            if (std::holds_alternative<std::string>(left) && std::holds_alternative<std::string>(right)) {
                auto&& lhs = std::get<std::string>(std::move(left));
                lhs += std::get<std::string>(std::move(right));
                return Value(std::move(lhs));
            }
            throw RuntimeError(op, "Operands must be two numbers or two strings.");
        }
        case TokenType::Slash:
            checkNumberOperands(op, left, right);
            if (std::get<int64_t>(right) == 0) {
                throw RuntimeError(op, "Division by zero.");
            }
            if (std::get<int64_t>(left) == INT64_MIN && std::get<int64_t>(right) == -1) {
                throw RuntimeError(op, "Division overflow.");
            }
            return std::get<int64_t>(left) / std::get<int64_t>(right);
        default:
            return std::monostate{};
    }
}

} // namespace System::Hardware::Scripting::Lang
