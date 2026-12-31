#include "Frontend/GUI/Debugger/LogicAnalyzerWindow.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/Style/Style.h"

namespace GUI {

namespace {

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
    std::array<char, 32> buf{};
    return std::string(FormatFrequencyHz(hz, buf));
}

BusDeviceRanges QueryBusDeviceRanges(const Hardware::Bus& bus) {
    BusDeviceRanges ranges;
    ForEachActiveBusDevice(bus.GetRegisteredDevices(), [&ranges](const Hardware::DeviceRegistration& reg) {
        const std::string_view name = reg.device->GetName();
        if (name == "VIA") {
            ranges.viaStart = reg.startAddress;
            ranges.viaEnd = reg.endAddress;
        } else if (name == "ACIA") {
            ranges.aciaStart = reg.startAddress;
            ranges.aciaEnd = reg.endAddress;
        }
    });
    return ranges;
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
    bool expandedOnly = false;
};

template <uint8_t Bit>
constexpr uint32_t GetPortABit(const Hardware::LogicSample& s) noexcept {
    return (static_cast<uint32_t>(s.portA) >> Bit) & 1U;
}

template <uint8_t Bit>
constexpr uint32_t GetPortBBit(const Hardware::LogicSample& s) noexcept {
    return (static_cast<uint32_t>(s.portB) >> Bit) & 1U;
}

inline constexpr std::array<ChannelDefinition, 35> kAllChannels = {{
    {"ADDR", ChannelFormat::Hex16, IM_COL32(56, 189, 248, 255), [](const auto& s) noexcept -> uint32_t { return s.address; }},
    {"DATA", ChannelFormat::Hex8, IM_COL32(251, 191, 36, 255), [](const auto& s) noexcept -> uint32_t { return s.data; }},
    {"R/W", ChannelFormat::DigitalBit, IM_COL32(52, 211, 153, 255), [](const auto& s) noexcept -> uint32_t { return s.rw; }},
    {"SYNC", ChannelFormat::DigitalBit, IM_COL32(96, 165, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.sync; }},
    {"RDY", ChannelFormat::DigitalBit, IM_COL32(74, 222, 128, 255), [](const auto& s) noexcept -> uint32_t { return s.rdy; }},
    {"IRQ", ChannelFormat::DigitalBit, IM_COL32(248, 113, 113, 255), [](const auto& s) noexcept -> uint32_t { return s.irq; }},
    {"NMI", ChannelFormat::DigitalBit, IM_COL32(251, 146, 60, 255), [](const auto& s) noexcept -> uint32_t { return s.nmi; }},
    {"PORT A", ChannelFormat::Hex8, IM_COL32(167, 139, 250, 255), [](const auto& s) noexcept -> uint32_t { return s.portA; }},
    {"PA0", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<0>, true},
    {"PA1", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<1>, true},
    {"PA2", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<2>, true},
    {"PA3", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<3>, true},
    {"PA4", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<4>, true},
    {"PA5", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<5>, true},
    {"PA6", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<6>, true},
    {"PA7", ChannelFormat::DigitalBit, IM_COL32(167, 139, 250, 220), &GetPortABit<7>, true},
    {"PORT B", ChannelFormat::Hex8, IM_COL32(192, 132, 252, 255), [](const auto& s) noexcept -> uint32_t { return s.portB; }},
    {"PB0", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<0>, true},
    {"PB1", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<1>, true},
    {"PB2", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<2>, true},
    {"PB3", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<3>, true},
    {"PB4", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<4>, true},
    {"PB5", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<5>, true},
    {"PB6", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<6>, true},
    {"PB7", ChannelFormat::DigitalBit, IM_COL32(192, 132, 252, 220), &GetPortBBit<7>, true},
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

void DrawWaveformRuler(ImDrawList* drawList,
                       float originX,
                       float rulerY,
                       float rulerHeight,
                       float canvasWidth,
                       float totalTracksHeight,
                       int numVisible,
                       float pixelsPerCycle) {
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
            const float tx = originX + static_cast<float>(i) * pixelsPerCycle;
            drawList->AddLine(ImVec2(tx, rulerY + rulerHeight - 7.0F),
                              ImVec2(tx, rulerY + rulerHeight),
                              IM_COL32(110, 125, 150, 255));
            drawList->AddLine(ImVec2(tx, rulerY + rulerHeight),
                              ImVec2(tx, rulerY + totalTracksHeight),
                              IM_COL32(255, 255, 255, 12));

            const std::string tickLbl = std::format("+{}", i);
            drawList->AddText(ImVec2(tx + 2.0F, rulerY + 3.0F), IM_COL32(140, 155, 180, 255), tickLbl.c_str());
        }
    }
}

void DrawDigitalBitTrack(ImDrawList* drawList,
                         const ChannelDefinition& ch,
                         std::span<const Hardware::LogicSample> visibleSamples,
                         float originX,
                         float currentY,
                         float trackHeight,
                         float canvasWidth,
                         float pixelsPerCycle) {
    const float yHigh = currentY + 3.0F;
    const float yLow = currentY + trackHeight - 4.0F;
    drawList->AddLine(ImVec2(originX, yLow), ImVec2(originX + canvasWidth, yLow),
                      IM_COL32(35, 42, 56, 120));

    const int numVisible = static_cast<int>(visibleSamples.size());
    const ImU32 fillCol = (ch.color & 0x00FFFFFFU) | 0x22000000U;
    int runStart = 0;
    uint32_t prevVal = 0;
    while (runStart < numVisible) {
        const uint32_t val = ch.getValue(visibleSamples[static_cast<size_t>(runStart)]) & 1U;
        int runEnd = runStart + 1;
        while (runEnd < numVisible &&
               (ch.getValue(visibleSamples[static_cast<size_t>(runEnd)]) & 1U) == val) {
            ++runEnd;
        }

        const float x1 = originX + static_cast<float>(runStart) * pixelsPerCycle;
        const float x2 = originX + static_cast<float>(runEnd) * pixelsPerCycle;
        const float y = (val != 0) ? yHigh : yLow;

        if (val != 0) {
            drawList->AddRectFilled(ImVec2(x1, yHigh), ImVec2(x2, yLow), fillCol);
        }
        drawList->AddLine(ImVec2(x1, y), ImVec2(x2, y), ch.color, 1.5F);

        if (runStart > 0 && prevVal != val) {
            const float prevY = (prevVal != 0) ? yHigh : yLow;
            drawList->AddLine(ImVec2(x1, prevY), ImVec2(x1, y), ch.color, 1.5F);
        }

        prevVal = val;
        runStart = runEnd;
    }
}

void DrawBusValueTrack(ImDrawList* drawList,
                       const ChannelDefinition& ch,
                       std::span<const Hardware::LogicSample> visibleSamples,
                       float originX,
                       float currentY,
                       float trackHeight,
                       float pixelsPerCycle) {
    const float yTop = currentY + 2.5F;
    const float yBot = currentY + trackHeight - 3.5F;
    const float yMid = (yTop + yBot) * 0.5F;
    const int numVisible = static_cast<int>(visibleSamples.size());
    const bool isHex16 = (ch.format == ChannelFormat::Hex16);
    const float minTextWidth = ImGui::CalcTextSize(isHex16 ? "$FFFF" : "$FF").x + 6.0F;

    int spanStart = 0;
    while (spanStart < numVisible) {
        const uint32_t spanVal = ch.getValue(visibleSamples[static_cast<size_t>(spanStart)]);
        int spanEnd = spanStart;
        while (spanEnd + 1 < numVisible &&
               ch.getValue(visibleSamples[static_cast<size_t>(spanEnd + 1)]) == spanVal) {
            spanEnd++;
        }

        const float x1 = originX + static_cast<float>(spanStart) * pixelsPerCycle;
        const float x2 = originX + static_cast<float>(spanEnd + 1) * pixelsPerCycle;
        const float indent = std::min(4.0F, (x2 - x1) * 0.35F);

        const std::array<ImVec2, 6> poly = {{
            ImVec2(x1, yMid),
            ImVec2(x1 + indent, yTop),
            ImVec2(x2 - indent, yTop),
            ImVec2(x2, yMid),
            ImVec2(x2 - indent, yBot),
            ImVec2(x1 + indent, yBot),
        }};

        drawList->AddConvexPolyFilled(poly.data(), static_cast<int>(poly.size()),
                                      (ch.color & 0x00FFFFFFU) | 0x24000000U);
        drawList->AddPolyline(poly.data(), static_cast<int>(poly.size()), ch.color, ImDrawFlags_Closed, 1.2F);

        if ((x2 - x1) >= minTextWidth) {
            std::array<char, 8> hexBuf{};
            const auto res = isHex16
                ? std::format_to_n(hexBuf.data(), hexBuf.size() - 1, "${:04X}", spanVal)
                : std::format_to_n(hexBuf.data(), hexBuf.size() - 1, "${:02X}", spanVal);
            hexBuf.at(std::min(static_cast<size_t>(res.size), hexBuf.size() - 1)) = '\0';
            const ImVec2 htSz = ImGui::CalcTextSize(hexBuf.data());
            const float textX = (x1 + x2 - htSz.x) * 0.5F;
            const float textY = (yTop + yBot - htSz.y) * 0.5F;
            drawList->AddText(ImVec2(textX, textY), IM_COL32(240, 245, 255, 255), hexBuf.data());
        }

        spanStart = spanEnd + 1;
    }
}

void DrawSampleTooltip(const Hardware::LogicSample& sHover, int cycleOffset) {
    if (!ImGui::BeginTooltip()) {
        return;
    }
    ImGui::TextColored(Theme::AccentPrimary,
                       "Cycle: #%llu (+%d in view)",
                       static_cast<unsigned long long>(sHover.cycle),
                       cycleOffset);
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

}  // namespace

void LogicAnalyzerPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    scrollOffset_ = 0;
    draggingCursor_ = DraggedCursor::None;
    hoveredCycleOffset_ = -1;
    lastWriteIdx_ = UINT64_MAX;
    lastCopied_ = 0;
    lastScrollOffset_ = -1;
    lastVisibleCycles_ = -1;
    sampleScratch_.clear();
}

