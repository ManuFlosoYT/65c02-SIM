#include "Frontend/GUI/Debugger/ICPinoutViewer.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>

#include "Frontend/GUI/Style/Style.h"

namespace GUI {

namespace {

void AddTextRotated(ImDrawList* drawList, ImVec2 center, float angle, ImU32 col, const char* text) {
    const int vtxIdx1 = drawList->VtxBuffer.Size;
    const ImVec2 textSize = ImGui::CalcTextSize(text);
    drawList->AddText(ImVec2(center.x - textSize.x * 0.5F, center.y - textSize.y * 0.5F), col, text);
    const int vtxIdx2 = drawList->VtxBuffer.Size;

    const float cosA = std::cos(angle);
    const float sinA = std::sin(angle);

    for (int i = vtxIdx1; i < vtxIdx2; i++) {
        ImDrawVert& v = drawList->VtxBuffer[i];
        const float rx = v.pos.x - center.x;
        const float ry = v.pos.y - center.y;
        v.pos.x = center.x + (rx * cosA - ry * sinA);
        v.pos.y = center.y + (rx * sinA + ry * cosA);
    }
}

using PinEvalFn = PinLogicState (*)(const Hardware::LogicSample&, const BusDeviceRanges&) noexcept;

struct PinDescriptor {
    int number = 0;
    const char* label = "";
    const char* desc = "";
    PinEvalFn evalState = nullptr;
};

struct ICDescriptor {
    const char* comboLabel = "";
    const char* chipTitle = "";
    std::span<const PinDescriptor> leftPins;
    std::span<const PinDescriptor> rightPins;
};

constexpr PinLogicState BoolPin(bool high) noexcept {
    return high ? PinLogicState::High : PinLogicState::Low;
}

template <PinLogicState State>
constexpr PinLogicState PinFixed(const Hardware::LogicSample& /*s*/, const BusDeviceRanges& /*r*/) noexcept {
    return State;
}

template <int Bit>
constexpr PinLogicState PinAddrBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return BoolPin(((s.address >> Bit) & 1) != 0);
}

template <int Bit>
constexpr PinLogicState PinDataBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return BoolPin(((s.data >> Bit) & 1) != 0);
}

template <int Bit>
constexpr PinLogicState PinPortABit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return BoolPin(((s.portA >> Bit) & 1) != 0);
}

template <int Bit>
constexpr PinLogicState PinPortBBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return BoolPin(((s.portB >> Bit) & 1) != 0);
}

constexpr PinLogicState PinRdy(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.rdy != 0); }
constexpr PinLogicState PinIrqB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.irq == 0); }
constexpr PinLogicState PinNmiB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.nmi == 0); }
constexpr PinLogicState PinSync(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.sync != 0); }
constexpr PinLogicState PinRwB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.rw != 0); }
constexpr PinLogicState PinCa1(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.ca1 != 0); }
constexpr PinLogicState PinCa2(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.ca2 != 0); }
constexpr PinLogicState PinCb1(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.cb1 != 0); }
constexpr PinLogicState PinCb2(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.cb2 != 0); }
constexpr PinLogicState PinTxd(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.uartTx != 0); }
constexpr PinLogicState PinRxd(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return BoolPin(s.uartRx != 0); }

constexpr PinLogicState PinViaCS1(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return BoolPin(s.address >= r.viaStart && s.address <= r.viaEnd);
}
constexpr PinLogicState PinViaCS2B(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return BoolPin(!(s.address >= r.viaStart && s.address <= r.viaEnd));
}
constexpr PinLogicState PinAciaCS0(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return BoolPin(s.address >= r.aciaStart && s.address <= r.aciaEnd);
}
constexpr PinLogicState PinAciaCS1B(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return BoolPin(!(s.address >= r.aciaStart && s.address <= r.aciaEnd));
}

