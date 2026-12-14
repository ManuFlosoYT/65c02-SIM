#include "Frontend/GUI/Debugger/ICPinoutViewer.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>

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

using PinEvalFn = int (*)(const Hardware::LogicSample&, const BusDeviceRanges&) noexcept;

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

template <int State>
constexpr int PinFixed(const Hardware::LogicSample& /*s*/, const BusDeviceRanges& /*r*/) noexcept {
    return State;
}

template <int Bit>
constexpr int PinAddrBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return (s.address >> Bit) & 1;
}

template <int Bit>
constexpr int PinDataBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return (s.data >> Bit) & 1;
}

template <int Bit>
constexpr int PinPortABit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return (s.portA >> Bit) & 1;
}

template <int Bit>
constexpr int PinPortBBit(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept {
    return (s.portB >> Bit) & 1;
}

constexpr int PinRdy(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.rdy ? 1 : 0; }
constexpr int PinIrqB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.irq ? 0 : 1; }
constexpr int PinNmiB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.nmi ? 0 : 1; }
constexpr int PinSync(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.sync ? 1 : 0; }
constexpr int PinRwB(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.rw ? 1 : 0; }
constexpr int PinCa1(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.ca1 ? 1 : 0; }
constexpr int PinCa2(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.ca2 ? 1 : 0; }
constexpr int PinCb1(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.cb1 ? 1 : 0; }
constexpr int PinCb2(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.cb2 ? 1 : 0; }
constexpr int PinTxd(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.uartTx ? 1 : 0; }
constexpr int PinRxd(const Hardware::LogicSample& s, const BusDeviceRanges& /*r*/) noexcept { return s.uartRx ? 1 : 0; }

constexpr int PinViaCS1(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return (s.address >= r.viaStart && s.address <= r.viaEnd) ? 1 : 0;
}
constexpr int PinViaCS2B(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return (s.address >= r.viaStart && s.address <= r.viaEnd) ? 0 : 1;
}
constexpr int PinAciaCS0(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return (s.address >= r.aciaStart && s.address <= r.aciaEnd) ? 1 : 0;
}
constexpr int PinAciaCS1B(const Hardware::LogicSample& s, const BusDeviceRanges& r) noexcept {
    return (s.address >= r.aciaStart && s.address <= r.aciaEnd) ? 0 : 1;
}

inline constexpr std::array<PinDescriptor, 20> kCpuLeftPins = {{
    {1, "/VPB", "Vector Pull (Active Low output during vector fetch)", &PinFixed<1>},
    {2, "RDY", "Ready input (halts CPU for wait states when low)", &PinRdy},
    {3, "PHI1O", "Phase 1 Clock Output", &PinFixed<0>},
    {4, "/IRQB", "Interrupt Request (Active Low input)", &PinIrqB},
    {5, "/MLB", "Memory Lock (Active Low output during read-modify-write)", &PinFixed<1>},
    {6, "/NMIB", "Non-Maskable Interrupt (Active Low input)", &PinNmiB},
    {7, "SYNC", "Opcode Fetch Synchronize (High during opcode fetch)", &PinSync},
    {8, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<-1>},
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
    {40, "/RESB", "Reset Input (Active Low)", &PinFixed<1>},
    {39, "PHI2O", "Phase 2 Clock Output", &PinFixed<1>},
    {38, "/SOB", "Set Overflow Input (Active Low)", &PinFixed<1>},
    {37, "PHI2", "Phase 2 Clock Input", &PinFixed<1>},
    {36, "BE", "Bus Enable (High enables Address and Data buses)", &PinFixed<1>},
    {35, "NC", "No Connection", &PinFixed<-1>},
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
    {21, "VSS", "Ground Reference (0V)", &PinFixed<-1>},
}};

inline constexpr std::array<PinDescriptor, 20> kViaLeftPins = {{
    {1, "VSS", "Ground Reference (0V)", &PinFixed<-1>},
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
    {20, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<-1>},
}};

