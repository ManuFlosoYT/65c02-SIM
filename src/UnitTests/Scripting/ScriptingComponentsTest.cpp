#include <gtest/gtest.h>

#include "Scripting/Lang/AST.h"
#include "Scripting/Lang/BuiltinRegistry.h"
#include "Scripting/Lang/ChangeTracker.h"
#include "Scripting/Lang/HostContext.h"
#include "Scripting/Lang/Interpreter.h"
#include "Scripting/Lang/InterpreterImpl.h"
#include "Scripting/Lang/Parser.h"
#include "Scripting/Lang/ScopeStack.h"
#include "Scripting/Lang/ScriptCompiler.h"
#include "Scripting/Lang/Token.h"
#include "Scripting/Lang/Value.h"
#include "Scripting/Lang/ValueOperations.h"
#include "Scripting/ScriptOutputBuffer.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ScriptingComponentsTestSupport {

[[nodiscard]] inline System::Hardware::Scripting::Lang::Token makeToken(
    System::Hardware::Scripting::Lang::TokenType type,
    std::string_view lexeme) {
    return System::Hardware::Scripting::Lang::Token{type, std::string(lexeme), 1, 1};
}

struct MockHostContext {
    int64_t regValue = 0x2A;
    std::string_view indexedName = "VRAM";
    uint16_t expectedAddr = 0x0010U;
    int64_t vramValueAt10 = 0x99;

    [[nodiscard]] std::optional<int64_t> resolveVariable(std::string_view name) const noexcept {
        if (name == "REG") {
            return regValue;
        }
        return std::nullopt;
    }

    [[nodiscard]] bool isIndexedSource(std::string_view name) const noexcept {
        return name == indexedName;
    }

    [[nodiscard]] int64_t readIndexed(std::string_view name, uint16_t addr) const noexcept {
        if (name == indexedName && addr == expectedAddr) {
            return vramValueAt10;
        }
        return 0;
    }
};

static_assert(System::Hardware::Scripting::Lang::HostContext<MockHostContext>);

} // namespace ScriptingComponentsTestSupport

TEST(ValueOperationsTest, BinaryArithmeticComparisonEqualityAndStrings) {
    using namespace System::Hardware::Scripting::Lang;
    using ScriptingComponentsTestSupport::makeToken;

    const Value addRes = evalBinaryOp(makeToken(TokenType::Plus, "+"), int64_t{10}, int64_t{5});
    ASSERT_TRUE(std::holds_alternative<int64_t>(addRes));
    EXPECT_EQ(std::get<int64_t>(addRes), 15);

    const Value subRes = evalBinaryOp(makeToken(TokenType::Minus, "-"), int64_t{10}, int64_t{3});
    ASSERT_TRUE(std::holds_alternative<int64_t>(subRes));
    EXPECT_EQ(std::get<int64_t>(subRes), 7);

    const Value mulRes = evalBinaryOp(makeToken(TokenType::Star, "*"), int64_t{6}, int64_t{7});
    ASSERT_TRUE(std::holds_alternative<int64_t>(mulRes));
    EXPECT_EQ(std::get<int64_t>(mulRes), 42);

    const Value divRes = evalBinaryOp(makeToken(TokenType::Slash, "/"), int64_t{42}, int64_t{6});
    ASSERT_TRUE(std::holds_alternative<int64_t>(divRes));
    EXPECT_EQ(std::get<int64_t>(divRes), 7);

    const Value ltTrue = evalBinaryOp(makeToken(TokenType::Less, "<"), int64_t{2}, int64_t{5});
    ASSERT_TRUE(std::holds_alternative<bool>(ltTrue));
    EXPECT_TRUE(std::get<bool>(ltTrue));

    const Value ltFalse = evalBinaryOp(makeToken(TokenType::Less, "<"), int64_t{5}, int64_t{2});
    ASSERT_TRUE(std::holds_alternative<bool>(ltFalse));
    EXPECT_FALSE(std::get<bool>(ltFalse));

    const Value eqTrue = evalBinaryOp(makeToken(TokenType::EqualEqual, "=="), std::string("abc"), std::string("abc"));
    ASSERT_TRUE(std::holds_alternative<bool>(eqTrue));
    EXPECT_TRUE(std::get<bool>(eqTrue));

    const Value eqDiffType = evalBinaryOp(makeToken(TokenType::EqualEqual, "=="), int64_t{1}, true);
    ASSERT_TRUE(std::holds_alternative<bool>(eqDiffType));
    EXPECT_FALSE(std::get<bool>(eqDiffType));

    const Value neTrue = evalBinaryOp(makeToken(TokenType::BangEqual, "!="), int64_t{1}, int64_t{2});
    ASSERT_TRUE(std::holds_alternative<bool>(neTrue));
    EXPECT_TRUE(std::get<bool>(neTrue));

    const Value concatRes = evalBinaryOp(makeToken(TokenType::Plus, "+"), std::string("65"), std::string("C02"));
    ASSERT_TRUE(std::holds_alternative<std::string>(concatRes));
    EXPECT_EQ(std::get<std::string>(concatRes), "65C02");
}