inline constexpr std::array<PinDescriptor, 20> kCpuLeftPins = {{
    {1, "/VPB", "Vector Pull (Active Low output during vector fetch)", &PinFixed<PinLogicState::High>},
    {2, "RDY", "Ready input (halts CPU for wait states when low)", &PinRdy},
    {3, "PHI1O", "Phase 1 Clock Output", &PinFixed<PinLogicState::Low>},
    {4, "/IRQB", "Interrupt Request (Active Low input)", &PinIrqB},
    {5, "/MLB", "Memory Lock (Active Low output during read-modify-write)", &PinFixed<PinLogicState::High>},
    {6, "/NMIB", "Non-Maskable Interrupt (Active Low input)", &PinNmiB},
    {7, "SYNC", "Opcode Fetch Synchronize (High during opcode fetch)", &PinSync},
    {8, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<PinLogicState::Inactive>},
    {9, "A0", "Address Bus Bit 0", &PinAddrBit<0>},
    {10, "A1", "Address Bus Bit 1", &PinAddrBit<1>},
    {11, "A2", "Address Bus Bit 2", &PinAddrBit<2>},
    {12, "A3", "Address Bus Bit 3", &PinAddrBit<3>},
    {13, "A4", "Address Bus Bit 4", &PinAddrBit<4>},
    {14, "A5", "Address Bus Bit 5", &PinAddrBit<5>},
    {15, "A6", "Address Bus Bit 6", &PinAddrBit<6>},
    {16, "A7", "Address Bus Bit 7", &PinAddrBit<7>},
    {17, "A8", "Address Bus Bit 8", &PinAddrBit<8>},
    {18, "A9", "Address Bus Bit 9", &PinAddrBit<9>},
    {19, "A10", "Address Bus Bit 10", &PinAddrBit<10>},
    {20, "A11", "Address Bus Bit 11", &PinAddrBit<11>},
}};

inline constexpr std::array<PinDescriptor, 20> kCpuRightPins = {{
    {40, "/RESB", "Reset Input (Active Low)", &PinFixed<PinLogicState::High>},
    {39, "PHI2O", "Phase 2 Clock Output", &PinFixed<PinLogicState::High>},
    {38, "/SOB", "Set Overflow Input (Active Low)", &PinFixed<PinLogicState::High>},
    {37, "PHI2", "Phase 2 Clock Input", &PinFixed<PinLogicState::High>},
    {36, "BE", "Bus Enable (High enables Address and Data buses)", &PinFixed<PinLogicState::High>},
    {35, "NC", "No Connection", &PinFixed<PinLogicState::Inactive>},
    {34, "/RWB", "Read / Write Output (High = Read, Low = Write)", &PinRwB},
    {33, "D0", "Data Bus Bit 0", &PinDataBit<0>},
    {32, "D1", "Data Bus Bit 1", &PinDataBit<1>},
    {31, "D2", "Data Bus Bit 2", &PinDataBit<2>},
    {30, "D3", "Data Bus Bit 3", &PinDataBit<3>},
    {29, "D4", "Data Bus Bit 4", &PinDataBit<4>},
    {28, "D5", "Data Bus Bit 5", &PinDataBit<5>},
    {27, "D6", "Data Bus Bit 6", &PinDataBit<6>},
    {26, "D7", "Data Bus Bit 7", &PinDataBit<7>},
    {25, "A15", "Address Bus Bit 15", &PinAddrBit<15>},
    {24, "A14", "Address Bus Bit 14", &PinAddrBit<14>},
    {23, "A13", "Address Bus Bit 13", &PinAddrBit<13>},
    {22, "A12", "Address Bus Bit 12", &PinAddrBit<12>},
    {21, "VSS", "Ground Reference (0V)", &PinFixed<PinLogicState::Inactive>},
}};

inline constexpr std::array<PinDescriptor, 20> kViaLeftPins = {{
    {1, "VSS", "Ground Reference (0V)", &PinFixed<PinLogicState::Inactive>},
    {2, "PA0", "Port A Bidirectional I/O Bit 0", &PinPortABit<0>},
    {3, "PA1", "Port A Bidirectional I/O Bit 1", &PinPortABit<1>},
    {4, "PA2", "Port A Bidirectional I/O Bit 2", &PinPortABit<2>},
    {5, "PA3", "Port A Bidirectional I/O Bit 3", &PinPortABit<3>},
    {6, "PA4", "Port A Bidirectional I/O Bit 4", &PinPortABit<4>},
    {7, "PA5", "Port A Bidirectional I/O Bit 5", &PinPortABit<5>},
    {8, "PA6", "Port A Bidirectional I/O Bit 6", &PinPortABit<6>},
    {9, "PA7", "Port A Bidirectional I/O Bit 7", &PinPortABit<7>},
    {10, "PB0", "Port B Bidirectional I/O Bit 0", &PinPortBBit<0>},
    {11, "PB1", "Port B Bidirectional I/O Bit 1", &PinPortBBit<1>},
    {12, "PB2", "Port B Bidirectional I/O Bit 2", &PinPortBBit<2>},
    {13, "PB3", "Port B Bidirectional I/O Bit 3", &PinPortBBit<3>},
    {14, "PB4", "Port B Bidirectional I/O Bit 4", &PinPortBBit<4>},
    {15, "PB5", "Port B Bidirectional I/O Bit 5", &PinPortBBit<5>},
    {16, "PB6", "Port B Bidirectional I/O Bit 6", &PinPortBBit<6>},
    {17, "PB7", "Port B Bidirectional I/O Bit 7", &PinPortBBit<7>},
    {18, "CB1", "Control Line B1 Input", &PinCb1},
    {19, "CB2", "Control Line B2 Input/Output", &PinCb2},
    {20, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<PinLogicState::Inactive>},
}};

