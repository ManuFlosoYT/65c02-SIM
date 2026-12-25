#include "Hardware/Audio/SIDResampler.h"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

using namespace Hardware;

TEST(SIDResamplerTest, ProducesExpectedOutputRate) {
    SIDResampler resampler(1'000'000.0, 48'000.0);
    constexpr int inputSamples = 1'000'000;
    int outputSamples = 0;

    for (int i = 0; i < inputSamples; ++i) {
        resampler.PushSample(0.25);
        while (resampler.HasOutput()) {
            EXPECT_TRUE(std::isfinite(resampler.GetOutput()));
            ++outputSamples;
        }
    }

    EXPECT_NEAR(outputSamples, 48'000, 1);
}

TEST(SIDResamplerTest, ClearDropsPendingOutput) {
    SIDResampler resampler(1'000'000.0, 48'000.0);

    for (int i = 0; i < 1'000'000 / 48; ++i) {
        resampler.PushSample(1.0);
    }

    resampler.Clear();

    EXPECT_FALSE(resampler.HasOutput());
}

TEST(SIDResamplerTest, CoversFullPhaseRangeAndReturnsOutputFlag) {
    SIDResampler resampler(1'000'000.0, 44'100.0);
    constexpr int kInputSamples = 20'000;
    int emitted = 0;
    double minSettled = 10.0;
    double maxSettled = -10.0;

    for (int i = 0; i < kInputSamples; ++i) {
        const double input = 0.5;
        const bool produced = resampler.PushSample(input);
        EXPECT_EQ(produced, resampler.HasOutput());
        if (produced) {
            const double out = resampler.GetOutput();
            EXPECT_FALSE(resampler.HasOutput());
            EXPECT_TRUE(std::isfinite(out));
            ++emitted;
            if (emitted > 64) {
                EXPECT_NEAR(out, 0.5, 5e-3);
                minSettled = std::min(minSettled, out);
                maxSettled = std::max(maxSettled, out);
            }
        }
    }

    EXPECT_GT(emitted, 500);
    EXPECT_GT(minSettled, 0.49);
    EXPECT_LT(maxSettled, 0.51);

    // Non-constant signal across fractional phases must produce non-zero, varying outputs
    resampler.Clear();
    int nonZero = 0;
    double prev = 0.0;
    int changes = 0;
    for (int i = 0; i < 4'000; ++i) {
        const double sample = std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 200.0);
        if (resampler.PushSample(sample)) {
            const double out = resampler.GetOutput();
            if (std::abs(out) > 1e-3) {
                ++nonZero;
            }
            if (std::abs(out - prev) > 1e-4) {
                ++changes;
            }
            prev = out;
        }
    }
    EXPECT_GT(nonZero, 100);
    EXPECT_GT(changes, 100);
}
