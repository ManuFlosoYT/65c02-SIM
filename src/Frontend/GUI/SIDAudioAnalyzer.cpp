#include "Frontend/GUI/SIDAudioAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Frontend/Control/EmulationState.h"
#include "Hardware/Audio/SIDWaveTables.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI {

float SIDAudioAnalyzer::SidFrequencyToHz(uint16_t sidFreq) noexcept {
    return static_cast<float>(
        static_cast<double>(sidFreq) *
        (Hardware::SidConstants::kNativeClockNtscHz / Hardware::SidConstants::kPhaseAccumulatorScale));
}

std::optional<int> SIDAudioAnalyzer::FrequencyToMidiNote(uint16_t sidFreq) noexcept {
    if (sidFreq == 0) {
        return std::nullopt;
    }
    const float freqHz = SidFrequencyToHz(sidFreq);
    if (freqHz < 16.0F) {
        return std::nullopt;
    }
    return static_cast<int>(std::round(69.0F + (12.0F * std::log2(freqHz / 440.0F))));
}

void SIDAudioAnalyzer::SynthesizeVoiceWaveform(const Hardware::SID& sid,
                                               int voiceIndex,
                                               double sidTime,
                                               bool shouldUpdate,
                                               bool phaseTrigger,
                                               std::array<float, WAVE_POINTS>& outPoints) {
    if (!noiseInitialized_) {
        for (size_t v = 0; v < Hardware::SidConstants::kMaxVoices; ++v) {
            for (size_t n = 0; n < WAVE_POINTS; ++n) {
                noiseBuffer_.at(v).at(n) = noiseDist_(randomGenerator_);
            }
        }
        noiseInitialized_ = true;
    }

    const auto& voice = sid.GetVoice(voiceIndex);
    constexpr float speed = 2.0F;
    const float freqScale = 1.0F + (static_cast<float>(voice.frequency) / 4000.0F);
    const auto envLevel = static_cast<float>(voice.env.level) / 255.0F;

    for (size_t nIdx = 0; nIdx < WAVE_POINTS; ++nIdx) {
        const float timeRatio = static_cast<float>(nIdx) / static_cast<float>(WAVE_POINTS - 1);
        const float phaseOffset = phaseTrigger ? 0.0F : static_cast<float>(sidTime * speed * freqScale);
        float phase = (timeRatio * freqScale) - phaseOffset;
        phase -= std::floor(phase);

        float val = 0.0F;
        if (voice.frequency > 0 && envLevel > 0.0F && (voice.control & Hardware::SidConstants::kCtrlTest) == 0) {
            const uint8_t waveControl = (voice.control >> 4) & 0x0F;
            const bool noiseOn = (waveControl & 0x08) != 0;
            const bool pulseOn = (waveControl & 0x04) != 0;
            const bool sawOn = (waveControl & 0x02) != 0;
            const bool triOn = (waveControl & 0x01) != 0;

            if (waveControl == 0) {
                val = 0.0F;
            } else if (noiseOn) {
                if (shouldUpdate) {
                    noiseBuffer_.at(static_cast<size_t>(voiceIndex)).at(nIdx) = noiseDist_(randomGenerator_);
                }
                if (sid.GetModel() == Hardware::SIDModel::MOS6581 && waveControl != 0x08) {
                    val = 0.0F;
                } else {
                    val = noiseBuffer_.at(static_cast<size_t>(voiceIndex)).at(nIdx);
                }
            } else {
                const auto acc = static_cast<uint32_t>(phase * static_cast<float>(Hardware::SidConstants::kPhaseAccumulatorScale)) & 0xFFFFFFU;
                const auto ix = static_cast<uint16_t>(acc >> 12U);
                const uint16_t pulseOutput = (ix >= (voice.pulseWidth & 0xFFFU)) ? 0xFFFU : 0U;
                const uint32_t msb = acc & 0x800000U;
                const uint16_t tri = ((acc ^ (msb != 0 ? 0xFFFFFFU : 0U)) >> 11U) & 0xFFFU;
                const uint16_t saw = ix;
                uint16_t out = 0;

                if (sid.GetModel() == Hardware::SIDModel::MOS6581) {
                    if (waveControl == 0x01) {
                        out = tri;
                    } else if (waveControl == 0x02) {
                        out = saw;
                    } else if (waveControl == 0x04) {
                        out = pulseOutput;
                    } else if (waveControl == 0x03) {
                        out = static_cast<uint16_t>(Hardware::wave6581__ST[ix]) << 4U;
                    } else if (waveControl == 0x05) {
                        out = static_cast<uint16_t>(
                            (static_cast<uint16_t>(Hardware::wave6581_P_T[ix]) << 4U) & pulseOutput);
                    } else if (waveControl == 0x06) {
                        out = static_cast<uint16_t>(
                            (static_cast<uint16_t>(Hardware::wave6581_PS_[ix]) << 4U) & pulseOutput);
                    } else if (waveControl == 0x07) {
                        out = static_cast<uint16_t>(
                            (static_cast<uint16_t>(Hardware::wave6581_PST[ix]) << 4U) & pulseOutput);
                    }
                } else {
                    out = 0xFFFU;
                    if (triOn) {
                        out &= tri;
                    }
                    if (sawOn) {
                        out &= saw;
                    }
                    if (pulseOn) {
                        out &= pulseOutput;
                    }
                }

                val = (static_cast<float>(out) / 2047.5F) - 1.0F;
            }
            val *= envLevel;
        }
        outPoints.at(nIdx) = val;
    }
}