inline constexpr std::array<PinDescriptor, 20> kViaRightPins = {{
    {40, "CA1", "Control Line A1 Input", &PinCa1},
    {39, "CA2", "Control Line A2 Input/Output", &PinCa2},
    {38, "RS0", "Register Select Bit 0", &PinAddrBit<0>},
    {37, "RS1", "Register Select Bit 1", &PinAddrBit<1>},
    {36, "RS2", "Register Select Bit 2", &PinAddrBit<2>},
    {35, "RS3", "Register Select Bit 3", &PinAddrBit<3>},
    {34, "/RESB", "Reset Input (Active Low)", &PinFixed<PinLogicState::High>},
    {33, "D0", "Data Bus Bit 0", &PinDataBit<0>},
    {32, "D1", "Data Bus Bit 1", &PinDataBit<1>},
    {31, "D2", "Data Bus Bit 2", &PinDataBit<2>},
    {30, "D3", "Data Bus Bit 3", &PinDataBit<3>},
    {29, "D4", "Data Bus Bit 4", &PinDataBit<4>},
    {28, "D5", "Data Bus Bit 5", &PinDataBit<5>},
    {27, "D6", "Data Bus Bit 6", &PinDataBit<6>},
    {26, "D7", "Data Bus Bit 7", &PinDataBit<7>},
    {25, "PHI2", "Phase 2 Clock Input", &PinFixed<PinLogicState::High>},
    {24, "CS1", "Chip Select 1 (Active High)", &PinViaCS1},
    {23, "/CS2B", "Chip Select 2 (Active Low)", &PinViaCS2B},
    {22, "/RWB", "Read / Write Input", &PinRwB},
    {21, "/IRQB", "Interrupt Request Output (Active Low)", &PinIrqB},
}};

inline constexpr std::array<PinDescriptor, 14> kAciaLeftPins = {{
    {1, "VSS", "Ground Reference (0V)", &PinFixed<PinLogicState::Inactive>},
    {2, "CS0", "Chip Select 0 (Active High)", &PinAciaCS0},
    {3, "/CS1B", "Chip Select 1 (Active Low)", &PinAciaCS1B},
    {4, "/RESB", "Reset Input (Active Low)", &PinFixed<PinLogicState::High>},
    {5, "RxC", "Receive Baud Clock Input/Output", &PinFixed<PinLogicState::Low>},
    {6, "XTLI", "Crystal Oscillator Input (1.8432 MHz)", &PinFixed<PinLogicState::Low>},
    {7, "XTLO", "Crystal Oscillator Output", &PinFixed<PinLogicState::Low>},
    {8, "/RTSB", "Request To Send Output (Active Low)", &PinFixed<PinLogicState::High>},
    {9, "/CTSB", "Clear To Send Input (Active Low)", &PinFixed<PinLogicState::High>},
    {10, "TxD", "Transmit Serial Data Output", &PinTxd},
    {11, "/DTRB", "Data Terminal Ready Output (Active Low)", &PinFixed<PinLogicState::High>},
    {12, "RxD", "Receive Serial Data Input", &PinRxd},
    {13, "RS0", "Register Select Bit 0", &PinAddrBit<0>},
    {14, "RS1", "Register Select Bit 1", &PinAddrBit<1>},
}};

inline constexpr std::array<PinDescriptor, 14> kAciaRightPins = {{
    {28, "/RWB", "Read / Write Input (High = Read, Low = Write)", &PinRwB},
    {27, "PHI2", "Phase 2 Clock Input", &PinFixed<PinLogicState::High>},
    {26, "/IRQB", "Interrupt Request Output (Active Low)", &PinIrqB},
    {25, "D7", "Data Bus Bit 7", &PinDataBit<7>},
    {24, "D6", "Data Bus Bit 6", &PinDataBit<6>},
    {23, "D5", "Data Bus Bit 5", &PinDataBit<5>},
    {22, "D4", "Data Bus Bit 4", &PinDataBit<4>},
    {21, "D3", "Data Bus Bit 3", &PinDataBit<3>},
    {20, "D2", "Data Bus Bit 2", &PinDataBit<2>},
    {19, "D1", "Data Bus Bit 1", &PinDataBit<1>},
    {18, "D0", "Data Bus Bit 0", &PinDataBit<0>},
    {17, "/DSRB", "Data Set Ready Input (Active Low)", &PinFixed<PinLogicState::High>},
    {16, "/DCDB", "Data Carrier Detect Input (Active Low)", &PinFixed<PinLogicState::High>},
    {15, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<PinLogicState::Inactive>},
}};

