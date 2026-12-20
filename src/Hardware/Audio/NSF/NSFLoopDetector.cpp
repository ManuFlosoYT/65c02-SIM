#include "Hardware/Audio/NSF/NSFLoopDetector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace Hardware::NSF {

NSFLoopDetector::NSFLoopDetector(double fps, uint32_t maxFrames)
    : silenceLimitFrames_(static_cast<uint32_t>(std::ceil(2.5 * fps))),
      haltLimitFrames_(static_cast<uint32_t>(std::ceil(3.0 * fps))),
      minLoopFrames_(static_cast<uint32_t>(std::ceil(8.0 * fps))),
      twoSecFrames_(static_cast<uint32_t>(std::ceil(2.0 * fps))),
      fifteenSecFrames_(static_cast<uint32_t>(std::ceil(15.0 * fps))),
      twentySecFrames_(static_cast<uint32_t>(std::ceil(20.0 * fps))),
      twentyFiveSecFrames_(static_cast<uint32_t>(std::ceil(25.0 * fps))) {
    const uint32_t reserveFrames = std::min<uint32_t>(maxFrames, 18000U);
    denseStates_.reserve(reserveFrames);
    pitchKeys_.reserve(reserveFrames);
}

bool NSFLoopDetector::IsFrameActive(const std::array<NSFChannelFrameState, 4>& ch) {
    return ch[0].volume > 0U || ch[1].volume > 0U || ch[2].volume > 0U || ch[3].volume > 0U;
}

bool NSFLoopDetector::ChannelStatesDifferIgnoringRetrigger(const std::array<NSFChannelFrameState, 4>& a,
                                                           const std::array<NSFChannelFrameState, 4>& b) {
    for (size_t i = 0; i < 4U; ++i) {
        if (a[i].volume != b[i].volume || a[i].period != b[i].period || a[i].duty != b[i].duty) {
            return true;
        }
    }
    return false;
}

bool NSFLoopDetector::HasAnyRetrigger(const std::array<NSFChannelFrameState, 4>& ch) {
    return ch[0].retrigger || ch[1].retrigger || ch[2].retrigger || ch[3].retrigger;
}

uint64_t NSFLoopDetector::ComputePitchDutyKey(const std::array<NSFChannelFrameState, 4>& ch) {
    uint64_t key = 0ULL;
    for (size_t i = 0; i < 4U; ++i) {
        uint64_t part = 0ULL;
        if (ch[i].volume > 0U) {
            part = 0x8000ULL | (static_cast<uint64_t>(ch[i].duty & 0x03U) << 11U) |
                   static_cast<uint64_t>(ch[i].period & 0x07FFU);
        }
        key |= (part << (i * 16U));
    }
    return key;
}

bool NSFLoopDetector::FramesMatchForLoop(const std::array<NSFChannelFrameState, 4>& a,
                                         const std::array<NSFChannelFrameState, 4>& b) {
    for (size_t i = 0; i < 4U; ++i) {
        const bool aActive = a[i].volume > 0U;
        const bool bActive = b[i].volume > 0U;
        if (aActive != bActive) {
            return false;
        }
        if (!aActive) {
            continue;
        }
        if (a[i].duty != b[i].duty) {
            return false;
        }
        const int periodDiff = std::abs(static_cast<int>(a[i].period) - static_cast<int>(b[i].period));
        if ((i < 3U && periodDiff > 1) || (i == 3U && periodDiff > 0)) {
            return false;
        }
        if (std::abs(static_cast<int>(a[i].volume) - static_cast<int>(b[i].volume)) > 3) {
            return false;
        }
    }
    return true;
}

