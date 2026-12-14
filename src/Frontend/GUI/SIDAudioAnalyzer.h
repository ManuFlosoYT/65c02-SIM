#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

#include "Hardware/Audio/SID.h"

namespace GUI {

class SIDAudioAnalyzer {
public:
    static constexpr size_t NUM_BANDS = 32;
    static constexpr size_t FILTER_POINTS = 100;
    static constexpr size_t WAVE_POINTS = 80;

    struct FilterResponse {
        double cutoffHz = 0.0;
        double filterQ = 0.0;
        std::array<float, FILTER_POINTS> yNorms{};
    };

    SIDAudioAnalyzer() = default;

    void ProcessFFT(const Hardware::SID& sid,
                    std::array<float, NUM_BANDS>& spectrumOut,
                    std::array<std::array<float, 3>, NUM_BANDS>& voiceSharesOut,
                    bool should_update);

    void SynthesizeVoiceWaveform(const Hardware::SID& sid,
                                 int voiceIndex,
                                 double sidTime,
                                 bool shouldUpdate,
                                 bool phaseTrigger,
                                 std::array<float, WAVE_POINTS>& outPoints);

    [[nodiscard]] static float SidFrequencyToHz(uint16_t sidFreq) noexcept;
    [[nodiscard]] static std::optional<int> FrequencyToMidiNote(uint16_t sidFreq) noexcept;

    static void ComputeFFT(std::span<std::complex<float>> a);

    static void ComputeVoiceShares(const Hardware::SID& sid,
                                   std::array<std::array<float, 3>, NUM_BANDS>& voiceShares);

    static void UpdatePeakHold(const std::array<float, NUM_BANDS>& spectrum,
                               std::array<float, NUM_BANDS>& peakHold,
                               std::array<float, NUM_BANDS>& peakTimers,
                               float dt);

    static FilterResponse ComputeFilterResponse(uint16_t fc, uint8_t res, Hardware::SIDModel model,
                                                bool modeLP, bool modeBP, bool modeHP);

private:
    std::array<float, NUM_BANDS> smoothedSpectrum{};
    std::array<std::array<float, WAVE_POINTS>, 3> noiseBuffer_{};
    bool noiseInitialized_ = false;
    std::mt19937 randomGenerator_{std::random_device{}()};
    std::uniform_real_distribution<float> noiseDist_{-1.0F, 1.0F};
};

}  // namespace GUI
