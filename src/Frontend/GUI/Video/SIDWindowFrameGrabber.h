#pragma once

#include <imgui.h>

namespace GUI {

class VideoRenderSurface;

class SIDWindowFrameGrabber {
public:
    static void CaptureSIDWindow(VideoRenderSurface& surface, ImVec2 pos, ImVec2 size);
};

}  // namespace GUI
