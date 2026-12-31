#pragma once

#include <cstdint>

#include "Hardware/Comm/VIAConstants.h"

namespace Hardware {

using Byte = uint8_t;

struct VIAControlLines {
    bool ca1_in = true;
    bool ca2_in = true;
    bool cb1_in = true;
    bool cb2_in = true;
    bool ca2_out = true;
    bool cb1_out = true;
    bool cb2_out = true;

    struct EdgeResult {
        bool activeEdge = false;
        bool restoreHandshakeOut = false;
    };

    struct AccessResult {
        Byte ifrClearMask = 0;
        bool setHandshakeLow = false;
        bool pulsePending = false;
    };

    constexpr void Reset() noexcept {
        ca1_in = true;
        ca2_in = true;
        cb1_in = true;
        cb2_in = true;
        ca2_out = true;
        cb1_out = true;
        cb2_out = true;
    }

    [[nodiscard]] constexpr bool GetCA1() const noexcept { return ca1_in; }
    [[nodiscard]] constexpr bool GetCA2(Byte pcr) const noexcept {
        return (((pcr >> 1) & 0x07U) >= 4U) ? ca2_out : ca2_in;
    }
    [[nodiscard]] constexpr bool GetCB1(Byte acr) const noexcept {
        const Byte m = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        return (((VIAConstants::kSrCb1OutMask >> m) & 1U) != 0U) ? cb1_out : cb1_in;
    }
    [[nodiscard]] constexpr bool GetCB2(Byte acr, Byte pcr, bool srOutCb2) const noexcept {
        const Byte m = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        return (m != 0U) ? srOutCb2 : ((((pcr >> 5U) & 0x07U) >= 4U) ? cb2_out : cb2_in);
    }

    constexpr void SetCA2Out(bool val) noexcept { ca2_out = val; }
    constexpr void SetCB1Out(bool val) noexcept { cb1_out = val; }
    constexpr void SetCB2Out(bool val) noexcept { cb2_out = val; }

    [[nodiscard]] constexpr EdgeResult OnCA1(Byte pcr, bool val) noexcept {
        return HandleControlEdge(ca1_in, ca2_out, pcr, 0x01U, 1U, val);
    }

    [[nodiscard]] constexpr bool OnCA2(Byte pcr, bool val) noexcept {
        return HandleControlInputEdge(ca2_in, pcr, 1U, val);
    }

    [[nodiscard]] constexpr EdgeResult OnCB1(Byte pcr, bool val) noexcept {
        return HandleControlEdge(cb1_in, cb2_out, pcr, 0x10U, 5U, val);
    }

    [[nodiscard]] constexpr bool OnCB2(Byte pcr, bool val) noexcept {
        return HandleControlInputEdge(cb2_in, pcr, 5U, val);
    }

    [[nodiscard]] constexpr AccessResult OnPortARead(Byte pcr) noexcept {
        return HandlePortAccess(ca2_out, pcr, 1U, VIAConstants::kIfrCa1,
                                static_cast<Byte>(VIAConstants::kIfrCa1 | VIAConstants::kIfrCa2));
    }

    [[nodiscard]] constexpr AccessResult OnPortAWrite(Byte pcr) noexcept {
        return OnPortARead(pcr);
    }

    // static to satisfy readability-convert-member-functions-to-static
    [[nodiscard]] static constexpr Byte OnPortBRead(Byte pcr) noexcept {
        const Byte cb2Mode = static_cast<Byte>((pcr >> 5U) & 0x07U);
        return (cb2Mode == 1U || cb2Mode == 3U)
                   ? VIAConstants::kIfrCb1
                   : static_cast<Byte>(VIAConstants::kIfrCb1 | VIAConstants::kIfrCb2);
    }

    [[nodiscard]] constexpr AccessResult OnPortBWrite(Byte pcr) noexcept {
        return HandlePortAccess(cb2_out, pcr, 5U, VIAConstants::kIfrCb1,
                                static_cast<Byte>(VIAConstants::kIfrCb1 | VIAConstants::kIfrCb2));
    }

    constexpr void ApplyPCR(Byte pcr) noexcept {
        ApplyControlMode(ca2_out, pcr, 1U);
        ApplyControlMode(cb2_out, pcr, 5U);
    }

   private:
    [[nodiscard]] static constexpr EdgeResult HandleControlEdge(bool& pinIn, bool& handshakeOut, Byte pcr,
                                                                Byte edgeBit, unsigned int modeShift,
                                                                bool val) noexcept {
        const bool oldVal = pinIn;
        pinIn = val;
        const bool activeEdge = ((pcr & edgeBit) == 0U) ? (oldVal && !val) : (!oldVal && val);
        if (!activeEdge) {
            return {};
        }
        bool restore = false;
        if (((pcr >> modeShift) & 0x07U) == 4U) {
            handshakeOut = true;
            restore = true;
        }
        return {true, restore};
    }

    [[nodiscard]] static constexpr bool HandleControlInputEdge(bool& pinIn, Byte pcr, unsigned int modeShift,
                                                               bool val) noexcept {
        const bool oldVal = pinIn;
        pinIn = val;
        const Byte mode = static_cast<Byte>((pcr >> modeShift) & 0x07U);
        if (mode == 0U || mode == 1U) {
            return oldVal && !val;
        }
        if (mode == 2U || mode == 3U) {
            return !oldVal && val;
        }
        return false;
    }

    [[nodiscard]] static constexpr AccessResult HandlePortAccess(bool& handshakeOut, Byte pcr, unsigned int modeShift,
                                                                 Byte edgeOnlyMask, Byte bothMask) noexcept {
        const Byte mode = static_cast<Byte>((pcr >> modeShift) & 0x07U);
        const Byte clearMask = (mode == 1U || mode == 3U) ? edgeOnlyMask : bothMask;
        if (mode == 4U) {
            handshakeOut = false;
            return {clearMask, true, false};
        }
        if (mode == 5U) {
            handshakeOut = false;
            return {clearMask, true, true};
        }
        return {clearMask, false, false};
    }

    static constexpr void ApplyControlMode(bool& outPin, Byte pcr, unsigned int modeShift) noexcept {
        const Byte mode = static_cast<Byte>((pcr >> modeShift) & 0x07U);
        if (mode == 6U) {
            outPin = false;
        } else if (mode == 7U) {
            outPin = true;
        }
    }
};

}  // namespace Hardware
