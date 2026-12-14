#pragma once

namespace Hardware {
class CPU;
}  // namespace Hardware

namespace GUI {

void DrawRegistersSection(const Hardware::CPU* cpu, float uiScale);

class RegistersPanel {
public:
    void Draw(const Hardware::CPU* cpu, float uiScale) const {
        DrawRegistersSection(cpu, uiScale);
    }
};

}  // namespace GUI