inline constexpr std::array<ICDescriptor, 3> kChips = {{
    {"W65C02S (CPU)", "W65C02S", kCpuLeftPins, kCpuRightPins},
    {"W65C22 (VIA)", "W65C22", kViaLeftPins, kViaRightPins},
    {"W65C51N (ACIA)", "W65C51N", kAciaLeftPins, kAciaRightPins},
}};

ImU32 ColorForPinState(PinLogicState state) noexcept {
    switch (state) {
        case PinLogicState::High:
            return IM_COL32(50, 220, 50, 255);
        case PinLogicState::Low:
            return IM_COL32(70, 70, 70, 255);
        case PinLogicState::Inactive:
            return IM_COL32(120, 120, 120, 255);
    }
    return IM_COL32(120, 120, 120, 255);
}

void DrawPinSide(ImDrawList* drawList,
                 std::span<const PinDescriptor> pins,
                 bool isRightSide,
                 const Hardware::LogicSample& sample,
                 const BusDeviceRanges& busRanges,
                 float chipX,
                 float chipY,
                 float chipWidth,
                 float pinPitch,
                 float stubLen,
                 float stubThick,
                 float ledRadius,
                 float uiScale,
                 ImVec2 mousePos) {
    for (size_t i = 0; i < pins.size(); ++i) {
        const auto& pin = pins[i];
        const PinLogicState state = pin.evalState(sample, busRanges);
        const float py = chipY + 22.0F * uiScale + static_cast<float>(i) * pinPitch;

        const float stubX0 = isRightSide ? (chipX + chipWidth) : (chipX - stubLen);
        const float stubX1 = isRightSide ? (chipX + chipWidth + stubLen) : chipX;
        drawList->AddRectFilled(ImVec2(stubX0, py - stubThick * 0.5F),
                                ImVec2(stubX1, py + stubThick * 0.5F),
                                IM_COL32(175, 182, 195, 255), 1.0F);

        const std::string numStr = std::to_string(pin.number);
        const ImVec2 numSz = ImGui::CalcTextSize(numStr.c_str());
        const float numX = isRightSide ? (chipX + chipWidth - numSz.x - 4.0F * uiScale) : (chipX + 4.0F * uiScale);
        drawList->AddText(ImVec2(numX, py - numSz.y * 0.5F), IM_COL32(130, 140, 160, 255), numStr.c_str());

        const ImVec2 lblSz = ImGui::CalcTextSize(pin.label);
        const float lblX = isRightSide ? (chipX + chipWidth + stubLen + 6.0F * uiScale)
                                       : (chipX - stubLen - 6.0F * uiScale - lblSz.x);
        drawList->AddText(ImVec2(lblX, py - lblSz.y * 0.5F), IM_COL32(230, 235, 245, 255), pin.label);

        const float ledX = isRightSide ? (lblX + lblSz.x + 8.0F * uiScale + ledRadius)
                                       : (lblX - 8.0F * uiScale - ledRadius);
        drawList->AddCircleFilled(ImVec2(ledX, py), ledRadius, ColorForPinState(state));
        drawList->AddCircle(ImVec2(ledX, py), ledRadius, IM_COL32(20, 20, 20, 255), 12, 1.0F);

        const ImVec2 hoverMin(isRightSide ? (chipX + chipWidth - 16.0F * uiScale) : (ledX - 5.0F * uiScale),
                              py - pinPitch * 0.5F);
        const ImVec2 hoverMax(isRightSide ? (ledX + 6.0F * uiScale) : (chipX + 16.0F * uiScale),
                              py + pinPitch * 0.5F);
        if (mousePos.x >= hoverMin.x && mousePos.x <= hoverMax.x &&
            mousePos.y >= hoverMin.y && mousePos.y <= hoverMax.y) {
            drawList->AddRectFilled(hoverMin, hoverMax, IM_COL32(255, 255, 255, 24), 3.0F);
            if (ImGui::BeginTooltip()) {
                ImGui::TextColored(Theme::AccentPrimary, "Pin %d: %s", pin.number, pin.label);
                ImGui::Separator();
                ImGui::TextUnformatted(pin.desc);
                switch (state) {
                    case PinLogicState::High:
                        ImGui::TextColored(ImVec4(0.20F, 0.86F, 0.20F, 1.0F), "Logic Level: HIGH (1)");
                        break;
                    case PinLogicState::Low:
                        ImGui::TextColored(ImVec4(0.85F, 0.30F, 0.30F, 1.0F), "Logic Level: LOW (0)");
                        break;
                    case PinLogicState::Inactive:
                        ImGui::TextColored(ImVec4(0.60F, 0.60F, 0.60F, 1.0F), "Logic Level: INACTIVE / POWER");
                        break;
                }
                ImGui::EndTooltip();
            }
        }
    }
}

}  // namespace

