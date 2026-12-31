#pragma once

#include <cstdint>

namespace Hardware::VIAConstants {

inline constexpr uint8_t kIfrIrq = 0x80U;
inline constexpr uint8_t kIfrT1 = 0x40U;
inline constexpr uint8_t kIfrT2 = 0x20U;
inline constexpr uint8_t kIfrCb1 = 0x10U;
inline constexpr uint8_t kIfrCb2 = 0x08U;
inline constexpr uint8_t kIfrSr = 0x04U;
inline constexpr uint8_t kIfrCa1 = 0x02U;
inline constexpr uint8_t kIfrCa2 = 0x01U;
inline constexpr uint8_t kIfrMask = 0x7FU;

inline constexpr uint8_t kAcrT1ControlMask = 0xC0U;
inline constexpr uint8_t kAcrT1Pb7Out = 0x80U;
inline constexpr uint8_t kAcrT1Continuous = 0x40U;
inline constexpr uint8_t kAcrT2PulseCount = 0x20U;
inline constexpr unsigned int kAcrSrModeShift = 2U;
inline constexpr uint8_t kAcrSrModeMask = 0x07U;
inline constexpr uint8_t kAcrPbLatch = 0x02U;
inline constexpr uint8_t kAcrPaLatch = 0x01U;

// Bitmasks indexed by 3-bit SR mode (ACR bits 4..2)
inline constexpr unsigned int kSrT2ReloadMask = 0x32U;  // modes 1, 4, 5
inline constexpr unsigned int kSrCb1OutMask = 0x76U;    // modes 1, 2, 4, 5, 6

}  // namespace Hardware::VIAConstants
