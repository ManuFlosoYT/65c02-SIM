#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <string>

#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/Layout/DesktopLayoutMetrics.h"

namespace {

struct ViewportSize {
    float width = 0.0F;
    float height = 0.0F;
};

constexpr std::array<ViewportSize, 10> kStandardViewports = {{
    {1920.0F, 1080.0F},
    {1280.0F, 720.0F},
    {1366.0F, 768.0F},
    {1024.0F, 768.0F},
    {1920.0F, 1040.0F},
    {1920.0F, 1200.0F},
    {2560.0F, 1440.0F},
    {2560.0F, 1600.0F},
    {3440.0F, 1440.0F},
    {3840.0F, 2160.0F},
}};

TEST(DesktopLayoutMetricsTest, Exact1080pBaseline) {
    const GUI::DesktopLayoutGeometry geom = GUI::ComputeDesktopLayoutGeometry(1920.0F, 1080.0F);
    EXPECT_FLOAT_EQ(geom.uiScale, 1.0F);
    EXPECT_FLOAT_EQ(geom.topSectionHeight, 388.8F);
    EXPECT_FLOAT_EQ(geom.lcdHeight, 155.52F);
    EXPECT_FLOAT_EQ(geom.controlHeight + geom.lcdHeight, geom.topSectionHeight);
    EXPECT_FLOAT_EQ(geom.topSectionHeight + geom.bottomHeight, 1080.0F);
    EXPECT_FLOAT_EQ(geom.leftColWidth + geom.sidWidth, 1920.0F);
}

TEST(DesktopLayoutMetricsTest, InvariantsAcrossStandardResolutions) {
    for (const auto& vp : kStandardViewports) {
        SCOPED_TRACE(std::to_string(static_cast<int>(vp.width)) + "x" + std::to_string(static_cast<int>(vp.height)));
        const GUI::DesktopLayoutGeometry geom = GUI::ComputeDesktopLayoutGeometry(vp.width, vp.height);

        EXPECT_GE(geom.uiScale, Frontend::kDesktopMinUiScale);
        EXPECT_LE(geom.uiScale, Frontend::kDesktopMaxUiScale);
        EXPECT_LE(geom.topSectionHeight, (vp.height * Frontend::kDesktopMaxTopSectionRatio) + 1e-4F);
        EXPECT_FLOAT_EQ(geom.controlHeight + geom.lcdHeight, geom.topSectionHeight);
        EXPECT_FLOAT_EQ(geom.topSectionHeight + geom.bottomHeight, vp.height);
        EXPECT_FLOAT_EQ(geom.leftColWidth + geom.sidWidth, vp.width);
    }
}

TEST(DesktopLayoutMetricsTest, ExtraAspectRatioSpaceExpandsContentWithoutLetterboxing) {
    const GUI::DesktopLayoutGeometry fhd169 = GUI::ComputeDesktopLayoutGeometry(1920.0F, 1080.0F);
    const GUI::DesktopLayoutGeometry wuxga1610 = GUI::ComputeDesktopLayoutGeometry(1920.0F, 1200.0F);
    EXPECT_FLOAT_EQ(wuxga1610.uiScale, fhd169.uiScale);
    EXPECT_FLOAT_EQ(wuxga1610.topSectionHeight, fhd169.topSectionHeight);
    EXPECT_FLOAT_EQ(wuxga1610.bottomHeight, fhd169.bottomHeight + 120.0F);

    const GUI::DesktopLayoutGeometry qhd169 = GUI::ComputeDesktopLayoutGeometry(2560.0F, 1440.0F);
    const GUI::DesktopLayoutGeometry uwqhd219 = GUI::ComputeDesktopLayoutGeometry(3440.0F, 1440.0F);
    EXPECT_FLOAT_EQ(uwqhd219.uiScale, qhd169.uiScale);
    EXPECT_FLOAT_EQ(uwqhd219.topSectionHeight, qhd169.topSectionHeight);
    EXPECT_GT(uwqhd219.leftColWidth, qhd169.leftColWidth);
    EXPECT_GT(uwqhd219.sidWidth, qhd169.sidWidth);
    EXPECT_FLOAT_EQ(uwqhd219.leftColWidth + uwqhd219.sidWidth, 3440.0F);
}

TEST(DesktopLayoutMetricsTest, DegenerateInputs) {
    const GUI::DesktopLayoutGeometry zero = GUI::ComputeDesktopLayoutGeometry(0.0F, 0.0F);
    EXPECT_FLOAT_EQ(zero.uiScale, 1.0F);
    EXPECT_FLOAT_EQ(zero.topSectionHeight, 0.0F);
    EXPECT_FLOAT_EQ(zero.controlHeight, 0.0F);
    EXPECT_FLOAT_EQ(zero.lcdHeight, 0.0F);
    EXPECT_FLOAT_EQ(zero.bottomHeight, 0.0F);
    EXPECT_FLOAT_EQ(zero.leftColWidth, 0.0F);
    EXPECT_FLOAT_EQ(zero.sidWidth, 0.0F);

    const GUI::DesktopLayoutGeometry tiny = GUI::ComputeDesktopLayoutGeometry(320.0F, 200.0F);
    EXPECT_TRUE(std::isfinite(tiny.uiScale));
    EXPECT_GE(tiny.uiScale, Frontend::kDesktopMinUiScale);
    EXPECT_LE(tiny.uiScale, Frontend::kDesktopMaxUiScale);
    EXPECT_LE(tiny.topSectionHeight, (200.0F * Frontend::kDesktopMaxTopSectionRatio) + 1e-4F);
    EXPECT_GE(tiny.controlHeight, 1.0F);
    EXPECT_GE(tiny.bottomHeight, 1.0F);
    EXPECT_GE(tiny.sidWidth, 1.0F);

    const GUI::DesktopLayoutGeometry huge = GUI::ComputeDesktopLayoutGeometry(10000.0F, 6000.0F);
    EXPECT_FLOAT_EQ(huge.uiScale, Frontend::kDesktopMaxUiScale);
    EXPECT_FLOAT_EQ(huge.controlHeight + huge.lcdHeight, huge.topSectionHeight);
    EXPECT_FLOAT_EQ(huge.topSectionHeight + huge.bottomHeight, 6000.0F);
    EXPECT_FLOAT_EQ(huge.leftColWidth + huge.sidWidth, 10000.0F);
}

}  // namespace
