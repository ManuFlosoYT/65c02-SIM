#include "Hardware/Audio/SID.h"
#include "Hardware/Audio/SIDFilter.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <sstream>
#include <vector>

using namespace Hardware;

TEST(SIDMuteSoloTest, DefaultStateIsActive) {
    SID sid;
    for (int i = 0; i < SID::MAX_SID_VOICES; ++i) {
        EXPECT_FALSE(sid.IsVoiceMuted(i));
        EXPECT_FALSE(sid.IsVoiceSolo(i));
    }
}

TEST(SIDMuteSoloTest, SetGetMuteAndSolo) {
    SID sid;

    sid.SetVoiceMute(0, true);
    EXPECT_TRUE(sid.IsVoiceMuted(0));
    EXPECT_FALSE(sid.IsVoiceMuted(1));
    EXPECT_FALSE(sid.IsVoiceMuted(2));

    sid.SetVoiceMute(0, false);
    EXPECT_FALSE(sid.IsVoiceMuted(0));

    sid.SetVoiceSolo(1, true);
    EXPECT_FALSE(sid.IsVoiceSolo(0));
    EXPECT_TRUE(sid.IsVoiceSolo(1));
    EXPECT_FALSE(sid.IsVoiceSolo(2));

    sid.SetVoiceSolo(1, false);
    EXPECT_FALSE(sid.IsVoiceSolo(1));

    sid.SetVoiceMute(-1, true);
    sid.SetVoiceMute(5, true);
    sid.SetVoiceSolo(-1, true);
    sid.SetVoiceSolo(5, true);
    EXPECT_FALSE(sid.IsVoiceMuted(-1));
    EXPECT_FALSE(sid.IsVoiceMuted(5));
    EXPECT_FALSE(sid.IsVoiceSolo(-1));
    EXPECT_FALSE(sid.IsVoiceSolo(5));
}

TEST(SIDMuteSoloTest, AudioSnapshotBuffer) {
    SID sid;
    std::array<float, 64> buffer{};
    buffer.fill(123.0F);

    sid.GetAudioSnapshot(buffer);
    for (float sample : buffer) {
        EXPECT_EQ(sample, 0.0F);
    }
}

TEST(SIDTrackerTest, CaptureWritesAndFrames) {
    SID sid;

    EXPECT_EQ(sid.GetRegister(0), 0);
    EXPECT_EQ(sid.GetRegisters().at(0), 0);

    sid.Write(0x00, 0x42);
    EXPECT_EQ(sid.GetRegister(0x00), 0x42);
    EXPECT_EQ(sid.GetRegisters().at(0x00), 0x42);

    std::vector<SIDTrackerFrame> log;
    sid.GetTrackerLog(log);
    ASSERT_EQ(log.size(), 1U);
    EXPECT_EQ(log[0].registers.at(0), 0x42);
    EXPECT_EQ(log[0].writeMask, 1U << 0);
    EXPECT_EQ(log[0].frameNumber, 0U);

    sid.ClearTrackerLog();
    sid.GetTrackerLog(log);
    EXPECT_TRUE(log.empty());

    sid.SetEmulationPaused(false);
    sid.Write(0x01, 0x10);
    sid.Write(0x04, 0x11);

    sid.Clock(20000);
    sid.GetTrackerLog(log);
    ASSERT_FALSE(log.empty());
    EXPECT_EQ(log[0].registers.at(0x01), 0x10);
    EXPECT_EQ(log[0].registers.at(0x04), 0x11);
    EXPECT_NE(log[0].writeMask & (1U << 0x01), 0U);
    EXPECT_NE(log[0].writeMask & (1U << 0x04), 0U);

    sid.SetEmulationPaused(true);
    for (int i = 0; i < 600; ++i) {
        sid.Write(0x00, static_cast<uint8_t>(i & 0xFF));
    }
    sid.GetTrackerLog(log);
    EXPECT_EQ(log.size(), 512U);

    sid.Reset();
    sid.GetTrackerLog(log);
    EXPECT_TRUE(log.empty());
    EXPECT_EQ(sid.GetRegister(0x01), 0);
}

TEST(SIDDelayBugTest, DetectsRapidRetriggerWithoutHardRestart) {
    SID sid;
    sid.Write(0x00, 0x10);
    sid.Write(0x01, 0x10);
    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(100);

    sid.Write(0x04, 0x10);
    sid.Clock(500);

    sid.Write(0x04, 0x11);
    sid.Clock(1);

    EXPECT_GT(sid.GetVoice(0).GetADSRDelayBugClock(), 0U);
}

TEST(SIDDelayBugTest, AllowsHardRestartWithZeroADSR) {
    SID sid;
    sid.Write(0x00, 0x10);
    sid.Write(0x01, 0x10);
    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(100);

    sid.Write(0x04, 0x10);
    sid.Clock(100);

    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0x00);
    sid.Clock(10);

    sid.Write(0x05, 0xF0);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(1);

    EXPECT_EQ(sid.GetVoice(0).GetADSRDelayBugClock(), 0U);
}

