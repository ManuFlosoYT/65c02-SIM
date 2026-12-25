#include <gtest/gtest.h>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/BreakpointManager.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

class BreakpointExpressionTest : public ::testing::Test {
protected:
    void SetUp() override {
        bus.RegisterDevice(0x0000, 0xFFFF, &ram);
        cpu.Reset();
    }

    Bus bus;
    RAM ram{0x10000};
    CPU cpu;
    BreakpointManager bpManager;
};

TEST_F(BreakpointExpressionTest, Validation) {
    std::string err;
    EXPECT_FALSE(BreakpointManager::ValidateExpression("", &err));
    EXPECT_FALSE(BreakpointManager::ValidateExpression("PC == &&", &err));
    EXPECT_TRUE(BreakpointManager::ValidateExpression("PC == $8000 && A > $10 || MEM[$0200] changed", &err));
}

TEST_F(BreakpointExpressionTest, ComplexExpressionEvaluate) {
    Breakpoint bp;
    bp.label = "ComplexWatchpoint";
    BreakCondition cond;
    cond.type = BreakpointType::Expression;
    cond.expression = "PC == $8000 && A > $10 || MEM[$0200] changed";
    bp.conditions.push_back(cond);

    uint32_t id = bpManager.AddBreakpoint(std::move(bp));
    ASSERT_GT(id, 0U);

    cpu.PC = 0x1000;
    cpu.A = 0x00;
    bus.WriteDirect(0x0200, 0x00);

    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);

    cpu.PC = 0x8000;
    cpu.A = 0x05;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);

    cpu.A = 0x15;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), id);

    cpu.PC = 0x1000;
    cpu.A = 0x00;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);

    bus.WriteDirect(0x0200, 0x55);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), id);

    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
}

TEST_F(BreakpointExpressionTest, RegisterChangedExpression) {
    Breakpoint bp;
    BreakCondition cond;
    cond.type = BreakpointType::Expression;
    cond.expression = "X changed";
    bp.conditions.push_back(cond);

    uint32_t id = bpManager.AddBreakpoint(std::move(bp));
    ASSERT_GT(id, 0U);

    cpu.X = 0x10;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);

    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);

    cpu.X = 0x11;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), id);

    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
}

TEST_F(BreakpointExpressionTest, FastPathClassificationAndGating) {
    // Simple PC breakpoint
    Breakpoint simplePc;
    simplePc.conditions.push_back({.type = BreakpointType::PCAddress, .address = 0x2000});
    const uint32_t simpleId = bpManager.AddBreakpoint(std::move(simplePc));
    EXPECT_TRUE(bpManager.HasAnyBreakpointsFast());
    EXPECT_FALSE(bpManager.HasComplexBreakpoints());
    EXPECT_FALSE(bpManager.HasAlwaysComplexFast());
    EXPECT_TRUE(bpManager.IsPCBreakpoint(0x2000));
    EXPECT_TRUE(bpManager.NeedsEvaluate(0x2000));
    EXPECT_FALSE(bpManager.NeedsEvaluate(0x2001));
    bpManager.RemoveBreakpoint(simpleId);

    // PC-gated compound AND breakpoint
    Breakpoint pcGated;
    pcGated.compoundOp = LogicOp::And;
    pcGated.conditions.push_back({.type = BreakpointType::PCAddress, .address = 0x3000});
    pcGated.conditions.push_back({.type = BreakpointType::RegisterCondition, .reg = RegisterId::A, .op = CompareOp::Equal, .value = 0x05});
    const uint32_t pcGatedId = bpManager.AddBreakpoint(std::move(pcGated));
    EXPECT_TRUE(bpManager.HasComplexBreakpoints());
    EXPECT_FALSE(bpManager.HasAlwaysComplexFast());
    EXPECT_TRUE(bpManager.NeedsEvaluate(0x3000));
    EXPECT_FALSE(bpManager.NeedsEvaluate(0x3001));
    bpManager.RemoveBreakpoint(pcGatedId);

    // Watchpoint-gated compound AND breakpoint
    Breakpoint wpGated;
    wpGated.compoundOp = LogicOp::And;
    wpGated.conditions.push_back({.type = BreakpointType::MemoryWatchpoint, .address = 0x0400});
    wpGated.conditions.push_back({.type = BreakpointType::RegisterCondition, .reg = RegisterId::A, .op = CompareOp::Equal, .value = 0x09});
    const uint32_t wpGatedId = bpManager.AddBreakpoint(std::move(wpGated));
    EXPECT_TRUE(bpManager.HasWatchpointsFast());
    EXPECT_FALSE(bpManager.HasAlwaysComplexFast());
    EXPECT_FALSE(bpManager.HasWatchpointTriggeredFast());
    EXPECT_FALSE(bpManager.NeedsEvaluate(0x1000));
    bpManager.NotifyWrite(0x0400, 0x09);
    EXPECT_TRUE(bpManager.HasWatchpointTriggeredFast());
    EXPECT_TRUE(bpManager.NeedsEvaluate(0x1000));
    cpu.A = 0x09;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), wpGatedId);
    EXPECT_FALSE(bpManager.HasWatchpointTriggeredFast());
    bpManager.RemoveBreakpoint(wpGatedId);

    // Always-complex breakpoint
    Breakpoint alwaysComplex;
    alwaysComplex.conditions.push_back({.type = BreakpointType::RegisterCondition, .reg = RegisterId::X, .op = CompareOp::Equal, .value = 0x02});
    bpManager.AddBreakpoint(std::move(alwaysComplex));
    EXPECT_TRUE(bpManager.HasAlwaysComplexFast());
    EXPECT_TRUE(bpManager.NeedsEvaluate(0x1234));
}

TEST_F(BreakpointExpressionTest, RpnArithmeticShortCircuitAndChangedCleanup) {
    Breakpoint arithBp;
    BreakCondition arithCond;
    arithCond.type = BreakpointType::Expression;
    arithCond.expression = "(MEM[$0200] + 2) * 3 - 1 == 14 && (10 / 2) == 5";
    arithBp.conditions.push_back(arithCond);
    const uint32_t arithId = bpManager.AddBreakpoint(std::move(arithBp));

    bus.WriteDirect(0x0200, 2);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
    bus.WriteDirect(0x0200, 3);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), arithId);
    bpManager.RemoveBreakpoint(arithId);

    // Short-circuit && must skip RHS division by zero when A == 0
    Breakpoint shortCircuitBp;
    BreakCondition scCond;
    scCond.type = BreakpointType::Expression;
    scCond.expression = "A != 0 && (10 / A) > 2";
    shortCircuitBp.conditions.push_back(scCond);
    const uint32_t scId = bpManager.AddBreakpoint(std::move(shortCircuitBp));

    cpu.A = 0;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
    cpu.A = 2;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), scId);
    cpu.A = 5;
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
    bpManager.RemoveBreakpoint(scId);

    // Removing and re-adding a changed breakpoint must not compare against stale prior state
    Breakpoint changedBp;
    BreakCondition chCond;
    chCond.type = BreakpointType::Expression;
    chCond.expression = "MEM[$0201] changed";
    changedBp.conditions.push_back(chCond);
    const uint32_t firstId = bpManager.AddBreakpoint(changedBp);

    bus.WriteDirect(0x0201, 0x10);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
    bpManager.RemoveBreakpoint(firstId);

    const uint32_t secondId = bpManager.AddBreakpoint(changedBp);
    bus.WriteDirect(0x0201, 0x20);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), 0U);
    bus.WriteDirect(0x0201, 0x21);
    EXPECT_EQ(bpManager.Evaluate(cpu, bus), secondId);
}