void ICPinoutViewer::Draw(const Hardware::LogicSample& sample,
                          const BusDeviceRanges& busRanges,
                          float availWidth,
                          float uiScale) {
    std::array<const char*, kChips.size()> chipLabels{};
    float maxChipW = 0.0F;
    for (size_t i = 0; i < kChips.size(); ++i) {
        chipLabels[i] = kChips[i].comboLabel;
        maxChipW = std::max(maxChipW, ImGui::CalcTextSize(chipLabels[i]).x);
    }
    const float chipComboWidth = maxChipW + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0F +
                                 16.0F * uiScale;

    selectedChip_ = std::clamp(selectedChip_, 0, static_cast<int>(kChips.size()) - 1);

    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 10.0F * uiScale,
                               ImGui::GetCursorPosY() + 4.0F * uiScale));
    ImGui::TextUnformatted("Chip:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(chipComboWidth);
    ImGui::Combo("##SelectIC", &selectedChip_, chipLabels.data(), static_cast<int>(chipLabels.size()));

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0F * uiScale);
    ImGui::TextDisabled("Cycle: #%llu", static_cast<unsigned long long>(sample.cycle));
    ImGui::Spacing();

    const ICDescriptor& chip = kChips[static_cast<size_t>(selectedChip_)];
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const float canvasWidth = std::max(availWidth, 260.0F * uiScale);

    const size_t pinCount = chip.leftPins.size();
    const float pinPitch = 21.0F * uiScale;
    const float stubLen = 14.0F * uiScale;
    const float stubThick = 6.0F * uiScale;
    const float ledRadius = 4.0F * uiScale;
    const float chipWidth = 100.0F * uiScale;
    const float chipHeight = static_cast<float>(pinCount) * pinPitch + 26.0F * uiScale;

    const float centerX = canvasPos.x + canvasWidth * 0.5F;
    const float chipX = centerX - chipWidth * 0.5F;

    const float remainingPaneHeight = ImGui::GetContentRegionAvail().y;
    float chipY = canvasPos.y + 6.0F * uiScale;
    if (remainingPaneHeight > chipHeight + 14.0F * uiScale) {
        chipY = canvasPos.y + (remainingPaneHeight - chipHeight) * 0.5F;
    }

    drawList->AddRectFilled(ImVec2(chipX, chipY),
                            ImVec2(chipX + chipWidth, chipY + chipHeight),
                            IM_COL32(26, 29, 36, 255), 6.0F);
    drawList->AddRect(ImVec2(chipX, chipY),
                      ImVec2(chipX + chipWidth, chipY + chipHeight),
                      IM_COL32(65, 72, 88, 255), 6.0F, 0, 1.5F);

    drawList->AddCircleFilled(ImVec2(centerX, chipY), 7.5F * uiScale, IM_COL32(18, 20, 25, 255));
    drawList->AddCircle(ImVec2(centerX, chipY), 7.5F * uiScale, IM_COL32(65, 72, 88, 255), 16, 1.2F);

    drawList->AddCircleFilled(ImVec2(chipX + 11.0F * uiScale, chipY + 14.0F * uiScale), 3.0F * uiScale,
                              IM_COL32(45, 50, 62, 255));

    const float textCenterY = chipY + chipHeight * 0.5F;
    AddTextRotated(drawList, ImVec2(centerX, textCenterY), 1.5707963F, IM_COL32(220, 225, 235, 255), chip.chipTitle);

    const ImVec2 mousePos = ImGui::GetMousePos();
    DrawPinSide(drawList, chip.leftPins, false, sample, busRanges, chipX, chipY, chipWidth, pinPitch, stubLen,
                stubThick, ledRadius, uiScale, mousePos);
    DrawPinSide(drawList, chip.rightPins, true, sample, busRanges, chipX, chipY, chipWidth, pinPitch, stubLen,
                stubThick, ledRadius, uiScale, mousePos);

    const float totalNeeded = (chipY + chipHeight + 14.0F * uiScale) - canvasPos.y;
    if (totalNeeded > remainingPaneHeight) {
        ImGui::Dummy(ImVec2(canvasWidth, totalNeeded));
    }
}

}  // namespace GUI