void SIDAudioAnalyzer::ComputeFFT(std::span<std::complex<float>> a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1U;
        for (; (j & bit) != 0; bit >>= 1U) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1U) {
        float ang = -2.0F * std::numbers::pi_v<float> / static_cast<float>(len);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0F, 0.0F);
            for (size_t j = 0; j < (len / 2U); ++j) {
                std::complex<float> u = a[i + j];
                std::complex<float> v = a[i + j + (len / 2U)] * w;
                a[i + j] = u + v;
                a[i + j + (len / 2U)] = u - v;
                w *= wlen;
            }
        }
    }
}

void SIDAudioAnalyzer::ComputeVoiceShares(const Hardware::SID& sid,
                                          std::array<std::array<float, 3>, NUM_BANDS>& voiceShares) {
    std::array<std::array<float, 3>, NUM_BANDS> energy{};
    for (int v = 0; v < 3; ++v) {
        if (sid.IsVoiceMuted(v)) {
            continue;
        }
        if ((sid.IsVoiceSolo(0) || sid.IsVoiceSolo(1) || sid.IsVoiceSolo(2)) && !sid.IsVoiceSolo(v)) {
            continue;
        }
        const auto& voice = sid.GetVoice(v);
        if (voice.frequency == 0 || voice.env.level == 0 || (voice.control & Hardware::SidConstants::kCtrlTest) != 0) {
            continue;
        }
        const uint8_t waveControl = (voice.control >> 4) & 0x0F;
        if (waveControl == 0) {
            continue;
        }

        const float envLevel = static_cast<float>(voice.env.level) / 255.0F;
        if ((waveControl & 0x08) != 0) {
            for (size_t i = 0; i < NUM_BANDS; ++i) {
                energy.at(i).at(static_cast<size_t>(v)) += envLevel * 0.35F;
            }
            continue;
        }

        const float freqHz = SidFrequencyToHz(voice.frequency);
        if (freqHz < 16.0F) {
            continue;
        }

        constexpr float binHz = static_cast<float>(Control::kDefaultSidSampleRate) / 128.0F;
        const float pulseDuty = std::clamp(static_cast<float>(voice.pulseWidth & 0x0FFF) / 4095.0F, 0.05F, 0.95F);
        const int maxHarmonic = std::min(64, static_cast<int>(16000.0F / freqHz));

        for (int k = 1; k <= maxHarmonic; ++k) {
            const float kF = static_cast<float>(k);
            const float hFreq = freqHz * kF;
            float hAmp = 0.0F;
            if ((waveControl & 0x01) != 0 && (k % 2 != 0)) {
                hAmp = std::max(hAmp, 1.0F / (kF * kF));
            }
            if ((waveControl & 0x02) != 0) {
                hAmp = std::max(hAmp, 1.0F / kF);
            }
            if ((waveControl & 0x04) != 0) {
                hAmp = std::max(hAmp, std::abs(std::sin(kF * std::numbers::pi_v<float> * pulseDuty)) / kF);
            }
            if (hAmp <= 0.0F) {
                continue;
            }

            const float binIdx = (hFreq / binHz) - 1.0F;
            if (binIdx >= -0.5F && binIdx < 32.5F) {
                const int b0 = static_cast<int>(std::floor(binIdx));
                const int b1 = b0 + 1;
                const float frac = binIdx - static_cast<float>(b0);
                const float totalEnergy = envLevel * hAmp;
                if (b0 >= 0 && b0 < static_cast<int>(NUM_BANDS)) {
                    energy.at(static_cast<size_t>(b0)).at(static_cast<size_t>(v)) += totalEnergy * (1.0F - frac);
                }
                if (b1 >= 0 && b1 < static_cast<int>(NUM_BANDS)) {
                    energy.at(static_cast<size_t>(b1)).at(static_cast<size_t>(v)) += totalEnergy * frac;
                }
            }
        }
    }

    for (size_t i = 0; i < NUM_BANDS; ++i) {
        const float sum = energy.at(i).at(0) + energy.at(i).at(1) + energy.at(i).at(2);
        if (sum > 1e-4F) {
            voiceShares.at(i).at(0) = energy.at(i).at(0) / sum;
            voiceShares.at(i).at(1) = energy.at(i).at(1) / sum;
            voiceShares.at(i).at(2) = energy.at(i).at(2) / sum;
        } else {
            voiceShares.at(i) = {1.0F / 3.0F, 1.0F / 3.0F, 1.0F / 3.0F};
        }
    }
}

