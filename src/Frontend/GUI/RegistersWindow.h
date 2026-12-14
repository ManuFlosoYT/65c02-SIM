#pragma once

namespace Hardware {
class CPU;
}  // namespace Hardware

namespace GUI {

void DrawRegistersSection(const Hardware::CPU* cpu, float uiScale);

}  // namespace GUI
