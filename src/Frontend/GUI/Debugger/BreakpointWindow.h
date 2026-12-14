#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Core/BreakpointConditionEvaluator.h"

namespace Hardware {
class BreakpointManager;
}  // namespace Hardware

namespace GUI {

class BreakpointPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Breakpoints; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Breakpoints"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    struct FormState {
        Hardware::BreakpointType type = Hardware::BreakpointType::PCAddress;
        Hardware::RegisterId reg = Hardware::RegisterId::A;
        Hardware::FlagId flag = Hardware::FlagId::Z;
        Hardware::CompareOp op = Hardware::CompareOp::Equal;
        Hardware::LogicOp compoundOp = Hardware::LogicOp::And;
        uint16_t address = 0;
        uint16_t value = 0;
        bool hitOnce = false;
        std::array<char, 64> labelBuf{};
        std::array<char, 256> exprBuf{};
        std::string exprError;
        std::vector<Hardware::BreakCondition> conditions;
    };

    [[nodiscard]] Hardware::BreakCondition BuildConditionFromForm() const;
    [[nodiscard]] bool TryBuildCondition(Hardware::BreakCondition& outCond);
    void DrawConditionForm(float scale);
    void DrawHelperSection(float scale);
    void DrawConditionList();

    FormState form_;
    const Hardware::BreakpointManager* lastManager_ = nullptr;
    uint64_t lastVersion_ = UINT64_MAX;
    std::vector<Hardware::Breakpoint> bpSnapshot_;
};

}  // namespace GUI