TEST(ValueOperationsTest, DivisionErrorsAndUnaryOperations) {
    using namespace System::Hardware::Scripting::Lang;
    using ScriptingComponentsTestSupport::makeToken;

    EXPECT_THROW(
        static_cast<void>(evalBinaryOp(makeToken(TokenType::Slash, "/"), int64_t{10}, int64_t{0})),
        RuntimeError);

    EXPECT_THROW(
        static_cast<void>(evalBinaryOp(
            makeToken(TokenType::Slash, "/"),
            std::numeric_limits<int64_t>::min(),
            int64_t{-1})),
        RuntimeError);

    const Value bangZero = evalUnaryOp(makeToken(TokenType::Bang, "!"), int64_t{0});
    ASSERT_TRUE(std::holds_alternative<bool>(bangZero));
    EXPECT_TRUE(std::get<bool>(bangZero));

    const Value bangStr = evalUnaryOp(makeToken(TokenType::Bang, "!"), std::string("hi"));
    ASSERT_TRUE(std::holds_alternative<bool>(bangStr));
    EXPECT_FALSE(std::get<bool>(bangStr));

    const Value negRes = evalUnaryOp(makeToken(TokenType::Minus, "-"), int64_t{15});
    ASSERT_TRUE(std::holds_alternative<int64_t>(negRes));
    EXPECT_EQ(std::get<int64_t>(negRes), -15);

    EXPECT_THROW(
        static_cast<void>(evalUnaryOp(makeToken(TokenType::Minus, "-"), std::string("bad"))),
        RuntimeError);

    EXPECT_THROW(
        static_cast<void>(evalBinaryOp(makeToken(TokenType::Plus, "+"), int64_t{1}, std::string("bad"))),
        RuntimeError);

    EXPECT_THROW(
        static_cast<void>(evalBinaryOp(makeToken(TokenType::Minus, "-"), true, int64_t{1})),
        RuntimeError);
}

TEST(BuiltinRegistryTest, RegistrationLookupOverwriteAndVectorOverload) {
    using namespace System::Hardware::Scripting::Lang;

    BuiltinRegistry registry;
    registry.define("emu.step", [](std::span<const Value> args) -> Value {
        if (args.empty()) {
            return int64_t{1};
        }
        return args[0];
    });
    registry.define("custom.ping", [](std::span<const Value>) -> Value {
        return std::string("pong_v1");
    });

    EXPECT_TRUE(registry.hasNamespace("emu"));
    EXPECT_TRUE(registry.hasNamespace("custom"));
    EXPECT_FALSE(registry.hasNamespace("unknown"));

    const BuiltinFunc* stepMember = registry.findMember("emu", "step");
    ASSERT_NE(stepMember, nullptr);
    const std::array<Value, 1> stepArgs{int64_t{5}};
    const Value stepResult = (*stepMember)(stepArgs);
    ASSERT_TRUE(std::holds_alternative<int64_t>(stepResult));
    EXPECT_EQ(std::get<int64_t>(stepResult), 5);

    EXPECT_EQ(registry.findMember("emu", "missing"), nullptr);
    EXPECT_EQ(registry.findMember("unknown", "step"), nullptr);
    EXPECT_EQ(registry.find("emu.missing"), nullptr);

    const BuiltinFunc* pingFull = registry.find("custom.ping");
    ASSERT_NE(pingFull, nullptr);
    const Value pingV1 = (*pingFull)(std::span<const Value>{});
    ASSERT_TRUE(std::holds_alternative<std::string>(pingV1));
    EXPECT_EQ(std::get<std::string>(pingV1), "pong_v1");

    // Overwrite existing builtin and verify constrained const std::vector<Value>& overload.
    registry.define("custom.ping", [](const std::vector<Value>& args) -> Value {
        return static_cast<int64_t>(args.size()) + int64_t{100};
    });

    const BuiltinFunc* pingUpdatedFull = registry.find("custom.ping");
    const BuiltinFunc* pingUpdatedMember = registry.findMember("custom", "ping");
    ASSERT_NE(pingUpdatedFull, nullptr);
    ASSERT_EQ(pingUpdatedFull, pingUpdatedMember);

    const std::array<Value, 2> twoArgs{int64_t{7}, std::string("x")};
    const Value pingV2 = (*pingUpdatedFull)(twoArgs);
    ASSERT_TRUE(std::holds_alternative<int64_t>(pingV2));
    EXPECT_EQ(std::get<int64_t>(pingV2), 102);
}

