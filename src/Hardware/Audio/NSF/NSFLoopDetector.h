#pragma once

#include "Hardware/Audio/NSFRunner.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Hardware::NSF {

struct LoopStopDecision {
    bool shouldStop = false;
    std::string stopReason;
    uint32_t effectiveTotalFrames = 0U;
    int32_t loopStartFrame = -1;
    int32_t loopEndFrame = -1;
};

class NSFLoopDetector {
public:
    explicit NSFLoopDetector(double fps, uint32_t maxFrames);

    [[nodiscard]] LoopStopDecision RecordFrame(uint32_t frame,
                                                 const std::array<NSFChannelFrameState, 4>& currentChannels,
                                                 bool wroteAnyRegisterThisFrame);

    [[nodiscard]] static bool IsFrameActive(const std::array<NSFChannelFrameState, 4>& ch);
    [[nodiscard]] static bool ChannelStatesDifferIgnoringRetrigger(const std::array<NSFChannelFrameState, 4>& a,
                                                                   const std::array<NSFChannelFrameState, 4>& b);
    [[nodiscard]] static bool HasAnyRetrigger(const std::array<NSFChannelFrameState, 4>& ch);
    [[nodiscard]] static uint64_t ComputePitchDutyKey(const std::array<NSFChannelFrameState, 4>& ch);
    [[nodiscard]] static bool FramesMatchForLoop(const std::array<NSFChannelFrameState, 4>& a,
                                                 const std::array<NSFChannelFrameState, 4>& b);

private:
    struct CompactChannelState {
        uint16_t period = 0;
        uint8_t volume = 0;
        uint8_t duty = 0;
    };
    using CompactFrameState = std::array<CompactChannelState, 4>;
    static_assert(sizeof(CompactFrameState) == 16U);

    static constexpr uint32_t kEmptySlot = 0xFFFFFFFFU;
    struct HashSlot {
        uint64_t hash = 0U;
        uint32_t headFrame = kEmptySlot;
        uint32_t tailFrame = kEmptySlot;
        uint32_t count = 0U;
    };

    void GrowHashTable();

    uint32_t silenceLimitFrames_ = 0U;
    uint32_t haltLimitFrames_ = 0U;
    uint32_t minLoopFrames_ = 0U;
    uint32_t twoSecFrames_ = 0U;
    uint32_t fifteenSecFrames_ = 0U;
    uint32_t twentySecFrames_ = 0U;
    uint32_t twentyFiveSecFrames_ = 0U;
    int32_t firstActiveFrame_ = -1;
    uint32_t lastActiveFrame_ = 0U;
    uint32_t lastApuWriteFrame_ = 0U;
    size_t usedSlots_ = 0U;
    std::vector<CompactFrameState> denseStates_;
    std::vector<uint64_t> pitchKeys_;
    std::vector<uint32_t> nextFrame_;
    std::vector<HashSlot> hashTable_;
};

}  // namespace Hardware::NSF
