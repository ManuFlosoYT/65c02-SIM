#include "SIDResampler.h"

#include <numbers>

namespace Hardware {

SIDResampler::SIDResampler(double inRate, double outRate) {
    SetRates(inRate, outRate);
}

void SIDResampler::SetRates(double inRate, double outRate) {
    if (numInputTaps != 0U &&
        std::abs(inRate - (inputRate * static_cast<double>(decimFactor))) < 1e-6 &&
        std::abs(outRate - outputRate) < 1e-6) {
        return;
    }

    const double rawRatio = inRate / outRate;
    decimFactor = (rawRatio >= 8.0) ? static_cast<uint32_t>(std::bit_floor(static_cast<std::size_t>(rawRatio / 4.0))) : 1U;
    decimCount = 0U;
    decimInv = 1.0 / static_cast<double>(decimFactor);
    decimAccum = 0.0;

    inputRate = inRate / static_cast<double>(decimFactor);
    outputRate = outRate;
    ratio = inputRate / outputRate;
    phaseScale = static_cast<double>(PHASES);

    const uint32_t actualTaps = std::max<uint32_t>(1U, static_cast<uint32_t>(FILTER_TAPS * ratio));
    numInputTaps = (actualTaps + 7U) & ~7U;
    ringBufferSize = numInputTaps + 2U;
    silentSampleCount = numInputTaps;
    ringIndex = 0U;
    fractionalTime = 0.0;
    initialized = false;

    outputBuffer.fill(0.0F);
    outputReadIndex = 0U;
    outputWriteIndex = 0U;
    outputCount = 0U;
}

void SIDResampler::InitializeTables() noexcept {
    ringBuffer.assign(static_cast<std::size_t>(ringBufferSize) * 2U, 0.0F);
    BuildPolyphaseTable();
    initialized = true;
}

double SIDResampler::BesselI0(double x) {
    double sum = 1.0;
    double term = 1.0;
    double x2_4 = (x * x) / 4.0;
    for (int i = 1; i < 20; ++i) {
        term *= x2_4 / (i * i);
        sum += term;
        if (term < 1e-12 * sum) break;
    }
    return sum;
}

void SIDResampler::BuildPolyphaseTable() {
    const double cutoff = (outputRate * 0.45) / inputRate;  // 90% Nyquist for transition band

    const int tapCount = std::max(1, static_cast<int>(FILTER_TAPS * ratio));
    const int halfTaps = tapCount / 2;

    firTable.assign(static_cast<std::size_t>(numInputTaps) * PHASES, 0.0F);

    constexpr double kaiserBeta = 7.0;  // Kaiser beta=7.0 yields ~70dB stopband attenuation
    const double i0Beta = BesselI0(kaiserBeta);

    for (int p = 0; p < PHASES; ++p) {
        const double phaseOffset = static_cast<double>(p) / PHASES;
        const std::size_t rowOffset = static_cast<std::size_t>(p) * numInputTaps;

        double sum = 0.0;
        for (int i = 0; i < tapCount; ++i) {
            const double x = (i - halfTaps) - phaseOffset;

            double sinc = 1.0;
            if (x != 0.0) {
                const double piX = std::numbers::pi * x * 2.0 * cutoff;
                sinc = std::sin(piX) / piX;
            }

            double window = 0.0;
            const double arg = (2.0 * x) / tapCount;
            if (arg >= -1.0 && arg <= 1.0) {
                window = BesselI0(kaiserBeta * std::sqrt(1.0 - arg * arg)) / i0Beta;
            }

            const double coeff = sinc * window;
            firTable[rowOffset + static_cast<std::size_t>(i)] = static_cast<float>(coeff);
            sum += coeff;
        }

        if (sum > 0.0) {
            const float invSum = static_cast<float>(1.0 / sum);
            for (int i = 0; i < tapCount; ++i) {
                firTable[rowOffset + static_cast<std::size_t>(i)] *= invSum;
            }
        }
    }
}

void SIDResampler::Clear() noexcept {
    if (initialized) {
        std::fill(ringBuffer.begin(), ringBuffer.end(), 0.0F);
    }
    ringIndex = 0U;
    silentSampleCount = numInputTaps;
    fractionalTime = 0.0;
    decimCount = 0U;
    decimAccum = 0.0;
    outputReadIndex = 0U;
    outputWriteIndex = 0U;
    outputCount = 0U;
}

void SIDResampler::ProduceOutputSample() noexcept {
    fractionalTime -= ratio;

    float outSample = 0.0F;
    if (silentSampleCount < numInputTaps) {
        const int phaseIdx = std::clamp(static_cast<int>(fractionalTime * phaseScale), 0, PHASES - 1);

        std::size_t readIdx = static_cast<std::size_t>(ringIndex) + ringBufferSize - numInputTaps;
        if (readIdx >= ringBufferSize) {
            readIdx -= ringBufferSize;
        }

        const float* const tablePtr = firTable.data() + (static_cast<std::size_t>(phaseIdx) * numInputTaps);
        const float* const samplePtr = ringBuffer.data() + readIdx;

        float acc0 = 0.0F;
        float acc1 = 0.0F;
        float acc2 = 0.0F;
        float acc3 = 0.0F;
        float acc4 = 0.0F;
        float acc5 = 0.0F;
        float acc6 = 0.0F;
        float acc7 = 0.0F;
        for (std::size_t i = 0; i < numInputTaps; i += 8U) {
            acc0 += samplePtr[i + 0U] * tablePtr[i + 0U];
            acc1 += samplePtr[i + 1U] * tablePtr[i + 1U];
            acc2 += samplePtr[i + 2U] * tablePtr[i + 2U];
            acc3 += samplePtr[i + 3U] * tablePtr[i + 3U];
            acc4 += samplePtr[i + 4U] * tablePtr[i + 4U];
            acc5 += samplePtr[i + 5U] * tablePtr[i + 5U];
            acc6 += samplePtr[i + 6U] * tablePtr[i + 6U];
            acc7 += samplePtr[i + 7U] * tablePtr[i + 7U];
        }
        outSample = ((acc0 + acc1) + (acc2 + acc3)) + ((acc4 + acc5) + (acc6 + acc7));
    }

    if (outputCount == outputBuffer.size()) [[unlikely]] {
        outputReadIndex = static_cast<uint8_t>((outputReadIndex + 1U) & (outputBuffer.size() - 1U));
    } else {
        ++outputCount;
    }
    outputBuffer[outputWriteIndex] = outSample;
    outputWriteIndex = static_cast<uint8_t>((outputWriteIndex + 1U) & (outputBuffer.size() - 1U));
}

} // namespace Hardware