void SIDAudioAnalyzer::ProcessFFT(const Hardware::SID& sid,
                                  std::array<float, NUM_BANDS>& spectrumOut,
                                  std::array<std::array<float, 3>, NUM_BANDS>& voiceSharesOut,
                                  bool should_update) {
    if (!should_update) {
        for (size_t i = 0; i < NUM_BANDS; ++i) {
            smoothedSpectrum.at(i) *= 0.88F;
            if (smoothedSpectrum.at(i) < 0.005F) {
                smoothedSpectrum.at(i) = 0.0F;
            }
            spectrumOut.at(i) = smoothedSpectrum.at(i);
        }
        return;
    }

    constexpr size_t FFT_SIZE = 128;
    std::array<float, FFT_SIZE> samples{};
    sid.GetAudioSnapshot(samples);

    static const std::array<float, FFT_SIZE> hannWindow = []() {
        std::array<float, FFT_SIZE> w{};
        for (size_t i = 0; i < FFT_SIZE; ++i) {
            w.at(i) = 0.5F * (1.0F - std::cos(2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                                              static_cast<float>(FFT_SIZE - 1U)));
        }
        return w;
    }();

    std::array<std::complex<float>, FFT_SIZE> fftData{};
    for (size_t i = 0; i < FFT_SIZE; ++i) {
        fftData.at(i) = std::complex<float>(samples.at(i) * hannWindow.at(i), 0.0F);
    }
    ComputeFFT(fftData);

    for (size_t i = 0; i < NUM_BANDS; ++i) {
        float rawMag = (std::abs(fftData.at(i + 1)) / (static_cast<float>(FFT_SIZE) * 0.25F));
        float db = (rawMag > 1e-4F) ? (20.0F * std::log10(rawMag)) : -60.0F;
        float norm = std::clamp((db + 60.0F) / 60.0F, 0.0F, 1.0F);
        smoothedSpectrum.at(i) = std::clamp(std::max(norm, smoothedSpectrum.at(i) * 0.82F), 0.0F, 1.0F);
        spectrumOut.at(i) = smoothedSpectrum.at(i);
    }
    ComputeVoiceShares(sid, voiceSharesOut);
}

