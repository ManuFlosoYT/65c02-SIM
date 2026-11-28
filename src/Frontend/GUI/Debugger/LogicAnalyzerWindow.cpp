#include "Frontend/GUI/Debugger/LogicAnalyzerWindow.h"
#include "Frontend/GUI/Debugger/ICPinoutViewer.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Core/LogicAnalyzer.h"

namespace GUI {

namespace {

struct LogicAnalyzerUIState {
    int viewMode = 2;
    int selectedChip = 0;
    int visibleCycles = 128;
    int scrollOffset = 0;
    bool showPortBits = false;
    bool enableCursors = false;
    int cursorA = 32;
    int cursorB = 96;
    int draggingCursor = 0;
    int hoveredCycleOffset = -1;
    std::vector<Hardware::LogicSample> sampleScratch;
};

static LogicAnalyzerUIState uiState;

std::string ToBinary8(uint8_t val) {
    std::string s(8, '0');
    for (int i = 0; i < 8; ++i) {
        if (((val >> (7 - i)) & 1) != 0) {
            s[static_cast<size_t>(i)] = '1';
        }
    }
    return s;
}

std::string FormatTime(double seconds) {
    if (seconds < 1e-6) {
        return std::format("{:.1f} ns", seconds * 1e9);
    }
    if (seconds < 1e-3) {
        return std::format("{:.2f} µs", seconds * 1e6);
    }
    if (seconds < 1.0) {
        return std::format("{:.3f} ms", seconds * 1e3);
    }
    return std::format("{:.3f} s", seconds);
}

std::string FormatFreq(double hz) {
    if (hz >= 1e6) {
        return std::format("{:.2f} MHz", hz / 1e6);
    }
    if (hz >= 1e3) {
        return std::format("{:.2f} kHz", hz / 1e3);
    }
    return std::format("{:.1f} Hz", hz);
}

void DrawTopBar(Control::AppState& state, Hardware::LogicAnalyzer& analyzer) {
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 8.0F, ImGui::GetCursorPosY() + 6.0F));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8, 5));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 6));

    bool isFrozen = analyzer.IsFrozen();
    if (isFrozen) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15F, 0.60F, 0.25F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20F, 0.75F, 0.32F, 1.0F));
        if (ImGui::Button("Resume##Analyzer")) {
            analyzer.SetFrozen(false);
        }
        ImGui::PopStyleColor(2);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70F, 0.20F, 0.20F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85F, 0.25F, 0.25F, 1.0F));
        if (ImGui::Button("Freeze##Analyzer")) {
            analyzer.SetFrozen(true);
        }
        ImGui::PopStyleColor(2);
    }

    ImGui::SameLine();
    if (ImGui::Button("Clear##Analyzer")) {
        analyzer.Clear();
        uiState.scrollOffset = 0;
    }

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    const char* viewModes[] = {"Waveforms", "IC Pinout", "Split View"};
    float maxViewW = 0.0F;
    for (const char* vm : viewModes) {
        maxViewW = std::max(maxViewW, ImGui::CalcTextSize(vm).x);
    }
    float viewComboWidth = maxViewW + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0F + 14.0F;

    ImGui::TextUnformatted("View:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(viewComboWidth);
    ImGui::Combo("##ViewMode", &uiState.viewMode, viewModes, IM_ARRAYSIZE(viewModes));

    ImGui::SameLine();
    ImGui::TextUnformatted("Zoom:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F * state.render.uiScale);
    ImGui::SliderInt("##Zoom", &uiState.visibleCycles, 32, 1024, "%d cyc");

    size_t count = analyzer.GetCount();
    if (count > static_cast<size_t>(uiState.visibleCycles)) {
        ImGui::SameLine();
        int maxOffset = static_cast<int>(count - static_cast<size_t>(uiState.visibleCycles));
        ImGui::TextUnformatted("Scroll:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85.0F * state.render.uiScale);
        ImGui::SliderInt("##Scroll", &uiState.scrollOffset, 0, maxOffset, "%d");
        if (uiState.scrollOffset > 0) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Live")) {
                uiState.scrollOffset = 0;
            }
        }
    } else {
        uiState.scrollOffset = 0;
    }

    ImGui::SameLine();
    ImGui::Checkbox("Bit-Level Ports", &uiState.showPortBits);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.0F);
    int targetIPS = state.backend->GetTargetIPS();
    if (targetIPS <= 0) {
        targetIPS = 1000000;
    }
    double cycleSec = 1.0 / static_cast<double>(targetIPS);
    ImGui::TextDisabled("Clock: %.2f MHz (%s/cyc)", static_cast<double>(targetIPS) / 1e6, FormatTime(cycleSec).c_str());

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::Checkbox("Cursors", &uiState.enableCursors);

    if (uiState.enableCursors && count > 0) {
        ImGui::SameLine();
        int numVis = std::min(uiState.visibleCycles, static_cast<int>(count));
        int cA = std::clamp(uiState.cursorA, 0, numVis - 1);
        int cB = std::clamp(uiState.cursorB, 0, numVis - 1);

        size_t revA = static_cast<size_t>(uiState.scrollOffset + (numVis - 1 - cA));
        size_t revB = static_cast<size_t>(uiState.scrollOffset + (numVis - 1 - cB));
        auto sA = analyzer.GetSample(revA);
        auto sB = analyzer.GetSample(revB);

        int64_t deltaCyc = std::abs(static_cast<int64_t>(sB.cycle) - static_cast<int64_t>(sA.cycle));
        double deltaSec = static_cast<double>(deltaCyc) * cycleSec;
        double freq = deltaSec > 0.0 ? (1.0 / deltaSec) : 0.0;

        ImGui::TextColored(ImVec4(0.98F, 0.80F, 0.08F, 1.0F), "A:#%llu", static_cast<unsigned long long>(sA.cycle));
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.22F, 0.74F, 0.97F, 1.0F), "B:#%llu", static_cast<unsigned long long>(sB.cycle));
        ImGui::SameLine();
        ImGui::Text("Δ: %lld cyc (%s, %s)",
                    static_cast<long long>(deltaCyc),
                    FormatTime(deltaSec).c_str(),
                    FormatFreq(freq).c_str());
    }

    ImGui::PopStyleVar(2);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
}

