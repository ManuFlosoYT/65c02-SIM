#pragma once

#include <cstdint>

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
class SessionController;
}  // namespace Control

namespace GUI {

enum class CpuRegister : std::uint8_t { PC, SP, A, X, Y };

class DebugExecutionController {
public:
    static void ToggleRunPause(Backend::IEmulatorBackend& backend);
    static void Step(Backend::IEmulatorBackend& backend);
    static void StepBack(Backend::IEmulatorBackend& backend);
    static void Reset(Control::SessionController& session);
    static void SetRegister(Backend::IEmulatorBackend& backend, CpuRegister reg, uint16_t value);
    static void WriteMemory(Backend::IEmulatorBackend& backend, uint16_t address, uint8_t value);
    static void FuzzMemory(Backend::IEmulatorBackend& backend, uint16_t startAddr, uint16_t endAddr);
    static void CorruptRandomByte(Backend::IEmulatorBackend& backend);
};

}  // namespace GUI
