#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Hardware {

class SIDResampler {
public:
    SIDResampler(double inputRate = 1000000.0, double outputRate = 48000.0);
    ~SIDResampler() = default;

    void SetRates(double inRate, double outRate);

    bool PushSample(double sample) noexcept {
        if (decimFactor > 1U) {
            decimAccum += sample;
            if (++decimCount < decimFactor) [[likely]] {
                return false;
            }
            sample = decimAccum * decimInv;
            decimAccum = 0.0;
            decimCount = 0U;
        }

        const float fSample = static_cast<float>(sample);
        if (fSample == 0.0F) {
            if (silentSampleCount < numInputTaps) {
                ++silentSampleCount;
                float* const ringData = ringBuffer.data();
                ringData[ringIndex] = 0.0F;
                ringData[ringIndex + ringBufferSize] = 0.0F;
                ++ringIndex;
                if (ringIndex == ringBufferSize) [[unlikely]] {
                    ringIndex = 0U;
                }
            }
        } else {
            if (!initialized) [[unlikely]] {
                InitializeTables();
            }
            silentSampleCount = 0U;
            float* const ringData = ringBuffer.data();
            ringData[ringIndex] = fSample;
            ringData[ringIndex + ringBufferSize] = fSample;
            ++ringIndex;
            if (ringIndex == ringBufferSize) [[unlikely]] {
                ringIndex = 0U;
            }
        }

        fractionalTime += 1.0;
        if (fractionalTime >= ratio) [[unlikely]] {
            ProduceOutputSample();
            return true;
        }
        return false;
    }

    [[nodiscard]] bool HasOutput() const noexcept {
        return outputCount != 0U;
    }

    double GetOutput() noexcept {
        if (outputCount == 0U) {
            return 0.0;
        }
        const float val = outputBuffer[outputReadIndex];
        outputReadIndex = static_cast<uint8_t>((outputReadIndex + 1U) & (outputBuffer.size() - 1U));
        --outputCount;
        return static_cast<double>(val);
    }

    void Clear() noexcept;

private:
    static constexpr int PHASES = 32;
    static constexpr int FILTER_HALF_TAPS = 11;
    static constexpr int FILTER_TAPS = FILTER_HALF_TAPS * 2;

    void InitializeTables() noexcept;
    void BuildPolyphaseTable();
    void ProduceOutputSample() noexcept;
    double BesselI0(double x);

    double decimAccum = 0.0;
    double decimInv = 1.0;
    double fractionalTime = 0.0;
    double ratio = 1000000.0 / 48000.0;
    double phaseScale = static_cast<double>(PHASES);
    uint32_t decimFactor = 1;
    uint32_t decimCount = 0;
    uint32_t ringBufferSize = 0;
    uint32_t ringIndex = 0;
    uint32_t numInputTaps = 0;
    uint32_t silentSampleCount = 0;
    uint8_t outputReadIndex = 0;
    uint8_t outputWriteIndex = 0;
    uint8_t outputCount = 0;
    bool initialized = false;

    std::vector<float> ringBuffer;
    std::vector<float> firTable;
    std::array<float, 64> outputBuffer{};
    double inputRate = 1000000.0;
    double outputRate = 48000.0;
};

} // namespace Hardware