enum class ChannelFormat {
    DigitalBit,
    Hex8,
    Hex16
};

struct ChannelDefinition {
    const char* name;
    ChannelFormat format;
    ImU32 color;
    uint32_t (*getValue)(const Hardware::LogicSample&) noexcept;
};

template <uint8_t Bit>
constexpr uint32_t GetPortABit(const Hardware::LogicSample& s) noexcept {
    return (static_cast<uint32_t>(s.portA) >> Bit) & 1U;
}

template <uint8_t Bit>
constexpr uint32_t GetPortBBit(const Hardware::LogicSample& s) noexcept {
    return (static_cast<uint32_t>(s.portB) >> Bit) & 1U;
}

inline constexpr std::array<ChannelDefinition, 19> kCompactChannels = {{
    {"ADDR", ChannelFormat::Hex16, IM_COL32(56, 189, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.address; }},
    {"DATA", ChannelFormat::Hex8, IM_COL32(251, 191, 36, 255), [](const auto& s) noexcept -> uint32_t { return s.data; }},
    {"R/W", ChannelFormat::DigitalBit, IM_COL32(52, 211, 153, 255), [](const auto& s) noexcept -> uint32_t { return s.rw; }},
    {"SYNC", ChannelFormat::DigitalBit, IM_COL32(96, 165, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.sync; }},
    {"RDY", ChannelFormat::DigitalBit, IM_COL32(74, 222, 128, 255), [](const auto& s) noexcept -> uint32_t { return s.rdy; }},
    {"IRQ", ChannelFormat::DigitalBit, IM_COL32(248, 113, 113, 255), [](const auto& s) noexcept -> uint32_t { return s.irq; }},
    {"NMI", ChannelFormat::DigitalBit, IM_COL32(251, 146, 60, 255), [](const auto& s) noexcept -> uint32_t { return s.nmi; }},
    {"PORT A", ChannelFormat::Hex8, IM_COL32(167, 139, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.portA; }},
    {"PORT B", ChannelFormat::Hex8, IM_COL32(192, 132, 252, 255), [](const auto& s) noexcept -> uint32_t { return s.portB; }},
    {"CA1", ChannelFormat::DigitalBit, IM_COL32(45, 212, 191, 255), [](const auto& s) noexcept -> uint32_t { return s.ca1; }},
    {"CA2", ChannelFormat::DigitalBit, IM_COL32(45, 212, 191, 255), [](const auto& s) noexcept -> uint32_t { return s.ca2; }},
    {"CB1", ChannelFormat::DigitalBit, IM_COL32(129, 140, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.cb1; }},
    {"CB2", ChannelFormat::DigitalBit, IM_COL32(129, 140, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.cb2; }},
    {"SPI CS", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiCs; }},
    {"SPI SCK", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiClk; }},
    {"SPI MOSI", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiMosi; }},
    {"SPI MISO", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiMiso; }},
    {"UART TX", ChannelFormat::DigitalBit, IM_COL32(250, 204, 21, 255), [](const auto& s) noexcept -> uint32_t { return s.uartTx; }},
    {"UART RX", ChannelFormat::DigitalBit, IM_COL32(250, 204, 21, 255), [](const auto& s) noexcept -> uint32_t { return s.uartRx; }},
}};