inline constexpr std::array<PinDescriptor, 20> kViaRightPins = {{
    {40, "CA1", "Control Line A1 Input", &PinCa1},
    {39, "CA2", "Control Line A2 Input/Output", &PinCa2},
    {38, "RS0", "Register Select Bit 0", &PinAddrBit<0>},
    {37, "RS1", "Register Select Bit 1", &PinAddrBit<1>},
    {36, "RS2", "Register Select Bit 2", &PinAddrBit<2>},
    {35, "RS3", "Register Select Bit 3", &PinAddrBit<3>},
    {34, "/RESB", "Reset Input (Active Low)", &PinFixed<1>},
    {33, "D0", "Data Bus Bit 0", &PinDataBit<0>},
    {32, "D1", "Data Bus Bit 1", &PinDataBit<1>},
    {31, "D2", "Data Bus Bit 2", &PinDataBit<2>},
    {30, "D3", "Data Bus Bit 3", &PinDataBit<3>},
    {29, "D4", "Data Bus Bit 4", &PinDataBit<4>},
    {28, "D5", "Data Bus Bit 5", &PinDataBit<5>},
    {27, "D6", "Data Bus Bit 6", &PinDataBit<6>},
    {26, "D7", "Data Bus Bit 7", &PinDataBit<7>},
    {25, "PHI2", "Phase 2 Clock Input", &PinFixed<1>},
    {24, "CS1", "Chip Select 1 (Active High)", &PinViaCS1},
    {23, "/CS2B", "Chip Select 2 (Active Low)", &PinViaCS2B},
    {22, "/RWB", "Read / Write Input", &PinRwB},
    {21, "/IRQB", "Interrupt Request Output (Active Low)", &PinIrqB},
}};

inline constexpr std::array<PinDescriptor, 14> kAciaLeftPins = {{
    {1, "VSS", "Ground Reference (0V)", &PinFixed<-1>},
    {2, "CS0", "Chip Select 0 (Active High)", &PinAciaCS0},
    {3, "/CS1B", "Chip Select 1 (Active Low)", &PinAciaCS1B},
    {4, "/RESB", "Reset Input (Active Low)", &PinFixed<1>},
    {5, "RxC", "Receive Baud Clock Input/Output", &PinFixed<0>},
    {6, "XTLI", "Crystal Oscillator Input (1.8432 MHz)", &PinFixed<0>},
    {7, "XTLO", "Crystal Oscillator Output", &PinFixed<0>},
    {8, "/RTSB", "Request To Send Output (Active Low)", &PinFixed<1>},
    {9, "/CTSB", "Clear To Send Input (Active Low)", &PinFixed<1>},
    {10, "TxD", "Transmit Serial Data Output", &PinTxd},
    {11, "/DTRB", "Data Terminal Ready Output (Active Low)", &PinFixed<1>},
    {12, "RxD", "Receive Serial Data Input", &PinRxd},
    {13, "RS0", "Register Select Bit 0", &PinAddrBit<0>},
    {14, "RS1", "Register Select Bit 1", &PinAddrBit<1>},
}};

inline constexpr std::array<PinDescriptor, 14> kAciaRightPins = {{
    {28, "/RWB", "Read / Write Input (High = Read, Low = Write)", &PinRwB},
    {27, "PHI2", "Phase 2 Clock Input", &PinFixed<1>},
    {26, "/IRQB", "Interrupt Request Output (Active Low)", &PinIrqB},
    {25, "D7", "Data Bus Bit 7", &PinDataBit<7>},
    {24, "D6", "Data Bus Bit 6", &PinDataBit<6>},
    {23, "D5", "Data Bus Bit 5", &PinDataBit<5>},
    {22, "D4", "Data Bus Bit 4", &PinDataBit<4>},
    {21, "D3", "Data Bus Bit 3", &PinDataBit<3>},
    {20, "D2", "Data Bus Bit 2", &PinDataBit<2>},
    {19, "D1", "Data Bus Bit 1", &PinDataBit<1>},
    {18, "D0", "Data Bus Bit 0", &PinDataBit<0>},
    {17, "/DSRB", "Data Set Ready Input (Active Low)", &PinFixed<1>},
    {16, "/DCDB", "Data Carrier Detect Input (Active Low)", &PinFixed<1>},
    {15, "VDD", "Positive Supply Voltage (+5V)", &PinFixed<-1>},
}};