TEST(SIDDelayBugTest, AllowsHardRestartFastAttack) {
    SID sid;
    sid.Write(0x00, 0x10);
    sid.Write(0x01, 0x10);
    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(100);

    sid.Write(0x04, 0x10);
    sid.Clock(100);

    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0x00);
    sid.Clock(10);

    sid.Write(0x05, 0x00);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(1);

    EXPECT_EQ(sid.GetVoice(0).GetADSRDelayBugClock(), 0U);
}

TEST(SIDDelayBugTest, AllowsRetriggerAfterTwoFrames) {
    SID sid;
    sid.Write(0x00, 0x10);
    sid.Write(0x01, 0x10);
    sid.Write(0x05, 0xF0);
    sid.Write(0x06, 0xF0);
    sid.Write(0x04, 0x11);
    sid.Clock(100);

    sid.Write(0x04, 0x10);
    sid.Clock(40000);

    sid.Write(0x04, 0x11);
    sid.Clock(1);

    EXPECT_EQ(sid.GetVoice(0).GetADSRDelayBugClock(), 0U);
}

TEST(SIDFilterTest, FastTanhAccuracyAcrossRange) {
    constexpr int kSamples = 1001;
    for (int i = 0; i < kSamples; ++i) {
        const float x = -4.5F + (9.0F * static_cast<float>(i) / static_cast<float>(kSamples - 1));
        EXPECT_NEAR(FastTanh(x), std::tanh(x), 1e-5F) << "x=" << x;
    }
    EXPECT_FLOAT_EQ(FastTanh(10.0F), FastTanh(TANH_MAX));
    EXPECT_FLOAT_EQ(FastTanh(-10.0F), FastTanh(-TANH_MAX));
}

TEST(SIDFilterTest, MOS6581SilenceWithVolumeHasNoDcBlockerClick) {
    SIDFilter filter;
    filter.Reset();
    filter.UpdateVolumeAndMode(0x0F, SIDModel::MOS6581);

    double lastOut = 0.0;
    for (int i = 0; i < 200'000; ++i) {
        lastOut = filter.Process<SIDModel::MOS6581>(0.0F, 0.0F, true);
    }
    EXPECT_DOUBLE_EQ(filter.dcBlockerPrevIn, static_cast<double>(filter.dcOffset6581));
    EXPECT_NEAR(lastOut, 0.0, 1e-3);

    const double nextOut = filter.Process<SIDModel::MOS6581>(0.0F, 0.0F, true);
    EXPECT_NEAR(nextOut - lastOut, 0.0, 1e-5);
    EXPECT_DOUBLE_EQ(filter.dcBlockerPrevIn, static_cast<double>(filter.dcOffset6581));

    SID sid;
    sid.SetModel(SIDModel::MOS6581);
    sid.EnableSound(true);
    sid.SetEmulationPaused(false);
    sid.Write(0x18, 0x0F);
    sid.Clock(200'000);
    EXPECT_TRUE(sid.GetVoice(0).env.level == 0U);
}

TEST(SIDFilterTest, ClockBatchEquivalence) {
    auto setupSid = [](SID& s) {
        s.SetModel(SIDModel::MOS8580);
        s.EnableSound(true);
        s.SetEmulationPaused(false);
        s.Write(0x00, 0x34);
        s.Write(0x01, 0x12);
        s.Write(0x02, 0x00);
        s.Write(0x03, 0x08);
        s.Write(0x05, 0x02);
        s.Write(0x06, 0xA4);
        s.Write(0x18, 0x0F);
        s.Write(0x04, 0x41);
    };

    SID singleSid;
    SID batchSid;
    setupSid(singleSid);
    setupSid(batchSid);

    for (int i = 0; i < 500; ++i) {
        singleSid.Clock();
    }
    batchSid.Clock(500U);

    EXPECT_EQ(batchSid.GetVoice(0).accumulator, singleSid.GetVoice(0).accumulator);
    EXPECT_EQ(batchSid.GetVoice(0).env.level, singleSid.GetVoice(0).env.level);
    EXPECT_EQ(batchSid.GetVoice(0).oscOutput, singleSid.GetVoice(0).oscOutput);
    EXPECT_EQ(batchSid.Read(0x1B), singleSid.Read(0x1B));
    EXPECT_EQ(batchSid.Read(0x1C), singleSid.Read(0x1C));

    std::ostringstream singleState(std::ios::binary);
    std::ostringstream batchState(std::ios::binary);
    ASSERT_TRUE(singleSid.SaveState(singleState));
    ASSERT_TRUE(batchSid.SaveState(batchState));
    EXPECT_EQ(batchState.str(), singleState.str());
}