inline constexpr std::array<ChannelDefinition, 35> kExpandedChannels = {{
    {"ADDR", ChannelFormat::Hex16, IM_COL32(56, 189, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.address; }},
    {"DATA", ChannelFormat::Hex8, IM_COL32(251, 191, 36, 255), [](const auto& s) noexcept -> uint32_t { return s.data; }},
    {"R/W", ChannelFormat::DigitalBit, IM_COL32(52, 211, 153, 255), [](const auto& s) noexcept -> uint32_t { return s.rw; }},
    {"SYNC", ChannelFormat::DigitalBit, IM_COL32(96, 165, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.sync; }},
    {"RDY", ChannelFormat::DigitalBit, IM_COL32(74, 222, 128, 255), [](const auto& s) noexcept -> uint32_t { return s.rdy; }},
    {"IRQ", ChannelFormat::DigitalBit, IM_COL32(248, 113, 113, 255), [](const auto& s) noexcept -> uint32_t { return s.irq; }},
    {"NMI", ChannelFormat::DigitalBit, IM_COL32(251, 146, 60, 255), [](const auto& s) noexcept -> uint32_t { return s.nmi; }},
    {"PORT A", ChannelFormat::Hex8, IM_COL32(167, 139, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.portA; }},
    {"PA0", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<0>},
    {"PA1", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<1>},
    {"PA2", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<2>},
    {"PA3", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<3>},
    {"PA4", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<4>},
    {"PA5", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<5>},
    {"PA6", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<6>},
    {"PA7", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<7>},
    {"PORT B", ChannelFormat::Hex8, IM_COL32(192, 132, 252, 255), [](const auto& s) noexcept -> uint32_t { return s.portB; }},
    {"PB0", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<0>},
    {"PB1", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<1>},
    {"PB2", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<2>},
    {"PB3", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<3>},
    {"PB4", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<4>},
    {"PB5", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<5>},
    {"PB6", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<6>},
    {"PB7", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<7>},
    {"CA1", ChannelFormat::DigitalBit, IM_COL32(45, 212, 191, 255), [](const auto& s) noexcept -> uint32_t { return s.ca1; }},
    {"CA2", ChannelFormat::DigitalBit, IM_COL32(45, 212, 191, 255), [](const auto& s) noexcept -> uint32_t { return s.ca2; }},
    {"CB1", ChannelFormat::DigitalBit, IM_COL32(129, 140, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.cb1; }},
    {"CB2", ChannelFormat::DigitalBit, IM_COL32(129, 140, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.cb2; }},
    {"SPI CS", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiCs; }},
    {"SPI SCK", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiClk; }},
    {"SPI MOSI", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiMosi; }},
    {"SPI MISO", ChannelFormat::DigitalBit, IM_COL32(232, 121, 249, 255), [](const auto& s) noexcept -> uint32_t { return s.spiMiso; }},
    {"UART TX", ChannelFormat::DigitalBit, IM_COL32(250, 204, 21, 255), [](const auto& s) noexcept -> uint32_t { return s.uartTx; }},
    {"UART RX", ChannelFormat::DigitalBit, IM_COL32(250, 204, 21, 255), [](const auto& s) noexcept -> uint32_t { return s.uartRx; }},
}};