inline constexpr std::array<ICDescriptor, 3> kChips = {{
    {"W65C02S (CPU)", "W65C02S", kCpuLeftPins, kCpuRightPins},
    {"W65C22 (VIA)", "W65C22", kViaLeftPins, kViaRightPins},
    {"W65C51N (ACIA)", "W65C51N", kAciaLeftPins, kAciaRightPins},
}};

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
                 ImVec2 mousePos) {
    for (size_t i = 0; i < pins.size(); ++i) {
        const auto& pin = pins[i];
        const int state = pin.evalState(sample, busRanges);
        const float py = chipY + 22.0F + static_cast<float>(i) * pinPitch;

        const float stubX0 = isRightSide ? (chipX + chipWidth) : (chipX - stubLen);
        const float stubX1 = isRightSide ? (chipX + chipWidth + stubLen) : chipX;
        drawList->AddRectFilled(ImVec2(stubX0, py - stubThick * 0.5F),
                                ImVec2(stubX1, py + stubThick * 0.5F),
                                IM_COL32(175, 182, 195, 255), 1.0F);

        const std::string numStr = std::to_string(pin.number);
        const ImVec2 numSz = ImGui::CalcTextSize(numStr.c_str());
        const float numX = isRightSide ? (chipX + chipWidth - numSz.x - 4.0F) : (chipX + 4.0F);
        drawList->AddText(ImVec2(numX, py - 7.0F), IM_COL32(130, 140, 160, 255), numStr.c_str());

        const ImVec2 lblSz = ImGui::CalcTextSize(pin.label);
        const float lblX = isRightSide ? (chipX + chipWidth + stubLen + 6.0F) : (chipX - stubLen - 6.0F - lblSz.x);
        drawList->AddText(ImVec2(lblX, py - 7.0F), IM_COL32(230, 235, 245, 255), pin.label);

        const float ledX = isRightSide ? (lblX + lblSz.x + 8.0F + ledRadius) : (lblX - 8.0F - ledRadius);
        const ImU32 ledCol = (state == 1)
                                 ? IM_COL32(50, 220, 50, 255)
                                 : (state == 0 ? IM_COL32(70, 70, 70, 255) : IM_COL32(120, 120, 120, 255));
        drawList->AddCircleFilled(ImVec2(ledX, py), ledRadius, ledCol);
        drawList->AddCircle(ImVec2(ledX, py), ledRadius, IM_COL32(20, 20, 20, 255), 12, 1.0F);

        const ImVec2 hoverMin(isRightSide ? (chipX + chipWidth - 16.0F) : (ledX - 5.0F), py - pinPitch * 0.5F);
        const ImVec2 hoverMax(isRightSide ? (ledX + 6.0F) : (chipX + 16.0F), py + pinPitch * 0.5F);
        if (mousePos.x >= hoverMin.x && mousePos.x <= hoverMax.x &&
            mousePos.y >= hoverMin.y && mousePos.y <= hoverMax.y) {
            drawList->AddRectFilled(hoverMin, hoverMax, IM_COL32(255, 255, 255, 24), 3.0F);
            if (ImGui::BeginTooltip()) {
                ImGui::TextColored(ImVec4(0.22F, 0.74F, 0.97F, 1.0F), "Pin %d: %s", pin.number, pin.label);
                ImGui::Separator();
                ImGui::TextUnformatted(pin.desc);
                if (state == 1) {
                    ImGui::TextColored(ImVec4(0.20F, 0.86F, 0.20F, 1.0F), "Logic Level: HIGH (1)");
                } else if (state == 0) {
                    ImGui::TextColored(ImVec4(0.85F, 0.30F, 0.30F, 1.0F), "Logic Level: LOW (0)");
                } else {
                    ImGui::TextColored(ImVec4(0.60F, 0.60F, 0.60F, 1.0F), "Logic Level: INACTIVE / POWER");
                }
                ImGui::EndTooltip();
            }
        }
    }
}

}  // namespace