TEST(ScopeStackTest, GlobalsShadowingMutationPoolingAndExceptionSafety) {
    using namespace System::Hardware::Scripting::Lang;
    using ScriptingComponentsTestSupport::makeToken;

    ScopeStack scopes;
    scopes.define("globalVar", int64_t{10});
    scopes.define("shadowed", std::string("outer"));

    const Value initialGlobal = scopes.get(makeToken(TokenType::Identifier, "globalVar"));
    ASSERT_TRUE(std::holds_alternative<int64_t>(initialGlobal));
    EXPECT_EQ(std::get<int64_t>(initialGlobal), 10);

    scopes.assign(makeToken(TokenType::Identifier, "globalVar"), int64_t{20});
    const Value updatedGlobal = scopes.get(makeToken(TokenType::Identifier, "globalVar"));
    ASSERT_TRUE(std::holds_alternative<int64_t>(updatedGlobal));
    EXPECT_EQ(std::get<int64_t>(updatedGlobal), 20);

    {
        const auto inner = scopes.enterScope();
        scopes.define("shadowed", std::string("inner"));
        scopes.define("innerOnly", int64_t{99});
        scopes.assign(makeToken(TokenType::Identifier, "globalVar"), int64_t{30});

        const Value shadowedInner = scopes.get(makeToken(TokenType::Identifier, "shadowed"));
        ASSERT_TRUE(std::holds_alternative<std::string>(shadowedInner));
        EXPECT_EQ(std::get<std::string>(shadowedInner), "inner");

        const Value innerVal = scopes.get(makeToken(TokenType::Identifier, "innerOnly"));
        ASSERT_TRUE(std::holds_alternative<int64_t>(innerVal));
        EXPECT_EQ(std::get<int64_t>(innerVal), 99);
    }

    const Value restoredShadow = scopes.get(makeToken(TokenType::Identifier, "shadowed"));
    ASSERT_TRUE(std::holds_alternative<std::string>(restoredShadow));
    EXPECT_EQ(std::get<std::string>(restoredShadow), "outer");

    const Value mutatedGlobal = scopes.get(makeToken(TokenType::Identifier, "globalVar"));
    ASSERT_TRUE(std::holds_alternative<int64_t>(mutatedGlobal));
    EXPECT_EQ(std::get<int64_t>(mutatedGlobal), 30);

    EXPECT_THROW(
        static_cast<void>(scopes.get(makeToken(TokenType::Identifier, "innerOnly"))),
        RuntimeError);

    // Pool recycling across multiple scopes should never leak stale bindings.
    for (int i = 0; i < 20; ++i) {
        const auto pooled = scopes.enterScope();
        if (i == 0) {
            scopes.define("staleVar", int64_t{123});
        } else {
            EXPECT_THROW(
                static_cast<void>(scopes.get(makeToken(TokenType::Identifier, "staleVar"))),
                RuntimeError);
        }
    }

    // Exception thrown inside a nested scope must still restore the parent scope.
    try {
        const auto guard = scopes.enterScope();
        scopes.define("exceptionLocal", int64_t{777});
        throw std::runtime_error("unwinding");
    } catch (const std::runtime_error&) {
        // Expected unwind
    }

    EXPECT_THROW(
        static_cast<void>(scopes.get(makeToken(TokenType::Identifier, "exceptionLocal"))),
        RuntimeError);
    const Value globalAfterThrow = scopes.get(makeToken(TokenType::Identifier, "globalVar"));
    ASSERT_TRUE(std::holds_alternative<int64_t>(globalAfterThrow));
    EXPECT_EQ(std::get<int64_t>(globalAfterThrow), 30);
}

TEST(ChangeTrackerTest, TracksChangesAndResetsOnClear) {
    using namespace System::Hardware::Scripting::Lang;
    using ScriptingComponentsTestSupport::makeToken;

    const ChangedExpr exprA{nullptr, makeToken(TokenType::Changed, "changed")};
    const ChangedExpr exprB{nullptr, makeToken(TokenType::Changed, "changed")};
    ChangeTracker tracker;

    EXPECT_FALSE(tracker.checkAndUpdate(&exprA, int64_t{42}));
    EXPECT_FALSE(tracker.checkAndUpdate(&exprA, int64_t{42}));
    EXPECT_TRUE(tracker.checkAndUpdate(&exprA, int64_t{43}));
    EXPECT_FALSE(tracker.checkAndUpdate(&exprA, int64_t{43}));

    EXPECT_FALSE(tracker.checkAndUpdate(&exprB, std::string("init")));
    EXPECT_TRUE(tracker.checkAndUpdate(&exprB, std::string("next")));

    tracker.clear();

    EXPECT_FALSE(tracker.checkAndUpdate(&exprA, int64_t{43}));
    EXPECT_FALSE(tracker.checkAndUpdate(&exprB, std::string("next")));
}

