#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iosfwd>
#include <numbers>

#include "Hardware/Core/BinarySerializer.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Hardware {

enum class SIDModel : uint8_t { MOS6581, MOS8580 };

inline constexpr float TANH_MAX = 4.5F;

[[nodiscard]] inline float FastTanh(float x) noexcept {
    // Padé [9/8] rational approximant: max error vs std::tanh on [-4.5, 4.5] is < 3.2e-7 in float32.
    const float xc = std::clamp(x, -TANH_MAX, TANH_MAX);
    const float x2 = xc * xc;
    const float num = xc * (34459425.0F + (x2 * (4729725.0F + (x2 * (135135.0F + (x2 * (990.0F + x2)))))));
    const float den = 34459425.0F + (x2 * (16216200.0F + (x2 * (945945.0F + (x2 * (13860.0F + (45.0F * x2)))))));
    return num / den;
}

struct SIDFilter {
    float filterLow = 0.0F;
    float filterBand = 0.0F;
    float filterG = 0.0F;
    float filterRPlusG = 1.0F;
    float filterDenomInv = 1.0F;
    float lpMask = 0.0F;
    float bpMask = 0.0F;
    float hpMask = 0.0F;
    float volScaled = 0.0F;
    float dcOffset6581 = 0.0F;
    double dcBlockerState = 0.0;
    double dcBlockerPrevIn = 0.0;
    bool filterCoefficientsDirty = true;

    inline void Reset() noexcept {
        filterLow = 0.0F;
        filterBand = 0.0F;
        filterG = 0.0F;
        filterRPlusG = 1.0F;
        filterDenomInv = 1.0F;
        lpMask = 0.0F;
        bpMask = 0.0F;
        hpMask = 0.0F;
        volScaled = 0.0F;
        dcOffset6581 = 0.0F;
        dcBlockerState = 0.0;
        dcBlockerPrevIn = 0.0;
        filterCoefficientsDirty = true;
    }

    [[nodiscard]] inline bool IsSilent() const noexcept {
        return filterLow == 0.0F && filterBand == 0.0F && dcBlockerState == 0.0;
    }

    constexpr void ClearDcBlocker() noexcept {
        dcBlockerState = 0.0;
        dcBlockerPrevIn = 0.0;
    }

    constexpr void MarkDirty() noexcept {
        filterCoefficientsDirty = true;
    }

    bool SaveState(std::ostream& out) const {
        const auto tmpLow = static_cast<double>(filterLow);
        const auto tmpBand = static_cast<double>(filterBand);
        BinarySerializer::Serialize(out, tmpLow);
        BinarySerializer::Serialize(out, tmpBand);
        BinarySerializer::Serialize(out, dcBlockerState);
        BinarySerializer::Serialize(out, dcBlockerPrevIn);
        return out.good();
    }

    bool LoadState(std::istream& inStream) {
        double tmpLow = 0.0;
        double tmpBand = 0.0;
        BinarySerializer::Deserialize(inStream, tmpLow);
        BinarySerializer::Deserialize(inStream, tmpBand);
        filterLow = static_cast<float>(tmpLow);
        filterBand = static_cast<float>(tmpBand);
        BinarySerializer::Deserialize(inStream, dcBlockerState);
        BinarySerializer::Deserialize(inStream, dcBlockerPrevIn);
        filterCoefficientsDirty = true;
        return inStream.good();
    }

    inline void UpdateVolumeAndMode(uint8_t reg18, SIDModel model) noexcept {
        const uint8_t currentVolume = reg18 & 0x0FU;
        lpMask = (reg18 & 0x10U) != 0U ? 1.0F : 0.0F;
        bpMask = (reg18 & 0x20U) != 0U ? 1.0F : 0.0F;
        hpMask = (reg18 & 0x40U) != 0U ? 1.0F : 0.0F;
        volScaled = static_cast<float>(currentVolume) * (1.0F / 15.0F);
        dcOffset6581 = (model == SIDModel::MOS6581) ? ((volScaled - 0.5F) * 0.45F) : 0.0F;
    }

    inline void UpdateFilterCoefficients(uint16_t fc, uint8_t res, SIDModel model,
                                         double clockRate = SidConstants::kNativeClockNtscHz) noexcept {
        const double fcScaled = static_cast<double>(fc) * (1.0 / 2047.0);
        double cutoffHz = 0.0;
        double filterQ = 1.0;
        if (model == SIDModel::MOS6581) {
            cutoffHz = 30.0 + (12000.0 * (fcScaled * fcScaled * fcScaled));
            double effectiveRes = (static_cast<double>(res) * (1.0 / 15.0)) * (1.0 - (fcScaled * fcScaled * 0.85));
            effectiveRes = std::max(0.0, effectiveRes);
            filterQ = 1.5 - effectiveRes;
        } else {
            cutoffHz = 30.0 + (fcScaled * 12000.0);
            filterQ = 2.0 - (1.8 * (static_cast<double>(res) * (1.0 / 15.0)));
        }
        cutoffHz = std::clamp(cutoffHz, 1.0, 24000.0);
        const double w = 2.0 * std::numbers::pi * cutoffHz / clockRate;
        const double g = std::tan(w * 0.5);
        const double r = 1.0 / filterQ;
        const double rPlusG = r + g;
        filterG = static_cast<float>(g);
        filterRPlusG = static_cast<float>(rPlusG);
        filterDenomInv = static_cast<float>(1.0 / (1.0 + (g * rPlusG)));
        filterCoefficientsDirty = false;
    }

    template <SIDModel Model>
    inline double Process(float filteredInput, float directOutput, bool voicesSilent) noexcept {
        float filterOutput = 0.0F;
        if (filteredInput != 0.0F || filterLow != 0.0F || filterBand != 0.0F) {
            const float hp = ((filteredInput * 0.75F) - filterLow - (filterBand * filterRPlusG)) * filterDenomInv;
            const float bp = filterBand + (filterG * hp);
            const float lp = filterLow + (filterG * bp);

            filterBand = bp + (filterG * hp);
            filterLow = lp + (filterG * bp);

            if constexpr (Model == SIDModel::MOS6581) {
                filterBand = FastTanh(filterBand);
                filterLow = FastTanh(filterLow);
            }

            if (std::abs(filterLow) < 1e-20F) {
                filterLow = 0.0F;
            }
            if (std::abs(filterBand) < 1e-20F) {
                filterBand = 0.0F;
            }

            filterOutput = (filterLow * lpMask) + (filterBand * bpMask) + (hp * hpMask);
            if constexpr (Model == SIDModel::MOS6581) {
                filterOutput += filteredInput * 0.05F;
            }
        }

        float mix = FastTanh((directOutput + filterOutput) * 0.25F);
        mix *= volScaled;
        if constexpr (Model == SIDModel::MOS6581) {
            mix += dcOffset6581;
        }

        constexpr double pole = (Model == SIDModel::MOS6581) ? 0.99995 : 0.9999;
        double filteredMix = static_cast<double>(mix) - dcBlockerPrevIn + (pole * dcBlockerState);
        if (voicesSilent && std::abs(filteredMix) < 1e-15) [[unlikely]] {
            filteredMix = 0.0;
            filterLow = 0.0F;
            filterBand = 0.0F;
            dcBlockerState = 0.0;
        } else {
            dcBlockerState = filteredMix;
        }
        dcBlockerPrevIn = static_cast<double>(mix);
        return filteredMix;
    }
};

}  // namespace Hardware
