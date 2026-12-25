#pragma once

#include <atomic>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Comm/ACIA.h"
#include "Hardware/Comm/VIA.h"
#include "Hardware/Core/Bus.h"

namespace Core {

class InterruptController {
   public:
    InterruptController() = default;
    ~InterruptController() = default;
    InterruptController(const InterruptController&) = delete;
    InterruptController& operator=(const InterruptController&) = delete;
    InterruptController(InterruptController&&) = delete;
    InterruptController& operator=(InterruptController&&) = delete;

    void Reset() noexcept {
        pendingIRQ.store(false, std::memory_order_relaxed);
        pendingNMI.store(false, std::memory_order_relaxed);
        pendingInterruptAny.store(false, std::memory_order_relaxed);
    }

    void TriggerIRQ() noexcept {
        pendingIRQ.store(true, std::memory_order_relaxed);
        pendingInterruptAny.store(true, std::memory_order_relaxed);
    }

    void TriggerNMI(Hardware::CPU& cpu) noexcept {
        pendingNMI.store(true, std::memory_order_relaxed);
        pendingInterruptAny.store(true, std::memory_order_relaxed);
        cpu.TriggerNMI();
    }

    inline void NotePeripheralIRQ(bool asserted) noexcept {
        if (asserted) [[unlikely]] {
            pendingInterruptAny.store(true, std::memory_order_relaxed);
        }
    }

    [[nodiscard]] inline bool HasAnyPending() const noexcept {
        return pendingInterruptAny.load(std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool IsIRQPending() const noexcept {
        return pendingIRQ.load(std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool IsNMIPending() const noexcept {
        return pendingNMI.load(std::memory_order_relaxed);
    }

    inline void RefreshPendingFlag(const Hardware::VIA& via, const Hardware::ACIA& acia) noexcept {
        const bool any = pendingIRQ.load(std::memory_order_relaxed) ||
                         pendingNMI.load(std::memory_order_relaxed) ||
                         via.isIRQAsserted() || acia.HasIRQ();
        pendingInterruptAny.store(any, std::memory_order_relaxed);
    }

    [[nodiscard]] std::atomic<bool>& PendingAnyAtomic() noexcept {
        return pendingInterruptAny;
    }

    template <bool Debug>
    inline void ServiceIfPendingUnchecked(Hardware::CPU& cpu, Hardware::Bus& bus,
                                          const Hardware::VIA& via, const Hardware::ACIA& acia) {
        if (pendingNMI.load(std::memory_order_relaxed) && !cpu.HasPendingNMI()) {
            pendingNMI.store(false, std::memory_order_relaxed);
        }
        const bool nmiPending = pendingNMI.load(std::memory_order_relaxed);
        if (!nmiPending && cpu.I != 0 && !cpu.waiting && !pendingIRQ.load(std::memory_order_relaxed)) {
            return;
        }
        const bool irqPending = pendingIRQ.load(std::memory_order_relaxed) || acia.HasIRQ() || via.isIRQAsserted();

        if (!nmiPending && !irqPending) {
            pendingInterruptAny.store(false, std::memory_order_relaxed);
            return;
        }

        if (nmiPending) {
            cpu.waiting = false;
            if (cpu.remainingCycles == 0) {
                pendingNMI.store(false, std::memory_order_relaxed);
                cpu.NMI<Debug>(bus);
            }
        } else if (irqPending) {
            const bool wasWaiting = cpu.waiting;
            cpu.waiting = false;
            if (cpu.remainingCycles == 0) {
                if (cpu.I == 0) {
                    cpu.IRQ<Debug>(bus);
                    pendingIRQ.store(false, std::memory_order_relaxed);
                } else if (wasWaiting) {
                    pendingIRQ.store(false, std::memory_order_relaxed);
                } else if (!acia.HasIRQ() && !via.isIRQAsserted()) {
                    pendingIRQ.store(false, std::memory_order_relaxed);
                }
            }
        }

        const bool stillPending = pendingNMI.load(std::memory_order_relaxed) ||
                                  pendingIRQ.load(std::memory_order_relaxed) ||
                                  acia.HasIRQ() || via.isIRQAsserted();
        pendingInterruptAny.store(stillPending, std::memory_order_relaxed);
    }

    template <bool Debug>
    inline void ServiceIfPending(Hardware::CPU& cpu, Hardware::Bus& bus,
                                 const Hardware::VIA& via, const Hardware::ACIA& acia) {
        if (!pendingInterruptAny.load(std::memory_order_relaxed)) {
            return;
        }
        ServiceIfPendingUnchecked<Debug>(cpu, bus, via, acia);
    }

   private:
    std::atomic<bool> pendingIRQ{false};
    std::atomic<bool> pendingNMI{false};
    std::atomic<bool> pendingInterruptAny{false};
};

}  // namespace Core
