#include "Hardware/CPU/Instructions/ControlFlow.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Hardware::Instructions {

template <bool Debug>
void BRK::Execute(CPU& cpu, Bus& bus) {
    cpu.B = true;
    Word returnPc = cpu.PC + 1;
    cpu.PushWord<Debug>(returnPc, bus);
    Byte processorStatus = cpu.GetStatus();
    cpu.PushByte<Debug>(processorStatus, bus);
    cpu.I = 1;
    cpu.D = 0;
    Word vectorAddr = kVectorIRQ;
    if (cpu.HasPendingNMI()) {
        vectorAddr = kVectorNMI;
        cpu.ClearPendingNMI();
    }
    cpu.PC = cpu.ReadWord<Debug>(vectorAddr, bus);
    cpu.UpdatePagePtr(bus);

    cpu.TraceBRK<Debug>(cpu.PC, returnPc);
}

template <bool Debug>
void RTI::Execute(CPU& cpu, Bus& bus) {
    cpu.TraceRTI<Debug>();
    Byte status = cpu.PopByte<Debug>(bus);
    cpu.SetStatus(status);
    cpu.PC = cpu.PopWord<Debug>(bus);
    cpu.UpdatePagePtr(bus);
}

template void BRK::Execute<true>(CPU&, Bus&);
template void BRK::Execute<false>(CPU&, Bus&);
template void RTI::Execute<true>(CPU&, Bus&);
template void RTI::Execute<false>(CPU&, Bus&);

}  // namespace Hardware::Instructions

