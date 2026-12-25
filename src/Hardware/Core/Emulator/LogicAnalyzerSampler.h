#pragma once

#include <atomic>

#include "Hardware/Core/Emulator/HardwareRig.h"

namespace Core {

class LogicAnalyzerSampler {
   public:
    static void Sample(HardwareRig& rig, Hardware::Word addr, Hardware::Byte data, bool rw, bool sync) noexcept {
        if (!rig.logicAnalyzerEnabled.load(std::memory_order_relaxed)) {
            return;
        }
        Hardware::LogicSample sample{};
        sample.cycle = rig.totalCycles.load(std::memory_order_relaxed);
        sample.address = addr;
        sample.data = data;
        sample.rw = rw ? 1U : 0U;
        sample.sync = sync ? 1U : 0U;
        sample.rdy = 1U;
        sample.irq = (rig.via.isIRQAsserted() || rig.acia.HasIRQ() || rig.interrupts.IsIRQPending()) ? 1U : 0U;
        sample.nmi = rig.interrupts.IsNMIPending() ? 1U : 0U;
        sample.ca1 = rig.via.GetCA1() ? 1U : 0U;
        sample.ca2 = rig.via.GetCA2() ? 1U : 0U;
        sample.cb1 = rig.via.GetCB1() ? 1U : 0U;
        sample.cb2 = rig.via.GetCB2() ? 1U : 0U;
        sample.spiCs = !rig.sdcard.IsCSActive() ? 1U : 0U;
        sample.spiClk = rig.sdcard.IsCSActive() ? 1U : 0U;
        sample.spiMosi = (rig.sdcard.GetLastMOSI() & 0x80U) != 0U ? 1U : 0U;
        sample.spiMiso = (rig.sdcard.GetLastMISO() & 0x80U) != 0U ? 1U : 0U;
        sample.uartTx = rig.acia.GetTxPin() ? 1U : 0U;
        sample.uartRx = rig.acia.GetRxPin() ? 1U : 0U;
        sample.portA = rig.via.GetPortA();
        sample.portB = rig.via.GetPortB();
        rig.logicAnalyzer.RecordSample(sample);
    }
};

}  // namespace Core
