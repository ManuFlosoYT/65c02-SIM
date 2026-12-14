#include "Frontend/GUI/Debugger/BreakpointWindow.h"

#include <imgui.h>

#include <array>
#include <string>
#include <utility>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Hardware/Core/BreakpointManager.h"

namespace GUI {

namespace {

constexpr std::array<const char*, 6> kTypeNames = {
    "PC Address", "Register", "Flag", "Memory Value", "Watchpoint", "Expression"};
constexpr std::array<const char*, 6> kOpNames = {"==", "!=", "<", "<=", ">", ">="};
constexpr std::array<const char*, 5> kRegNames = {"A", "X", "Y", "SP", "PC"};
constexpr std::array<const char*, 7> kFlagNames = {"C", "Z", "I", "D", "B", "V", "N"};
constexpr std::array<const char*, 2> kLogicOps = {"AND", "OR"};

static_assert(kTypeNames.size() == static_cast<size_t>(Hardware::BreakpointType::Expression) + 1);
static_assert(kOpNames.size() == static_cast<size_t>(Hardware::CompareOp::GreaterEqual) + 1);
static_assert(kRegNames.size() == static_cast<size_t>(Hardware::RegisterId::PC) + 1);
static_assert(kFlagNames.size() == static_cast<size_t>(Hardware::FlagId::N) + 1);
static_assert(kLogicOps.size() == static_cast<size_t>(Hardware::LogicOp::Or) + 1);

struct QuickBreakpointPreset {
    const char* label;
    bool newRow;
    Hardware::BreakpointType type;
    Hardware::RegisterId reg = Hardware::RegisterId::A;
    Hardware::FlagId flag = Hardware::FlagId::Z;
    Hardware::CompareOp op = Hardware::CompareOp::Equal;
    bool setValue = false;
    uint16_t value = 0;
    bool clearExpr = false;
};

constexpr std::array<QuickBreakpointPreset, 9> kQuickPresets = {{
    {"PC == addr", true, Hardware::BreakpointType::PCAddress},
    {"A == val", false, Hardware::BreakpointType::RegisterCondition, Hardware::RegisterId::A},
    {"X == val", false, Hardware::BreakpointType::RegisterCondition, Hardware::RegisterId::X},
    {"Y == val", false, Hardware::BreakpointType::RegisterCondition, Hardware::RegisterId::Y},
    {"[addr] == val", true, Hardware::BreakpointType::MemoryCondition},
    {"Write @ addr", false, Hardware::BreakpointType::MemoryWatchpoint},
    {"Z flag set", false, Hardware::BreakpointType::FlagCondition, Hardware::RegisterId::A, Hardware::FlagId::Z, Hardware::CompareOp::Equal, true, 1},
    {"C flag set", false, Hardware::BreakpointType::FlagCondition, Hardware::RegisterId::A, Hardware::FlagId::C, Hardware::CompareOp::Equal, true, 1},
    {"Expression", false, Hardware::BreakpointType::Expression, Hardware::RegisterId::A, Hardware::FlagId::Z, Hardware::CompareOp::Equal, false, 0, true},
}};

static_assert(kQuickPresets.size() == 9);
static_assert(kQuickPresets[0].newRow);

void DrawBreakpointList(Hardware::BreakpointManager& manager, const std::vector<Hardware::Breakpoint>& bpList) {
    if (bpList.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted("No breakpoints defined.");
        ImGui::PopStyleColor();
        return;
    }

    if (ImGui::BeginTable("BreakpointTable", 6,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                          ImVec2(0, ImGui::GetContentRegionAvail().y * 0.4F))) {
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0F);
        ImGui::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 30.0F);
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 80.0F);
        ImGui::TableSetupColumn("Conditions", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Hits", ImGuiTableColumnFlags_WidthFixed, 45.0F);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0F);
        ImGui::TableHeadersRow();

        uint32_t removeId = 0;
        for (const auto& entry : bpList) {
            ImGui::PushID(static_cast<int>(entry.id));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();

            bool enabled = entry.enabled;
            if (ImGui::Checkbox("##en", &enabled)) {
                manager.SetEnabled(entry.id, enabled);
            }

            ImGui::TableNextColumn();
            ImGui::Text("#%u", entry.id);

            ImGui::TableNextColumn();
            if (entry.label.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextUnformatted("-");
                ImGui::PopStyleColor();
            } else {
                ImGui::TextUnformatted(entry.label.c_str());
            }

            ImGui::TableNextColumn();
            const std::string summary = Hardware::BreakpointConditionEvaluator::BreakpointSummary(entry);
            ImGui::TextUnformatted(summary.c_str());

            ImGui::TableNextColumn();
            ImGui::Text("%llu", static_cast<unsigned long long>(entry.hitCount));

            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.3F, 0.3F, 1.0F));
            if (ImGui::SmallButton("X##del")) {
                removeId = entry.id;
            }
            ImGui::PopStyleColor();
            ImGui::PopID();
        }

        ImGui::EndTable();

        if (removeId > 0) {
            manager.RemoveBreakpoint(removeId);
        }
    }
}

}  // namespace

void BreakpointPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    lastManager_ = nullptr;
    lastVersion_ = UINT64_MAX;
    bpSnapshot_.clear();
}

void BreakpointPanel::Reset() {
    OnBackendChanged(nullptr);
    form_ = FormState{};
}

Hardware::BreakCondition BreakpointPanel::BuildConditionFromForm() const {
    Hardware::BreakCondition cond;
    cond.type = form_.type;
    cond.reg = form_.reg;
    cond.flag = form_.flag;
    cond.op = form_.op;
    cond.address = form_.address;
    cond.value = form_.value;
    cond.expression = form_.exprBuf.data();
    return cond;
}

bool BreakpointPanel::TryBuildCondition(Hardware::BreakCondition& outCond) {
    if (form_.type == Hardware::BreakpointType::Expression) {
        std::string err;
        if (!Hardware::BreakpointManager::ValidateExpression(form_.exprBuf.data(), &err)) {
            form_.exprError = std::move(err);
            return false;
        }
        form_.exprError.clear();
    }
    outCond = BuildConditionFromForm();
    return true;
}

void BreakpointPanel::DrawConditionForm(float scale) {
    int typeIndex = static_cast<int>(form_.type);
    ImGui::PushItemWidth(160.0F * scale);
    if (ImGui::Combo("Type", &typeIndex, kTypeNames.data(), static_cast<int>(kTypeNames.size()))) {
        form_.type = static_cast<Hardware::BreakpointType>(typeIndex);
    }
    ImGui::PopItemWidth();

    ImGui::PushItemWidth(100.0F * scale);
    switch (form_.type) {
        case Hardware::BreakpointType::PCAddress:
            ImGui::InputScalar("Address##cond", ImGuiDataType_U16, &form_.address, nullptr, nullptr, "%04X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            break;

        case Hardware::BreakpointType::RegisterCondition: {
            int regIndex = static_cast<int>(form_.reg);
            if (ImGui::Combo("Register", &regIndex, kRegNames.data(), static_cast<int>(kRegNames.size()))) {
                form_.reg = static_cast<Hardware::RegisterId>(regIndex);
            }
            ImGui::SameLine();
            int opIndex = static_cast<int>(form_.op);
            if (ImGui::Combo("Op##reg", &opIndex, kOpNames.data(), static_cast<int>(kOpNames.size()))) {
                form_.op = static_cast<Hardware::CompareOp>(opIndex);
            }
            ImGui::SameLine();
            ImGui::InputScalar("Value##reg", ImGuiDataType_U16, &form_.value, nullptr, nullptr, "%04X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            break;
        }

        case Hardware::BreakpointType::FlagCondition: {
            int flagIndex = static_cast<int>(form_.flag);
            if (ImGui::Combo("Flag", &flagIndex, kFlagNames.data(), static_cast<int>(kFlagNames.size()))) {
                form_.flag = static_cast<Hardware::FlagId>(flagIndex);
            }
            ImGui::SameLine();
            int opIndex = static_cast<int>(form_.op);
            if (ImGui::Combo("Op##flag", &opIndex, kOpNames.data(), static_cast<int>(kOpNames.size()))) {
                form_.op = static_cast<Hardware::CompareOp>(opIndex);
            }
            ImGui::SameLine();
            ImGui::InputScalar("Value##flag", ImGuiDataType_U16, &form_.value, nullptr, nullptr, "%X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            break;
        }

        case Hardware::BreakpointType::MemoryCondition: {
            ImGui::InputScalar("Address##mem", ImGuiDataType_U16, &form_.address, nullptr, nullptr, "%04X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            ImGui::SameLine();
            int opIndex = static_cast<int>(form_.op);
            if (ImGui::Combo("Op##mem", &opIndex, kOpNames.data(), static_cast<int>(kOpNames.size()))) {
                form_.op = static_cast<Hardware::CompareOp>(opIndex);
            }
            ImGui::SameLine();
            ImGui::InputScalar("Value##mem", ImGuiDataType_U16, &form_.value, nullptr, nullptr, "%02X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            break;
        }

        case Hardware::BreakpointType::MemoryWatchpoint:
            ImGui::InputScalar("Address##wp", ImGuiDataType_U16, &form_.address, nullptr, nullptr, "%04X",
                               ImGuiInputTextFlags_CharsHexadecimal);
            break;

        case Hardware::BreakpointType::Expression: {
            ImGui::PopItemWidth();
            ImGui::PushItemWidth(360.0F * scale);
            if (ImGui::InputTextWithHint("Expression##expr", "e.g. PC == $8000 && A > $10 || MEM[$0200] changed",
                                         form_.exprBuf.data(), form_.exprBuf.size())) {
                form_.exprError.clear();
            }
            if (!form_.exprError.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.4F, 0.4F, 1.0F));
                ImGui::TextUnformatted(form_.exprError.c_str());
                ImGui::PopStyleColor();
            }
            ImGui::PushItemWidth(100.0F * scale);
            break;
        }
    }
    ImGui::PopItemWidth();
}

void BreakpointPanel::DrawHelperSection(float scale) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("Quick Breakpoints");
    ImGui::PopStyleColor();

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0F * scale, 3.0F * scale));

    for (const auto& preset : kQuickPresets) {
        if (!preset.newRow) {
            ImGui::SameLine();
        }
        if (ImGui::Button(preset.label)) {
            form_.type = preset.type;
            form_.reg = preset.reg;
            form_.flag = preset.flag;
            form_.op = preset.op;
            if (preset.setValue) {
                form_.value = preset.value;
            }
            form_.conditions.clear();
            if (preset.clearExpr) {
                form_.exprBuf.fill(0);
                form_.exprError.clear();
            }
        }
    }

    ImGui::PopStyleVar();
}