std::span<const Hardware::LogicSample> LogicAnalyzerPanel::ComputeVisibleSamples(size_t copied) const noexcept {
    if (copied == 0) {
        return {};
    }
    const size_t activeScroll = (copied > static_cast<size_t>(scrollOffset_)) ? static_cast<size_t>(scrollOffset_) : 0;
    const size_t numVisible = std::min(static_cast<size_t>(visibleCycles_), copied - activeScroll);
    const size_t startIdx = copied - activeScroll - numVisible;
    return std::span<const Hardware::LogicSample>(sampleScratch_.data() + startIdx, numVisible);
}

void LogicAnalyzerPanel::DrawTopBar(DebuggerContext& ctx,
                                    Hardware::LogicAnalyzer& analyzer,
                                    std::span<const Hardware::LogicSample> visibleSamples) {
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 8.0F * ctx.uiScale,
                               ImGui::GetCursorPosY() + 6.0F * ctx.uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0F * ctx.uiScale, 5.0F * ctx.uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0F * ctx.uiScale, 6.0F * ctx.uiScale));

    const bool isFrozen = analyzer.IsFrozen();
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
        scrollOffset_ = 0;
        lastWriteIdx_ = UINT64_MAX;
        lastCopied_ = 0;
    }

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    static constexpr std::array<const char*, 3> viewModes = {"Waveforms", "IC Pinout", "Split View"};
    float maxViewW = 0.0F;
    for (const char* vm : viewModes) {
        maxViewW = std::max(maxViewW, ImGui::CalcTextSize(vm).x);
    }
    const float viewComboWidth = maxViewW + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0F + 14.0F;

    ImGui::TextUnformatted("View:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(viewComboWidth);
    int viewModeIdx = static_cast<int>(viewMode_);
    if (ImGui::Combo("##ViewMode", &viewModeIdx, viewModes.data(), static_cast<int>(viewModes.size()))) {
        viewMode_ = static_cast<AnalyzerViewMode>(viewModeIdx);
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("Zoom:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F * ctx.uiScale);
    ImGui::SliderInt("##Zoom", &visibleCycles_, 32, 1024, "%d cyc");

    const size_t count = analyzer.GetCount();
    if (count > static_cast<size_t>(visibleCycles_)) {
        ImGui::SameLine();
        const int maxOffset = static_cast<int>(count - static_cast<size_t>(visibleCycles_));
        ImGui::TextUnformatted("Scroll:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85.0F * ctx.uiScale);
        ImGui::SliderInt("##Scroll", &scrollOffset_, 0, maxOffset, "%d");
        if (scrollOffset_ > 0) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Live")) {
                scrollOffset_ = 0;
            }
        }
    } else {
        scrollOffset_ = 0;
    }

    ImGui::SameLine();
    ImGui::Checkbox("Bit-Level Ports", &showPortBits_);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.0F * ctx.uiScale);
    int targetIPS = ctx.backend->GetTargetIPS();
    if (targetIPS <= 0) {
        targetIPS = 1000000;
    }
    const double cycleSec = 1.0 / static_cast<double>(targetIPS);
    ImGui::TextDisabled("Clock: %.2f MHz (%s/cyc)", static_cast<double>(targetIPS) / 1e6, FormatTime(cycleSec).c_str());

    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    ImGui::Checkbox("Cursors", &enableCursors_);

    if (enableCursors_ && !visibleSamples.empty()) {
        ImGui::SameLine();
        const int numVis = static_cast<int>(visibleSamples.size());
        const int cA = std::clamp(cursorA_, 0, numVis - 1);
        const int cB = std::clamp(cursorB_, 0, numVis - 1);

        const auto& sA = visibleSamples[static_cast<size_t>(cA)];
        const auto& sB = visibleSamples[static_cast<size_t>(cB)];

        const int64_t deltaCyc = std::abs(static_cast<int64_t>(sB.cycle) - static_cast<int64_t>(sA.cycle));
        const double deltaSec = static_cast<double>(deltaCyc) * cycleSec;
        const double freq = deltaSec > 0.0 ? (1.0 / deltaSec) : 0.0;

        ImGui::TextColored(ImVec4(0.98F, 0.80F, 0.08F, 1.0F), "A:#%llu", static_cast<unsigned long long>(sA.cycle));
        ImGui::SameLine();
        ImGui::TextColored(Theme::AccentPrimary, "B:#%llu", static_cast<unsigned long long>(sB.cycle));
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

void LogicAnalyzerPanel::HandleWaveformHoverAndDrag(ImDrawList* drawList,
                                                    std::span<const Hardware::LogicSample> visibleSamples,
                                                    float originX,
                                                    float rulerY,
                                                    float bottomY,
                                                    float canvasWidth,
                                                    float pixelsPerCycle,
                                                    float uiScale) {
    const int numVisible = static_cast<int>(visibleSamples.size());
    const ImVec2 mousePos = ImGui::GetMousePos();
    const bool mouseInCanvas = (mousePos.x >= originX && mousePos.x <= originX + canvasWidth &&
                                mousePos.y >= rulerY && mousePos.y <= bottomY);

    if (mouseInCanvas) {
        const int hCycle = static_cast<int>((mousePos.x - originX) / pixelsPerCycle);
        hoveredCycleOffset_ = std::clamp(hCycle, 0, numVisible - 1);

        const float hoverX = originX + static_cast<float>(hoveredCycleOffset_) * pixelsPerCycle;
        drawList->AddLine(ImVec2(hoverX, rulerY), ImVec2(hoverX, bottomY),
                          IM_COL32(255, 255, 255, 75), 1.0F);
        DrawSampleTooltip(visibleSamples[static_cast<size_t>(hoveredCycleOffset_)], hoveredCycleOffset_);

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const float xA = originX + static_cast<float>(cursorA_) * pixelsPerCycle;
            const float xB = originX + static_cast<float>(cursorB_) * pixelsPerCycle;
            if (std::abs(mousePos.x - xA) <= 7.0F * uiScale) {
                draggingCursor_ = DraggedCursor::CursorA;
            } else if (std::abs(mousePos.x - xB) <= 7.0F * uiScale) {
                draggingCursor_ = DraggedCursor::CursorB;
            }
        }
    } else {
        hoveredCycleOffset_ = -1;
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        draggingCursor_ = DraggedCursor::None;
    } else if (draggingCursor_ != DraggedCursor::None) {
        const int draggedCyc = std::clamp(static_cast<int>((mousePos.x - originX) / pixelsPerCycle), 0, numVisible - 1);
        if (draggingCursor_ == DraggedCursor::CursorA) {
            cursorA_ = draggedCyc;
        } else {
            cursorB_ = draggedCyc;
        }
    }
}

void LogicAnalyzerPanel::DrawWaveformCursors(ImDrawList* drawList,
                                             int numVisible,
                                             float originX,
                                             float rulerY,
                                             float bottomY,
                                             float pixelsPerCycle,
                                             float uiScale) const {
    const int cA = std::clamp(cursorA_, 0, numVisible - 1);
    const int cB = std::clamp(cursorB_, 0, numVisible - 1);
    const float xA = originX + static_cast<float>(cA) * pixelsPerCycle + pixelsPerCycle * 0.5F;
    const float xB = originX + static_cast<float>(cB) * pixelsPerCycle + pixelsPerCycle * 0.5F;

    drawList->AddLine(ImVec2(xA, rulerY), ImVec2(xA, bottomY), IM_COL32(250, 204, 21, 230), 1.5F);
    const std::array<ImVec2, 3> triA = {{ImVec2(xA - 6.0F * uiScale, rulerY),
                                         ImVec2(xA + 6.0F * uiScale, rulerY),
                                         ImVec2(xA, rulerY + 8.0F * uiScale)}};
    drawList->AddTriangleFilled(triA[0], triA[1], triA[2], IM_COL32(250, 204, 21, 255));
    drawList->AddText(ImVec2(xA - 3.0F * uiScale, rulerY - 1.0F * uiScale), IM_COL32(10, 10, 10, 255), "A");

    drawList->AddLine(ImVec2(xB, rulerY), ImVec2(xB, bottomY), IM_COL32(56, 189, 248, 230), 1.5F);
    const std::array<ImVec2, 3> triB = {{ImVec2(xB - 6.0F * uiScale, rulerY),
                                         ImVec2(xB + 6.0F * uiScale, rulerY),
                                         ImVec2(xB, rulerY + 8.0F * uiScale)}};
    drawList->AddTriangleFilled(triB[0], triB[1], triB[2], IM_COL32(56, 189, 248, 255));
    drawList->AddText(ImVec2(xB - 3.0F * uiScale, rulerY - 1.0F * uiScale), IM_COL32(10, 10, 10, 255), "B");
}

void LogicAnalyzerPanel::DrawWaveforms(std::span<const Hardware::LogicSample> visibleSamples, float uiScale) {
    if (visibleSamples.empty()) {
        ImGui::TextDisabled("No logic samples recorded. Start or step emulation to capture bus activity.");
        return;
    }

    const int numVisible = static_cast<int>(visibleSamples.size());
    float maxLabelW = 0.0F;
    size_t activeChannelCount = 0;
    for (const auto& ch : kAllChannels) {
        if (ch.expandedOnly && !showPortBits_) {
            continue;
        }
        maxLabelW = std::max(maxLabelW, ImGui::CalcTextSize(ch.name).x);
        activeChannelCount++;
    }
    const float labelWidth = std::max(maxLabelW + 16.0F * uiScale, 110.0F * uiScale);
    const float rulerHeight = 22.0F * uiScale;
    const float trackHeight = 20.0F * uiScale;
    const float trackSpacing = 3.0F * uiScale;
    const float totalTracksHeight = rulerHeight + static_cast<float>(activeChannelCount) * (trackHeight + trackSpacing);

    ImGui::BeginChild("WaveformCanvasScroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 screenOrigin = ImGui::GetCursorScreenPos();
    const float totalAvailWidth = std::max(ImGui::GetContentRegionAvail().x, 400.0F * uiScale);
    const float canvasWidth = totalAvailWidth - labelWidth - 16.0F * uiScale;
    const float pixelsPerCycle = canvasWidth / static_cast<float>(numVisible);
    const float originX = screenOrigin.x + labelWidth;
    const float rulerY = screenOrigin.y;

    DrawWaveformRuler(drawList, originX, rulerY, rulerHeight, canvasWidth, totalTracksHeight, numVisible, pixelsPerCycle);

    float currentY = rulerY + rulerHeight + 2.0F;
    for (const auto& ch : kAllChannels) {
        if (ch.expandedOnly && !showPortBits_) {
            continue;
        }

        drawList->AddRectFilled(ImVec2(screenOrigin.x, currentY),
                                ImVec2(originX - 2.0F, currentY + trackHeight),
                                IM_COL32(24, 28, 38, 255), 2.0F);
        const ImVec2 tSz = ImGui::CalcTextSize(ch.name);
        drawList->AddText(ImVec2(screenOrigin.x + 4.0F, currentY + (trackHeight - tSz.y) * 0.5F),
                          IM_COL32(210, 218, 230, 255), ch.name);

        drawList->AddRectFilled(ImVec2(originX, currentY),
                                ImVec2(originX + canvasWidth, currentY + trackHeight),
                                IM_COL32(16, 20, 28, 140));

        if (ch.format == ChannelFormat::DigitalBit) {
            DrawDigitalBitTrack(drawList, ch, visibleSamples, originX, currentY, trackHeight, canvasWidth, pixelsPerCycle);
        } else {
            DrawBusValueTrack(drawList, ch, visibleSamples, originX, currentY, trackHeight, pixelsPerCycle);
        }

        currentY += trackHeight + trackSpacing;
    }

    HandleWaveformHoverAndDrag(drawList, visibleSamples, originX, rulerY, currentY, canvasWidth, pixelsPerCycle,
                               uiScale);
    if (enableCursors_) {
        DrawWaveformCursors(drawList, numVisible, originX, rulerY, currentY, pixelsPerCycle, uiScale);
    }

    ImGui::Dummy(ImVec2(totalAvailWidth, totalTracksHeight + 12.0F));
    ImGui::EndChild();
}

void LogicAnalyzerPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }
    auto& analyzer = ctx.backend->GetLogicAnalyzer();

    const uint64_t currentWriteIdx = analyzer.GetTotalSamples();
    if (currentWriteIdx != lastWriteIdx_ ||
        scrollOffset_ != lastScrollOffset_ ||
        visibleCycles_ != lastVisibleCycles_) {
        const size_t desiredSamples = std::min(
            Hardware::LogicAnalyzer::BUFFER_SIZE,
            static_cast<size_t>(scrollOffset_) + static_cast<size_t>(visibleCycles_));
        sampleScratch_.resize(desiredSamples);
        uint64_t writeIdx = 0;
        lastCopied_ = analyzer.CopyRecentSamples(sampleScratch_, writeIdx);
        lastWriteIdx_ = writeIdx;
        lastScrollOffset_ = scrollOffset_;
        lastVisibleCycles_ = visibleCycles_;
    }
    auto visibleSamples = ComputeVisibleSamples(lastCopied_);

    DrawTopBar(ctx, analyzer, visibleSamples);

    // Re-slice in case DrawTopBar adjusted scrollOffset_ or visibleCycles_.
    visibleSamples = ComputeVisibleSamples(lastCopied_);

    Hardware::LogicSample inspectSample{};
    if (!visibleSamples.empty()) {
        if (hoveredCycleOffset_ >= 0 && std::cmp_less(hoveredCycleOffset_, visibleSamples.size())) {
            inspectSample = visibleSamples[static_cast<size_t>(hoveredCycleOffset_)];
        } else {
            inspectSample = visibleSamples.back();
        }
    }

    const BusDeviceRanges busRanges = QueryBusDeviceRanges(ctx.backend->GetMem());
    const ImVec2 contentSize = ImGui::GetContentRegionAvail();

    if (viewMode_ == AnalyzerViewMode::Waveforms) {
        DrawWaveforms(visibleSamples, ctx.uiScale);
    } else if (viewMode_ == AnalyzerViewMode::ICPinout) {
        ImGui::BeginChild("PinoutOnlyScroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        pinoutViewer_.Draw(inspectSample, busRanges, contentSize.x, ctx.uiScale);
        ImGui::EndChild();
    } else {
        const float pinoutWidth = std::clamp(contentSize.x * 0.38F, 300.0F * ctx.uiScale, 400.0F * ctx.uiScale);
        ImGui::BeginChild("PinoutSplitPane", ImVec2(pinoutWidth, 0), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        pinoutViewer_.Draw(inspectSample, busRanges, pinoutWidth - 12.0F * ctx.uiScale, ctx.uiScale);
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::Separator();
        ImGui::SameLine();

        ImGui::BeginChild("WaveformSplitPane", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
        DrawWaveforms(visibleSamples, ctx.uiScale);
        ImGui::EndChild();
    }
}

}  // namespace GUI
