#include "Frontend/GUI/Video/SIDWindowFrameGrabber.h"

#include "Frontend/Control/RecordingController.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/Video/VideoRenderSurface.h"

namespace GUI {

void SIDWindowFrameGrabber::CaptureSIDWindow(VideoRenderSurface& surface, ImVec2 pos, ImVec2 size) {
    constexpr int kCaptureW = Control::RecordingController::kSidCaptureWidth;
    constexpr int kCaptureH = Control::RecordingController::kSidCaptureHeight;

    if (size.x <= 0.0F || size.y <= 0.0F) {
        return;
    }

    GLint prevFBO = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

    surface.EnsureSIDCaptureTarget(kCaptureW, kCaptureH);
    if (surface.SidFBO() == 0U) {
        return;
    }

    const ImGuiIO& imguiIO = ImGui::GetIO();
    const int screenHeightPixels = static_cast<int>(imguiIO.DisplaySize.y * imguiIO.DisplayFramebufferScale.y);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surface.SidFBO());

    const float scaleX = imguiIO.DisplayFramebufferScale.x;
    const float scaleY = imguiIO.DisplayFramebufferScale.y;

    const int srcX0 = static_cast<int>(pos.x * scaleX);
    const int srcY0 = screenHeightPixels - static_cast<int>((pos.y + size.y) * scaleY);
    const int srcX1 = static_cast<int>((pos.x + size.x) * scaleX);
    const int srcY1 = screenHeightPixels - static_cast<int>(pos.y * scaleY);

    const float targetW = static_cast<float>(kCaptureW);
    const float targetH = static_cast<float>(kCaptureH);
    const float winAR = size.x / size.y;
    const float targetAR = targetW / targetH;

    int drawW = 0;
    int drawH = 0;
    int offsetX = 0;
    int offsetY = 0;

    if (winAR > targetAR) {
        drawW = kCaptureW;
        drawH = static_cast<int>(targetW / winAR);
        offsetY = (kCaptureH - drawH) / 2;
    } else {
        drawH = kCaptureH;
        drawW = static_cast<int>(targetH * winAR);
        offsetX = (kCaptureW - drawW) / 2;
    }

    glClearColor(0.0F, 0.0F, 0.0F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);

    glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1,
                      offsetX, offsetY + drawH, offsetX + drawW, offsetY,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFBO));
}

}  // namespace GUI
