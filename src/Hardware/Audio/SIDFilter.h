#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iosfwd>
#include <numbers>

#include "Hardware/Core/BinarySerializer.h"

namespace Hardware {

enum class SIDModel : uint8_t { MOS6581, MOS8580 };

inline constexpr std::size_t TANH_LUT_SIZE = 1024;
inline constexpr float TANH_MAX = 4.5F;
inline constexpr float TANH_SCALE = static_cast<float>(TANH_LUT_SIZE - 1U) / TANH_MAX;

inline constexpr std::array<float, TANH_LUT_SIZE> TANH_LUT = []() consteval {
    std::array<float, TANH_LUT_SIZE> lut{};
    for (std::size_t i = 0; i < TANH_LUT_SIZE; ++i) {
        const double x = (static_cast<double>(i) * static_cast<double>(TANH_MAX)) /
                         static_cast<double>(TANH_LUT_SIZE - 1U);
        const double x2 = x * x;
        lut[i] = static_cast<float>(
            x * (135135.0 + (x2 * (17325.0 + (x2 * (378.0 + x2))))) /
            (135135.0 + (x2 * (62370.0 + (x2 * (3150.0 + (x2 * 28.0)))))));
    }
    return lut;
}();

[[nodiscard]] inline float FastTanh(float x) noexcept {
    const float ax = std::abs(x);
    const float fidx = ax * TANH_SCALE;
    if (!(fidx < static_cast<float>(TANH_LUT_SIZE - 1U))) {
        return std::copysign(1.0F, x);
    }
    const auto idx = static_cast<std::size_t>(fidx);
    const float frac = fidx - static_cast<float>(idx);
    const float lo = TANH_LUT[idx];
    const float hi = TANH_LUT[idx + 1U];
    return std::copysign(std::fma(frac, hi - lo, lo), x);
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
        return filterLow == 0.0F && filterBand == 0.0F && dcBlockerState == 0.0 && dcBlockerPrevIn == 0.0;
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

    inline void UpdateFilterCoefficients(uint16_t fc, uint8_t res, SIDModel model, double clockRate = 1000000.0) noexcept {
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
        if (std::abs(filteredMix) < 1e-15 && voicesSilent) {
            filteredMix = 0.0;
            filterLow = 0.0F;
            filterBand = 0.0F;
            dcBlockerState = 0.0;
            dcBlockerPrevIn = 0.0;
        } else {
            dcBlockerState = filteredMix;
            dcBlockerPrevIn = static_cast<double>(mix);
        }
        return filteredMix;
    }
};

}  // namespace Hardware
