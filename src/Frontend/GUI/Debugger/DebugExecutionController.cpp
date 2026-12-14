#include "Frontend/GUI/Debugger/DebugExecutionController.h"

#include <algorithm>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/UIModalState.h"
#include "Hardware/Core/MemoryFuzzer.h"

namespace GUI {

void DebugExecutionController::ToggleRunPause(Backend::IEmulatorBackend& backend) {
    if (backend.IsPaused()) {
        backend.Resume();
    } else {
        backend.Pause();
    }
    backend.GetSID().SetEmulationPaused(backend.IsPaused());
}

void DebugExecutionController::Step(Backend::IEmulatorBackend& backend) {
    backend.DecayHeatmap(48);
    backend.GetSID().SetEmulationPaused(false);
    backend.Pause();
    backend.Step();
    backend.GetSID().SetEmulationPaused(true);
}

void DebugExecutionController::StepBack(Backend::IEmulatorBackend& backend) {
    backend.GetSID().SetEmulationPaused(false);
    backend.Pause();
    backend.StepBack();
    backend.GetSID().SetEmulationPaused(true);
}

void DebugExecutionController::Reset(Control::RomCartridgeController& romCartridge) {
    romCartridge.PromptOrExecuteCartridgeAction(Control::PendingCartridgeAction::Reset);
}

void DebugExecutionController::DecayHeatmap(Backend::IEmulatorBackend& backend, float deltaTimeSeconds) {
    if (backend.IsPaused()) {
        return;
    }
    const auto decay = static_cast<uint8_t>(std::clamp(static_cast<int>(255.0F * deltaTimeSeconds / 0.8F), 1, 255));
    backend.DecayHeatmap(decay);
}

void DebugExecutionController::SetRegister(Backend::IEmulatorBackend& backend, CpuRegister reg, uint16_t value) {
    backend.WaitUntilSafeToMutate();
    Hardware::CPU& cpu = backend.GetCPU();
    switch (reg) {
        case CpuRegister::PC:
            cpu.PC = value;
            cpu.UpdatePagePtr(backend.GetMem());
            break;
        case CpuRegister::SP:
            cpu.SP = value;
            break;
        case CpuRegister::A:
            cpu.A = static_cast<uint8_t>(value);
            break;
        case CpuRegister::X:
            cpu.X = static_cast<uint8_t>(value);
            break;
        case CpuRegister::Y:
            cpu.Y = static_cast<uint8_t>(value);
            break;
    }
}

void DebugExecutionController::WriteMemory(Backend::IEmulatorBackend& backend, uint16_t address, uint8_t value) {
    backend.WaitUntilSafeToMutate();
    backend.GetMem().WriteDirect(address, value);
}

void DebugExecutionController::FuzzMemory(Backend::IEmulatorBackend& backend, uint16_t startAddr, uint16_t endAddr) {
    backend.WaitUntilSafeToMutate();
    Hardware::MemoryFuzzer::FuzzMemory(backend.GetMem(), startAddr, endAddr);
}

void DebugExecutionController::CorruptRandomByte(Backend::IEmulatorBackend& backend) {
    backend.WaitUntilSafeToMutate();
    Hardware::MemoryFuzzer::CorruptRandomByte(backend.GetMem());
}

}  // namespace GUI