void BreakpointPanel::DrawConditionList() {
    if (form_.conditions.empty()) {
        return;
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted("Pending conditions:");
    ImGui::PopStyleColor();

    int removeIdx = -1;
    for (size_t idx = 0; idx < form_.conditions.size(); idx++) {
        ImGui::Bullet();
        ImGui::SameLine();
        ImGui::TextUnformatted(Hardware::BreakpointConditionEvaluator::ConditionToString(form_.conditions[idx]).c_str());
        ImGui::SameLine();
        const std::string btnLabel = "X##cond" + std::to_string(idx);
        if (ImGui::SmallButton(btnLabel.c_str())) {
            removeIdx = static_cast<int>(idx);
        }
    }
    if (removeIdx >= 0) {
        form_.conditions.erase(form_.conditions.begin() + removeIdx);
    }
}

void BreakpointPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }

    auto& manager = ctx.backend->GetBreakpointManager();
    const uint64_t currentVersion = manager.GetVersion();
    if (&manager != lastManager_ || currentVersion != lastVersion_) {
        bpSnapshot_ = manager.GetBreakpointsSnapshot();
        lastManager_ = &manager;
        lastVersion_ = currentVersion;
    }

    int activeCount = 0;
    for (const auto& entry : bpSnapshot_) {
        if (entry.enabled) {
            activeCount++;
        }
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("Breakpoints");
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    const std::string activeText = "(" + std::to_string(activeCount) + " active)";
    ImGui::TextUnformatted(activeText.c_str());
    ImGui::PopStyleColor();
    const float clearBtnWidth = ImGui::CalcTextSize("Clear All").x + (ImGui::GetStyle().FramePadding.x * 2.0F);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - clearBtnWidth + ImGui::GetCursorPosX() -
                    ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button("Clear All") && !bpSnapshot_.empty()) {
        manager.ClearAll();
    }

    ImGui::Separator();

    DrawBreakpointList(manager, bpSnapshot_);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    DrawHelperSection(ctx.uiScale);

    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("New Breakpoint");
    ImGui::PopStyleColor();

    DrawConditionForm(ctx.uiScale);

    ImGui::Spacing();

    if (ImGui::Button("Add Condition")) {
        if (Hardware::BreakCondition cond; TryBuildCondition(cond)) {
            form_.conditions.push_back(std::move(cond));
            if (form_.type == Hardware::BreakpointType::Expression) {
                form_.exprBuf.fill(0);
            }
        }
    }
    ImGui::SameLine();

    int compoundOpIndex = static_cast<int>(form_.compoundOp);
    ImGui::PushItemWidth(75.0F * ctx.uiScale);
    if (ImGui::Combo("Logic##compound", &compoundOpIndex, kLogicOps.data(), static_cast<int>(kLogicOps.size()))) {
        form_.compoundOp = static_cast<Hardware::LogicOp>(compoundOpIndex);
    }
    ImGui::PopItemWidth();

    DrawConditionList();

    ImGui::Spacing();

    ImGui::Checkbox("Hit Once (auto-disable)", &form_.hitOnce);

    ImGui::PushItemWidth(200.0F * ctx.uiScale);
    ImGui::InputText("Label", form_.labelBuf.data(), form_.labelBuf.size());
    ImGui::PopItemWidth();

    ImGui::Spacing();

    if (ImGui::Button("Create Breakpoint")) {
        bool canCreate = true;
        if (form_.conditions.empty()) {
            if (Hardware::BreakCondition cond; TryBuildCondition(cond)) {
                form_.conditions.push_back(std::move(cond));
            } else {
                canCreate = false;
            }
        }
        if (canCreate && !form_.conditions.empty()) {
            Hardware::Breakpoint newBp;
            newBp.hitOnce = form_.hitOnce;
            newBp.compoundOp = form_.compoundOp;
            newBp.label = std::string(form_.labelBuf.data());
            newBp.conditions = form_.conditions;

            manager.AddBreakpoint(std::move(newBp));

            form_.conditions.clear();
            form_.hitOnce = false;
            form_.labelBuf.fill(0);
            form_.exprBuf.fill(0);
            form_.exprError.clear();
        }
    }
}

}  // namespace GUI
