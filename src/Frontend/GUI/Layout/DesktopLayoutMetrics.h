#pragma once

#include <algorithm>

#include "Frontend/FrontendConstants.h"

namespace GUI {

struct DesktopLayoutGeometry {
    float uiScale = 1.0F;
    float topSectionHeight = 0.0F;
    float controlHeight = 0.0F;
    float lcdHeight = 0.0F;
    float bottomHeight = 0.0F;
    float leftColWidth = 0.0F;
    float sidWidth = 0.0F;
    float leftHalfWidth = 0.0F;
};

[[nodiscard]] constexpr DesktopLayoutGeometry ComputeDesktopLayoutGeometry(float workW, float workH) noexcept {
    if (workW <= 0.0F || workH <= 0.0F) {
        return DesktopLayoutGeometry{};
    }

    const float scaleX = workW / Frontend::kDesktopReferenceWidth;
    const float scaleY = workH / Frontend::kDesktopReferenceHeight;
    const float uiScale =
        std::clamp(std::min(scaleX, scaleY), Frontend::kDesktopMinUiScale, Frontend::kDesktopMaxUiScale);

    const float idealTopHeight = Frontend::kDesktopReferenceHeight * Frontend::kTopSectionRatio * uiScale;
    const float topSectionHeight = std::min(idealTopHeight, workH * Frontend::kDesktopMaxTopSectionRatio);
    constexpr float lcdShareOfTop = Frontend::kDesktopLcdHeightRatio / Frontend::kTopSectionRatio;
    const float lcdHeight = topSectionHeight * lcdShareOfTop;
    const float controlHeight = std::max(1.0F, topSectionHeight - lcdHeight);
    const float bottomHeight = std::max(1.0F, workH - topSectionHeight);
    const float leftColWidth = workW * Frontend::kLeftColumnRatio;
    const float sidWidth = std::max(1.0F, workW - leftColWidth);
    const float leftHalfWidth = workW * 0.5F;

    return DesktopLayoutGeometry{
        .uiScale = uiScale,
        .topSectionHeight = topSectionHeight,
        .controlHeight = controlHeight,
        .lcdHeight = lcdHeight,
        .bottomHeight = bottomHeight,
        .leftColWidth = leftColWidth,
        .sidWidth = sidWidth,
        .leftHalfWidth = leftHalfWidth,
    };
}

}  // namespace GUI