TEST(ScriptCompilerTest, CompilesProgramsExpressionsAndValidatesErrors) {
    using namespace System::Hardware::Scripting::Lang;

    const auto stmts = ScriptCompiler::compileProgram("let x = 1 + 2; print x;");
    EXPECT_EQ(stmts.size(), 2U);

    EXPECT_THROW(
        static_cast<void>(ScriptCompiler::compileProgram("let x = @;")),
        ParseError);
    const auto recoveredStmts = ScriptCompiler::compileProgram("let = 5;");
    EXPECT_TRUE(recoveredStmts.empty());

    EXPECT_THROW(
        static_cast<void>(ScriptCompiler::compileExpression("1 + * 2")),
        ParseError);

    const auto expr = ScriptCompiler::compileExpression("1 + 2 * 3");
    EXPECT_NE(expr, nullptr);

    const auto emptyExpr = ScriptCompiler::compileExpression("");
    EXPECT_EQ(emptyExpr, nullptr);

    std::string error;
    EXPECT_TRUE(ScriptCompiler::validateExpression("REG == $2A && (1 + 2) < 10", &error));
    EXPECT_TRUE(error.empty());

    EXPECT_FALSE(ScriptCompiler::validateExpression("", &error));
    EXPECT_EQ(error, "Expression is empty");

    error.clear();
    EXPECT_FALSE(ScriptCompiler::validateExpression("@invalid", &error));
    EXPECT_FALSE(error.empty());

    error.clear();
    EXPECT_FALSE(ScriptCompiler::validateExpression("1 + * 2", &error));
    EXPECT_FALSE(error.empty());

    EXPECT_TRUE(ScriptCompiler::validateExpression("1 + 2"));
}

TEST(ScriptOutputBufferTest, AppendSnapshotClearAndBoundedCapacity) {
    Hardware::ScriptOutputBuffer buffer;

    EXPECT_TRUE(buffer.Snapshot().empty());

    buffer.Append("first");
    buffer.Append("second");

    const auto snap = buffer.Snapshot();
    ASSERT_EQ(snap.size(), 2U);
    EXPECT_EQ(snap[0], "first");
    EXPECT_EQ(snap[1], "second");

    buffer.Clear();
    EXPECT_TRUE(buffer.Snapshot().empty());

    constexpr std::size_t totalLines = Hardware::ScriptOutputBuffer::kMaxOutputLines + 50U;
    for (std::size_t i = 0; i < totalLines; ++i) {
        buffer.Append("line " + std::to_string(i));
    }

    const auto bounded = buffer.Snapshot();
    ASSERT_EQ(bounded.size(), Hardware::ScriptOutputBuffer::kMaxOutputLines);
    EXPECT_EQ(bounded.front(), "line 50");
    EXPECT_EQ(bounded.back(), "line " + std::to_string(totalLines - 1U));
}

TEST(BasicInterpreterHostContextTest, ResolvesMockHostContextBuiltinsAndAbortFlag) {
    using namespace System::Hardware::Scripting::Lang;
    using ScriptingComponentsTestSupport::MockHostContext;

    BasicInterpreter<MockHostContext> interpreter;
    interpreter.hostContext().regValue = 0x2A;
    interpreter.hostContext().vramValueAt10 = 0x99;

    std::vector<int64_t> emitted;
    interpreter.defineBuiltin("custom.emit", [&](std::span<const Value> args) -> Value {
        if (args.size() == 2 &&
            std::holds_alternative<int64_t>(args[0]) &&
            std::holds_alternative<int64_t>(args[1])) {
            emitted.push_back(std::get<int64_t>(args[0]));
            emitted.push_back(std::get<int64_t>(args[1]));
        }
        return std::monostate{};
    });

    const auto stmts = ScriptCompiler::compileProgram("custom.emit(REG, VRAM[$10]);");
    interpreter.interpret(stmts);

    ASSERT_EQ(emitted.size(), 2U);
    EXPECT_EQ(emitted[0], 0x2A);
    EXPECT_EQ(emitted[1], 0x99);

    std::atomic<bool> abortFlag{false};
    int loopCount = 0;
    interpreter.defineBuiltin("custom.tick", [&](std::span<const Value>) -> Value {
        ++loopCount;
        if (loopCount >= 3) {
            abortFlag.store(true, std::memory_order_relaxed);
        }
        return std::monostate{};
    });
    interpreter.setAbortFlag(&abortFlag);

    const auto loopStmts = ScriptCompiler::compileProgram("while (true) { custom.tick(); }");
    EXPECT_THROW(interpreter.interpret(loopStmts), std::runtime_error);
    EXPECT_EQ(loopCount, 3);
}