void ICPinoutViewer::Draw(int& selectedChip,
                          const Hardware::LogicSample& sample,
                          const BusDeviceRanges& busRanges,
                          float availWidth,
                          float /*availHeight*/) {
    std::array<const char*, kChips.size()> chipLabels{};
    float maxChipW = 0.0F;
    for (size_t i = 0; i < kChips.size(); ++i) {
        chipLabels[i] = kChips[i].comboLabel;
        maxChipW = std::max(maxChipW, ImGui::CalcTextSize(chipLabels[i]).x);
    }
    const float chipComboWidth = maxChipW + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2.0F + 16.0F;

    selectedChip = std::clamp(selectedChip, 0, static_cast<int>(kChips.size()) - 1);

    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 10.0F, ImGui::GetCursorPosY() + 4.0F));
    ImGui::TextUnformatted("Chip:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(chipComboWidth);
    ImGui::Combo("##SelectIC", &selectedChip, chipLabels.data(), static_cast<int>(chipLabels.size()));

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0F);
    ImGui::TextDisabled("Cycle: #%llu", static_cast<unsigned long long>(sample.cycle));
    ImGui::Spacing();

    const ICDescriptor& chip = kChips[static_cast<size_t>(selectedChip)];
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const float canvasWidth = std::max(availWidth, 260.0F);

    const size_t pinCount = chip.leftPins.size();
    constexpr float pinPitch = 21.0F;
    constexpr float stubLen = 14.0F;
    constexpr float stubThick = 6.0F;
    constexpr float ledRadius = 4.0F;
    constexpr float chipWidth = 100.0F;
    const float chipHeight = static_cast<float>(pinCount) * pinPitch + 26.0F;

    const float centerX = canvasPos.x + canvasWidth * 0.5F;
    const float chipX = centerX - chipWidth * 0.5F;

    const float remainingPaneHeight = ImGui::GetContentRegionAvail().y;
    float chipY = canvasPos.y + 6.0F;
    if (remainingPaneHeight > chipHeight + 14.0F) {
        chipY = canvasPos.y + (remainingPaneHeight - chipHeight) * 0.5F;
    }

    drawList->AddRectFilled(ImVec2(chipX, chipY),
                            ImVec2(chipX + chipWidth, chipY + chipHeight),
                            IM_COL32(26, 29, 36, 255), 6.0F);
    drawList->AddRect(ImVec2(chipX, chipY),
                      ImVec2(chipX + chipWidth, chipY + chipHeight),
                      IM_COL32(65, 72, 88, 255), 6.0F, 0, 1.5F);

    drawList->AddCircleFilled(ImVec2(centerX, chipY), 7.5F, IM_COL32(18, 20, 25, 255));
    drawList->AddCircle(ImVec2(centerX, chipY), 7.5F, IM_COL32(65, 72, 88, 255), 16, 1.2F);

    drawList->AddCircleFilled(ImVec2(chipX + 11.0F, chipY + 14.0F), 3.0F, IM_COL32(45, 50, 62, 255));

    const float textCenterY = chipY + chipHeight * 0.5F;
    AddTextRotated(drawList, ImVec2(centerX, textCenterY), 1.5707963F, IM_COL32(220, 225, 235, 255), chip.chipTitle);

    const ImVec2 mousePos = ImGui::GetMousePos();
    DrawPinSide(drawList, chip.leftPins, false, sample, busRanges, chipX, chipY, chipWidth, pinPitch, stubLen,
                stubThick, ledRadius, mousePos);
    DrawPinSide(drawList, chip.rightPins, true, sample, busRanges, chipX, chipY, chipWidth, pinPitch, stubLen,
                stubThick, ledRadius, mousePos);

    const float totalNeeded = (chipY + chipHeight + 14.0F) - canvasPos.y;
    if (totalNeeded > remainingPaneHeight) {
        ImGui::Dummy(ImVec2(canvasWidth, totalNeeded));
    }
}

}  // namespace GUI