void SIDAudioAnalyzer::UpdatePeakHold(const std::array<float, NUM_BANDS>& spectrum,
                                      std::array<float, NUM_BANDS>& peakHold,
                                      std::array<float, NUM_BANDS>& peakTimers,
                                      float dt) {
    for (size_t i = 0; i < NUM_BANDS; ++i) {
        float val = spectrum.at(i);
        if (val >= peakHold.at(i)) {
            peakHold.at(i) = val;
            peakTimers.at(i) = 0.35F;
        } else if (peakTimers.at(i) > 0.0F) {
            peakTimers.at(i) -= dt;
        } else {
            peakHold.at(i) = std::max(val, peakHold.at(i) - (0.65F * dt));
        }
    }
}

SIDAudioAnalyzer::FilterResponse SIDAudioAnalyzer::ComputeFilterResponse(uint16_t fc,
                                                                         uint8_t res,
                                                                         Hardware::SIDModel model,
                                                                         bool modeLP,
                                                                         bool modeBP,
                                                                         bool modeHP) {
    FilterResponse resp;
    const double fcScaled = static_cast<double>(fc) / 2047.0;
    double cutoffHz = (model == Hardware::SIDModel::MOS6581) ? (30.0 + (12000.0 * fcScaled * fcScaled * fcScaled))
                                                            : (30.0 + (fcScaled * 12000.0));
    cutoffHz = std::clamp(cutoffHz, 1.0, 24000.0);

    double filterQ = (model == Hardware::SIDModel::MOS6581)
                         ? (1.5 - ((static_cast<double>(res) / 15.0) * (1.0 - (fcScaled * fcScaled * 0.85))))
                         : (2.0 - (1.8 * (static_cast<double>(res) / 15.0)));
    filterQ = std::max(0.1, filterQ);

    resp.cutoffHz = cutoffHz;
    resp.filterQ = filterQ;

    const double omega0 = 2.0 * std::numbers::pi * cutoffHz;
    const double omega0_sq = omega0 * omega0;

    struct FilterFreqPoint {
        double omega = 0.0;
        double omegaSq = 0.0;
    };
    static const std::array<FilterFreqPoint, FILTER_POINTS> freqTable = []() {
        std::array<FilterFreqPoint, FILTER_POINTS> tbl{};
        for (size_t i = 0; i < FILTER_POINTS; ++i) {
            const double t = static_cast<double>(i) / 99.0;
            const double f = 20.0 * std::pow(1000.0, t);
            const double omega = 2.0 * std::numbers::pi * f;
            tbl.at(i) = {.omega = omega, .omegaSq = omega * omega};
        }
        return tbl;
    }();

    for (size_t i = 0; i < FILTER_POINTS; ++i) {
        const double omega = freqTable.at(i).omega;
        const double omega_sq = freqTable.at(i).omegaSq;
        const double termD = (omega0 * omega) / filterQ;
        const double denomDiff = omega0_sq - omega_sq;
        const double denom = std::max(1e-9, std::sqrt((denomDiff * denomDiff) + (termD * termD)));

        const double nReal = (modeLP ? omega0_sq : 0.0) - (modeHP ? omega_sq : 0.0);
        const double nImag = modeBP ? termD : 0.0;
        const double num = std::sqrt((nReal * nReal) + (nImag * nImag));
        const double h = (modeLP || modeBP || modeHP) ? (num / denom) : 0.0;
        const double dB = std::clamp(20.0 * std::log10(h + 1e-4), -24.0, 18.0);
        resp.yNorms.at(i) = static_cast<float>((18.0 - dB) / 42.0);
    }

    return resp;
}

}  // namespace GUI