LoopStopDecision NSFLoopDetector::RecordFrame(uint32_t frame,
                                              const std::array<NSFChannelFrameState, 4>& currentChannels,
                                              bool wroteAnyRegisterThisFrame) {
    LoopStopDecision decision;
    denseStates_.push_back(currentChannels);
    pitchKeys_.push_back(ComputePitchDutyKey(currentChannels));

    const bool active = IsFrameActive(currentChannels);
    if (active) {
        if (firstActiveFrame_ < 0) {
            firstActiveFrame_ = static_cast<int32_t>(frame);
        }
        lastActiveFrame_ = frame;
    }
    if (wroteAnyRegisterThisFrame) {
        lastApuWriteFrame_ = frame;
    }

    if (firstActiveFrame_ >= 0) {
        if (frame > lastActiveFrame_ && (frame - lastActiveFrame_) >= silenceLimitFrames_) {
            decision.shouldStop = true;
            decision.stopReason = "silence";
            decision.effectiveTotalFrames = std::min<uint32_t>(frame + 1U, lastActiveFrame_ + 6U);
            return decision;
        }
        if (frame > lastApuWriteFrame_ && (frame - lastApuWriteFrame_) >= haltLimitFrames_) {
            decision.shouldStop = true;
            decision.stopReason = "halt";
            decision.effectiveTotalFrames =
                std::min<uint32_t>(frame + 1U, std::max(lastActiveFrame_, lastApuWriteFrame_) + 6U);
            return decision;
        }
    }

    constexpr uint32_t kHashWindow = 16U;
    if (firstActiveFrame_ >= 0 && frame >= static_cast<uint32_t>(firstActiveFrame_) + kHashWindow) {
        uint64_t hash = 14695981039346656037ULL;
        uint32_t nonSilentCount = 0U;
        for (uint32_t k = frame + 1U - kHashWindow; k <= frame; ++k) {
            hash ^= pitchKeys_[k];
            hash *= 1099511628211ULL;
            if (pitchKeys_[k] != 0ULL) {
                ++nonSilentCount;
            }
        }

        if (nonSilentCount >= (kHashWindow / 2U)) {
            auto& bucket = windowIndexMap_[hash];
            for (uint32_t prevFrame : bucket) {
                const uint32_t period = frame - prevFrame;
                if (period < minLoopFrames_) {
                    continue;
                }
                // Short periods (< 20s) require period + 2s lookahead so 2x tandem repeats (A, A, B) never false-trigger
                const uint32_t lookahead =
                    (period < twentySecFrames_)
                        ? (period + twoSecFrames_)
                        : std::clamp<uint32_t>(period / 2U, fifteenSecFrames_, twentyFiveSecFrames_);

                if (frame < static_cast<uint32_t>(firstActiveFrame_) + period + lookahead) {
                    continue;
                }

                const uint32_t checkStart = frame - lookahead + 1U;
                uint32_t matchedFrames = 0U;
                for (uint32_t idx = checkStart; idx <= frame; ++idx) {
                    if (FramesMatchForLoop(denseStates_[idx], denseStates_[idx - period])) {
                        ++matchedFrames;
                    }
                }
                if (matchedFrames * 100U < lookahead * 92U) {
                    continue;
                }

                uint32_t loopEnd = checkStart;
                const uint32_t minLoopEnd = static_cast<uint32_t>(firstActiveFrame_) + period;
                while (loopEnd > minLoopEnd) {
                    if (FramesMatchForLoop(denseStates_[loopEnd - 1U], denseStates_[loopEnd - 1U - period])) {
                        --loopEnd;
                    } else {
                        break;
                    }
                }
                const uint32_t loopStart = loopEnd - period;

                uint32_t activeInLoop = 0U;
                for (uint32_t idx = loopStart; idx < loopEnd; ++idx) {
                    if (pitchKeys_[idx] != 0ULL) {
                        ++activeInLoop;
                    }
                }
                if (activeInLoop * 4U < period) {
                    continue;
                }

                decision.shouldStop = true;
                decision.stopReason = "loop";
                decision.loopStartFrame = static_cast<int32_t>(loopStart);
                decision.loopEndFrame = static_cast<int32_t>(loopEnd);
                decision.effectiveTotalFrames = loopEnd;
                return decision;
            }
            if (bucket.size() < 24U) {
                bucket.push_back(frame);
            }
        }
    }

    return decision;
}

}  // namespace Hardware::NSF
