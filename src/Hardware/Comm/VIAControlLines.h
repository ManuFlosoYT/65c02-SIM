#pragma once

#include <cstdint>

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
        const Byte m = static_cast<Byte>((acr >> 2) & 0x07U);
        return (((0x76U >> m) & 1U) != 0) ? cb1_out : cb1_in;
    }
    [[nodiscard]] constexpr bool GetCB2(Byte acr, Byte pcr, bool srOutCb2) const noexcept {
        const Byte m = static_cast<Byte>((acr >> 2) & 0x07U);
        return (m != 0) ? srOutCb2 : ((((pcr >> 5) & 0x07U) >= 4U) ? cb2_out : cb2_in);
    }

    constexpr void SetCA2Out(bool val) noexcept { ca2_out = val; }
    constexpr void SetCB1Out(bool val) noexcept { cb1_out = val; }
    constexpr void SetCB2Out(bool val) noexcept { cb2_out = val; }

    [[nodiscard]] constexpr EdgeResult OnCA1(Byte pcr, bool val) noexcept {
        const bool oldCa1 = ca1_in;
        ca1_in = val;
        const bool activeEdge = ((pcr & 0x01U) == 0U) ? (oldCa1 && !val) : (!oldCa1 && val);
        if (!activeEdge) {
            return {};
        }
        bool restore = false;
        if (((pcr >> 1) & 0x07U) == 4U) {
            ca2_out = true;
            restore = true;
        }
        return {true, restore};
    }

    [[nodiscard]] constexpr bool OnCA2(Byte pcr, bool val) noexcept {
        const bool oldCa2 = ca2_in;
        ca2_in = val;
        const Byte ca2Mode = static_cast<Byte>((pcr >> 1) & 0x07U);
        if (ca2Mode == 0U || ca2Mode == 1U) {
            return oldCa2 && !val;
        }
        if (ca2Mode == 2U || ca2Mode == 3U) {
            return !oldCa2 && val;
        }
        return false;
    }

    [[nodiscard]] constexpr EdgeResult OnCB1(Byte pcr, bool val) noexcept {
        const bool oldCb1 = cb1_in;
        cb1_in = val;
        const bool activeEdge = ((pcr & 0x10U) == 0U) ? (oldCb1 && !val) : (!oldCb1 && val);
        if (!activeEdge) {
            return {};
        }
        bool restore = false;
        if (((pcr >> 5) & 0x07U) == 4U) {
            cb2_out = true;
            restore = true;
        }
        return {true, restore};
    }

    [[nodiscard]] constexpr bool OnCB2(Byte pcr, bool val) noexcept {
        const bool oldCb2 = cb2_in;
        cb2_in = val;
        const Byte cb2Mode = static_cast<Byte>((pcr >> 5) & 0x07U);
        if (cb2Mode == 0U || cb2Mode == 1U) {
            return oldCb2 && !val;
        }
        if (cb2Mode == 2U || cb2Mode == 3U) {
            return !oldCb2 && val;
        }
        return false;
    }

    [[nodiscard]] constexpr AccessResult OnPortARead(Byte pcr) noexcept {
        const Byte ca2Mode = static_cast<Byte>((pcr >> 1) & 0x07U);
        const Byte clearMask =
            (ca2Mode == 1U || ca2Mode == 3U) ? static_cast<Byte>(0x02U) : static_cast<Byte>(0x03U);
        if (ca2Mode == 4U) {
            ca2_out = false;
            return {clearMask, true, false};
        }
        if (ca2Mode == 5U) {
            ca2_out = false;
            return {clearMask, true, true};
        }
        return {clearMask, false, false};
    }

    [[nodiscard]] constexpr AccessResult OnPortAWrite(Byte pcr) noexcept {
        return OnPortARead(pcr);
    }

    // static to satisfy readability-convert-member-functions-to-static
    [[nodiscard]] static constexpr Byte OnPortBRead(Byte pcr) noexcept {
        const Byte cb2Mode = static_cast<Byte>((pcr >> 5) & 0x07U);
        return (cb2Mode == 1U || cb2Mode == 3U) ? static_cast<Byte>(0x10U) : static_cast<Byte>(0x18U);
    }

    [[nodiscard]] constexpr AccessResult OnPortBWrite(Byte pcr) noexcept {
        const Byte cb2Mode = static_cast<Byte>((pcr >> 5) & 0x07U);
        const Byte clearMask =
            (cb2Mode == 1U || cb2Mode == 3U) ? static_cast<Byte>(0x10U) : static_cast<Byte>(0x18U);
        if (cb2Mode == 4U) {
            cb2_out = false;
            return {clearMask, true, false};
        }
        if (cb2Mode == 5U) {
            cb2_out = false;
            return {clearMask, true, true};
        }
        return {clearMask, false, false};
    }

    constexpr void ApplyPCR(Byte pcr) noexcept {
        const Byte ca2Mode = static_cast<Byte>((pcr >> 1) & 0x07U);
        if (ca2Mode == 6U) {
            ca2_out = false;
        } else if (ca2Mode == 7U) {
            ca2_out = true;
        }

        const Byte cb2Mode = static_cast<Byte>((pcr >> 5) & 0x07U);
        if (cb2Mode == 6U) {
            cb2_out = false;
        } else if (cb2Mode == 7U) {
            cb2_out = true;
        }
    }
};

}  // namespace Hardware
