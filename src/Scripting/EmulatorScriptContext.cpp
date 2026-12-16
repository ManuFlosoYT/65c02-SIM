#include "Scripting/EmulatorScriptContext.h"
#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware {

std::optional<int64_t> EmulatorScriptContext::resolveVariable(std::string_view name) const noexcept {
    if (m_cpu == nullptr || name.empty() || name.size() > 2) {
        return std::nullopt;
    }
    const auto c0 = static_cast<unsigned char>(name[0]) | 0x20U;
    if (name.size() == 1) {
        switch (c0) {
            case 'a':
                return static_cast<int64_t>(m_cpu->A);
            case 'x':
                return static_cast<int64_t>(m_cpu->X);
            case 'y':
                return static_cast<int64_t>(m_cpu->Y);
            case 'c':
                return static_cast<int64_t>(m_cpu->C);
            case 'z':
                return static_cast<int64_t>(m_cpu->Z);
            case 'i':
                return static_cast<int64_t>(m_cpu->I);
            case 'd':
                return static_cast<int64_t>(m_cpu->D);
            case 'b':
                return static_cast<int64_t>(m_cpu->B);
            case 'v':
                return static_cast<int64_t>(m_cpu->V);
            case 'n':
                return static_cast<int64_t>(m_cpu->N);
            default:
                return std::nullopt;
        }
    }
    switch (c0) {
        case 'p':
            if (name == "PC" || name == "pc") {
                return static_cast<int64_t>(m_cpu->PC);
            }
            break;
        case 's':
            if (name == "SP" || name == "sp") {
                return static_cast<int64_t>(m_cpu->SP);
            }
            break;
        default:
            break;
    }
    return std::nullopt;
}

int64_t EmulatorScriptContext::readIndexed(std::string_view /*name*/, uint16_t address) const {
    if (m_bus != nullptr) {
        return static_cast<int64_t>(m_bus->ReadDirect(address));
    }
    return 0;
}

}  // namespace Hardware