void DrawWaveforms(Hardware::LogicAnalyzer& analyzer, float availWidth, float availHeight) {
    const size_t desiredSamples = std::min(
        Hardware::LogicAnalyzer::BUFFER_SIZE,
        static_cast<size_t>(uiState.scrollOffset) + static_cast<size_t>(uiState.visibleCycles));
    uiState.sampleScratch.resize(desiredSamples);
    uint64_t writeIdx = 0;
    const size_t copied = analyzer.CopyRecentSamples(uiState.sampleScratch, writeIdx);
    if (copied == 0) {
        ImGui::TextDisabled("No logic samples recorded. Start or step emulation to capture bus activity.");
        return;
    }

    ImGui::Checkbox("Expand VIA Port Bits", &uiState.showPortBits);

    const std::span<const ChannelDefinition> channels =
        uiState.showPortBits ? std::span<const ChannelDefinition>(kExpandedChannels)
                             : std::span<const ChannelDefinition>(kCompactChannels);

    const size_t activeScroll =
        (copied > static_cast<size_t>(uiState.scrollOffset)) ? static_cast<size_t>(uiState.scrollOffset) : 0;
    const int numVisible = static_cast<int>(std::min(static_cast<size_t>(uiState.visibleCycles), copied - activeScroll));
    const size_t startIdx = copied - activeScroll - static_cast<size_t>(numVisible);
    const std::span<const Hardware::LogicSample> visibleSamples(uiState.sampleScratch.data() + startIdx,
                                                                static_cast<size_t>(numVisible));

    float maxLabelW = 0.0F;
    for (const auto& ch : channels) {
        maxLabelW = std::max(maxLabelW, ImGui::CalcTextSize(ch.name).x);
    }
    const float labelWidth = std::max(maxLabelW + 16.0F, 110.0F);
    constexpr float rulerHeight = 22.0F;
    constexpr float trackHeight = 20.0F;
    constexpr float trackSpacing = 3.0F;

    float totalTracksHeight = rulerHeight + static_cast<float>(channels.size()) * (trackHeight + trackSpacing);

    ImGui::BeginChild("WaveformCanvasScroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 screenOrigin = ImGui::GetCursorScreenPos();
    float totalAvailWidth = std::max(ImGui::GetContentRegionAvail().x, 400.0F);
    float canvasWidth = totalAvailWidth - labelWidth - 16.0F;
    float pixelsPerCycle = canvasWidth / static_cast<float>(numVisible);
    float originX = screenOrigin.x + labelWidth;

    float rulerY = screenOrigin.y;
    drawList->AddRectFilled(ImVec2(originX, rulerY),
                            ImVec2(originX + canvasWidth, rulerY + rulerHeight),
                            IM_COL32(22, 26, 35, 255));
    drawList->AddLine(ImVec2(originX, rulerY + rulerHeight),
                      ImVec2(originX + canvasWidth, rulerY + rulerHeight),
                      IM_COL32(50, 58, 75, 255));

    int cycleStep = 1;
    constexpr std::array<int, 11> niceSteps = {1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500};
    for (int s : niceSteps) {
        if (static_cast<float>(s) * pixelsPerCycle >= 54.0F) {
            cycleStep = s;
            break;
        }
    }

    for (int i = 0; i < numVisible; ++i) {
        if (i % cycleStep == 0) {
            float tx = originX + static_cast<float>(i) * pixelsPerCycle;
            drawList->AddLine(ImVec2(tx, rulerY + rulerHeight - 7.0F),
                              ImVec2(tx, rulerY + rulerHeight),
                              IM_COL32(110, 125, 150, 255));
            drawList->AddLine(ImVec2(tx, rulerY + rulerHeight),
                              ImVec2(tx, rulerY + totalTracksHeight),
                              IM_COL32(255, 255, 255, 12));

            std::string tickLbl = std::format("+{}", i);
            drawList->AddText(ImVec2(tx + 2.0F, rulerY + 3.0F), IM_COL32(140, 155, 180, 255), tickLbl.c_str());
        }
    }

    float currentY = rulerY + rulerHeight + 2.0F;
    for (const auto& ch : channels) {
        drawList->AddRectFilled(ImVec2(screenOrigin.x, currentY),
                                ImVec2(originX - 2.0F, currentY + trackHeight),
                                IM_COL32(24, 28, 38, 255), 2.0F);
        ImVec2 tSz = ImGui::CalcTextSize(ch.name);
        drawList->AddText(ImVec2(screenOrigin.x + 4.0F, currentY + (trackHeight - tSz.y) * 0.5F),
                          IM_COL32(210, 218, 230, 255), ch.name);

        drawList->AddRectFilled(ImVec2(originX, currentY),
                                ImVec2(originX + canvasWidth, currentY + trackHeight),
                                IM_COL32(16, 20, 28, 140));

        if (ch.format == ChannelFormat::DigitalBit) {
            float yHigh = currentY + 3.0F;
            float yLow = currentY + trackHeight - 4.0F;
            drawList->AddLine(ImVec2(originX, yLow), ImVec2(originX + canvasWidth, yLow),
                              IM_COL32(35, 42, 56, 120));

            for (int i = 0; i < numVisible; ++i) {
                uint32_t val = ch.getValue(visibleSamples[static_cast<size_t>(i)]) & 1;
                float x1 = originX + static_cast<float>(i) * pixelsPerCycle;
                float x2 = originX + static_cast<float>(i + 1) * pixelsPerCycle;
                float y = (val != 0) ? yHigh : yLow;

                if (val != 0) {
                    drawList->AddRectFilled(ImVec2(x1, yHigh), ImVec2(x2, yLow),
                                            (ch.color & 0x00FFFFFF) | 0x22000000);
                }
                drawList->AddLine(ImVec2(x1, y), ImVec2(x2, y), ch.color, 1.5F);

                if (i > 0) {
                    uint32_t prevVal = ch.getValue(visibleSamples[static_cast<size_t>(i - 1)]) & 1;
                    if (prevVal != val) {
                        float prevY = (prevVal != 0) ? yHigh : yLow;
                        drawList->AddLine(ImVec2(x1, prevY), ImVec2(x1, y), ch.color, 1.5F);
                    }
                }
            }
        } else {
            float yTop = currentY + 2.5F;
            float yBot = currentY + trackHeight - 3.5F;
            float yMid = (yTop + yBot) * 0.5F;

            int spanStart = 0;
            while (spanStart < numVisible) {
                uint32_t spanVal = ch.getValue(visibleSamples[static_cast<size_t>(spanStart)]);
                int spanEnd = spanStart;
                while (spanEnd + 1 < numVisible &&
                       ch.getValue(visibleSamples[static_cast<size_t>(spanEnd + 1)]) == spanVal) {
                    spanEnd++;
                }

                float x1 = originX + static_cast<float>(spanStart) * pixelsPerCycle;
                float x2 = originX + static_cast<float>(spanEnd + 1) * pixelsPerCycle;
                float indent = std::min(4.0F, (x2 - x1) * 0.35F);

                ImVec2 poly[6] = {
                    ImVec2(x1, yMid),
                    ImVec2(x1 + indent, yTop),
                    ImVec2(x2 - indent, yTop),
                    ImVec2(x2, yMid),
                    ImVec2(x2 - indent, yBot),
                    ImVec2(x1 + indent, yBot)
                };

                drawList->AddConvexPolyFilled(poly, 6, (ch.color & 0x00FFFFFF) | 0x24000000);
                drawList->AddPolyline(poly, 6, ch.color, ImDrawFlags_Closed, 1.2F);

                std::string hexText = (ch.format == ChannelFormat::Hex16)
                                          ? std::format("${:04X}", spanVal)
                                          : std::format("${:02X}", spanVal);
                ImVec2 htSz = ImGui::CalcTextSize(hexText.c_str());
                if ((x2 - x1) >= htSz.x + 6.0F) {
                    float textX = (x1 + x2 - htSz.x) * 0.5F;
                    float textY = (yTop + yBot - htSz.y) * 0.5F;
                    drawList->AddText(ImVec2(textX, textY), IM_COL32(240, 245, 255, 255), hexText.c_str());
                }

                spanStart = spanEnd + 1;
            }
        }

        currentY += trackHeight + trackSpacing;
    }

    ImVec2 mousePos = ImGui::GetMousePos();
    bool mouseInCanvas = (mousePos.x >= originX && mousePos.x <= originX + canvasWidth &&
                          mousePos.y >= rulerY && mousePos.y <= currentY);

    if (mouseInCanvas) {
        int hCycle = static_cast<int>((mousePos.x - originX) / pixelsPerCycle);
        uiState.hoveredCycleOffset = std::clamp(hCycle, 0, numVisible - 1);

        float hoverX = originX + static_cast<float>(uiState.hoveredCycleOffset) * pixelsPerCycle;
        drawList->AddLine(ImVec2(hoverX, rulerY), ImVec2(hoverX, currentY),
                          IM_COL32(255, 255, 255, 75), 1.0F);

        const auto& sHover = visibleSamples[static_cast<size_t>(uiState.hoveredCycleOffset)];
        if (ImGui::BeginTooltip()) {
            ImGui::TextColored(ImVec4(0.22F, 0.74F, 0.97F, 1.0F),
                               "Cycle: #%llu (+%d in view)",
                               static_cast<unsigned long long>(sHover.cycle),
                               uiState.hoveredCycleOffset);
            ImGui::Separator();
            ImGui::Text("Address: $%04X", sHover.address);
            ImGui::Text("Data:    $%02X", sHover.data);
            ImGui::Text("R/W:     %s", sHover.rw ? "READ (1)" : "WRITE (0)");
            ImGui::Text("SYNC:    %d (%s)", sHover.sync, sHover.sync ? "Opcode Fetch" : "Operand");
            ImGui::Text("RDY:     %d", sHover.rdy);
            ImGui::Separator();
            ImGui::Text("IRQ: %d  |  NMI: %d", sHover.irq, sHover.nmi);
            ImGui::Text("VIA PA:  $%02X (0b%s)", sHover.portA, ToBinary8(sHover.portA).c_str());
            ImGui::Text("VIA PB:  $%02X (0b%s)", sHover.portB, ToBinary8(sHover.portB).c_str());
            ImGui::Text("CA1: %d  CA2: %d  CB1: %d  CB2: %d", sHover.ca1, sHover.ca2, sHover.cb1, sHover.cb2);
            ImGui::Separator();
            ImGui::Text("SPI:  CS:%d  CLK:%d  MOSI:%d  MISO:%d", sHover.spiCs, sHover.spiClk, sHover.spiMosi, sHover.spiMiso);
            ImGui::Text("UART: TX:%d  RX:%d", sHover.uartTx, sHover.uartRx);
            ImGui::EndTooltip();
        }

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            float xA = originX + static_cast<float>(uiState.cursorA) * pixelsPerCycle;
            float xB = originX + static_cast<float>(uiState.cursorB) * pixelsPerCycle;
            if (std::abs(mousePos.x - xA) <= 7.0F) {
                uiState.draggingCursor = 1;
            } else if (std::abs(mousePos.x - xB) <= 7.0F) {
                uiState.draggingCursor = 2;
            }
        }
    } else {
        uiState.hoveredCycleOffset = -1;
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        uiState.draggingCursor = 0;
    } else if (uiState.draggingCursor != 0) {
        int draggedCyc = std::clamp(static_cast<int>((mousePos.x - originX) / pixelsPerCycle), 0, numVisible - 1);
        if (uiState.draggingCursor == 1) {
            uiState.cursorA = draggedCyc;
        } else if (uiState.draggingCursor == 2) {
            uiState.cursorB = draggedCyc;
        }
    }

    if (uiState.enableCursors) {
        int cA = std::clamp(uiState.cursorA, 0, numVisible - 1);
        int cB = std::clamp(uiState.cursorB, 0, numVisible - 1);
        float xA = originX + static_cast<float>(cA) * pixelsPerCycle + pixelsPerCycle * 0.5F;
        float xB = originX + static_cast<float>(cB) * pixelsPerCycle + pixelsPerCycle * 0.5F;

        drawList->AddLine(ImVec2(xA, rulerY), ImVec2(xA, currentY), IM_COL32(250, 204, 21, 230), 1.5F);
        ImVec2 triA[3] = {ImVec2(xA - 6.0F, rulerY), ImVec2(xA + 6.0F, rulerY), ImVec2(xA, rulerY + 8.0F)};
        drawList->AddTriangleFilled(triA[0], triA[1], triA[2], IM_COL32(250, 204, 21, 255));
        drawList->AddText(ImVec2(xA - 3.0F, rulerY - 1.0F), IM_COL32(10, 10, 10, 255), "A");

        drawList->AddLine(ImVec2(xB, rulerY), ImVec2(xB, currentY), IM_COL32(56, 189, 248, 230), 1.5F);
        ImVec2 triB[3] = {ImVec2(xB - 6.0F, rulerY), ImVec2(xB + 6.0F, rulerY), ImVec2(xB, rulerY + 8.0F)};
        drawList->AddTriangleFilled(triB[0], triB[1], triB[2], IM_COL32(56, 189, 248, 255));
        drawList->AddText(ImVec2(xB - 3.0F, rulerY - 1.0F), IM_COL32(10, 10, 10, 255), "B");
    }

    ImGui::Dummy(ImVec2(totalAvailWidth, totalTracksHeight + 12.0F));
    ImGui::EndChild();
}

}  // namespace

