#pragma once

#include <cstdint>

#include "Hardware/Core/HardwareConstants.h"

namespace Control {

enum class CRTMonitorType : int {
    RGB = 0,
    GreenP1 = 1,  // Phosphor emission peaks: Green P1 (525nm), Amber P3 (590nm), White P4
    AmberP3 = 2,
    WhiteP4 = 3
};

struct CRTParams {
    bool scanlines = false;
    bool interlacing = true;
    bool curvature = true;
    bool chromatic = true;
    bool blur = true;
    bool shadowMask = true;
    bool vignette = true;
    bool cornerRounding = true;
    bool glassGlare = true;
    bool colorBleeding = true;
    bool noise = true;
    bool vsyncJitter = false;
    bool phosphorDecay = false;
    bool bloom = true;
    bool ghosting = false;
    bool halation = true;
    bool moire = true;
    bool rasterBeam = false;
    bool sharpPixels = true;
    bool humBar = true;
    CRTMonitorType monitorType = CRTMonitorType::RGB;
    float gamma = 2.20F;
    int nativeWidth = Hardware::VideoConstants::kVramWidth;
    int nativeHeight = Hardware::VideoConstants::kVramHeight;
    int internalScale = 8;

    [[nodiscard]] constexpr bool HasActiveFilters() const noexcept {
        return scanlines || interlacing || curvature || chromatic || blur ||
               shadowMask || vignette || cornerRounding || glassGlare ||
               colorBleeding || noise || vsyncJitter || phosphorDecay ||
               bloom || ghosting || halation || moire || humBar ||
               monitorType != CRTMonitorType::RGB;
    }

    [[nodiscard]] constexpr bool HasTimeDependentFilters() const noexcept {
        return interlacing || humBar || noise || vsyncJitter || phosphorDecay;
    }

    constexpr void SetAll(bool enabled) noexcept {
        scanlines = interlacing = curvature = chromatic = blur = shadowMask = vignette =
            cornerRounding = glassGlare = colorBleeding = noise = vsyncJitter = phosphorDecay =
                bloom = ghosting = halation = moire = sharpPixels = humBar = enabled;
        monitorType = CRTMonitorType::RGB;
        gamma = enabled ? 2.75F : 2.2F;
    }

    bool operator==(const CRTParams&) const = default;
};

}  // namespace Control
