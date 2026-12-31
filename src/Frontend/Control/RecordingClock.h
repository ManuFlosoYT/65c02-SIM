#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>

#include "Frontend/FrontendConstants.h"

namespace Control {

class RecordingClock {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Duration = Clock::duration;

    void Reset(TimePoint now = Clock::now()) noexcept {
        startTime_ = now;
        totalPausedDuration_ = Duration::zero();
        lastPauseStart_ = TimePoint{};
        wasPaused_ = false;
        lastPts_ = -1;
    }

    [[nodiscard]] bool TryNextPts(bool paused, int64_t& outPts, TimePoint now = Clock::now()) noexcept {
        if (paused) {
            if (!wasPaused_) {
                lastPauseStart_ = now;
                wasPaused_ = true;
            }
            return false;
        }
        if (wasPaused_) {
            totalPausedDuration_ += (now - lastPauseStart_);
            wasPaused_ = false;
        }
        const auto elapsed = now - startTime_ - totalPausedDuration_;
        const auto targetPts =
            static_cast<int64_t>(std::round(std::chrono::duration<double>(elapsed).count() * Frontend::kRecordingFpsD));
        if (targetPts <= lastPts_) {
            return false;
        }
        outPts = targetPts;
        return true;
    }

    void CommitPts(int64_t pts) noexcept { lastPts_ = pts; }

private:
    TimePoint startTime_{};
    Duration totalPausedDuration_{0};
    TimePoint lastPauseStart_{};
    bool wasPaused_ = false;
    int64_t lastPts_ = -1;
};

}  // namespace Control