void DrawLogicAnalyzerWindow(Control::AppState& state) {
    if (!state.backend) {
        return;
    }
    auto& analyzer = state.backend->GetLogicAnalyzer();

    DrawTopBar(state, analyzer);

    ImVec2 contentSize = ImGui::GetContentRegionAvail();
    size_t count = analyzer.GetCount();

    Hardware::LogicSample inspectSample{};
    if (count > 0) {
        int numVis = std::min(uiState.visibleCycles, static_cast<int>(count));
        if (uiState.hoveredCycleOffset >= 0 && uiState.hoveredCycleOffset < numVis) {
            size_t revOff = static_cast<size_t>(uiState.scrollOffset + (numVis - 1 - uiState.hoveredCycleOffset));
            inspectSample = analyzer.GetSample(revOff);
        } else {
            size_t revOff = static_cast<size_t>(uiState.scrollOffset);
            inspectSample = analyzer.GetSample(revOff);
        }
    }

    if (uiState.viewMode == 0) {
        DrawWaveforms(analyzer, contentSize.x, contentSize.y);
    } else if (uiState.viewMode == 1) {
        ImGui::BeginChild("PinoutOnlyScroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        ICPinoutViewer::Draw(uiState.selectedChip, inspectSample, contentSize.x, contentSize.y);
        ImGui::EndChild();
    } else {
        float pinoutWidth = std::clamp(contentSize.x * 0.38F, 300.0F, 400.0F);
        ImGui::BeginChild("PinoutSplitPane", ImVec2(pinoutWidth, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        ICPinoutViewer::Draw(uiState.selectedChip, inspectSample, pinoutWidth - 12.0F, contentSize.y);
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
        ImGui::SameLine();

        ImGui::BeginChild("WaveformSplitPane", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        DrawWaveforms(analyzer, contentSize.x - pinoutWidth - 24.0F, contentSize.y);
        ImGui::EndChild();
    }
}

}  // namespace GUI
