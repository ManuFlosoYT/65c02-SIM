#pragma once

#include "Frontend/Control/CRTParams.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/Video/GLPostProcessPass.h"

namespace GUI {

using CRTMonitorType = Control::CRTMonitorType;
using CRTParams = Control::CRTParams;

class CRTFilter {
public:
    void Init(int width, int height);
    void Destroy();
    void Reset();
    [[nodiscard]] bool IsInitialized() const { return m_pass.IsInitialized(); }

    GLuint Apply(GLuint inputTex, int width, int height, const Control::CRTParams& params, float time);

private:
    GLPostProcessPass m_pass;

    GLint m_uTexture = -1;
    GLint m_uPrevFrame = -1;
    GLint m_uNativeSize = -1;
    GLint m_uOutputSize = -1;
    GLint m_uTime = -1;
    GLint m_uScanlines = -1;
    GLint m_uInterlacing = -1;
    GLint m_uCurvature = -1;
    GLint m_uChromatic = -1;
    GLint m_uBlur = -1;
    GLint m_uShadowMask = -1;
    GLint m_uVignette = -1;
    GLint m_uCornerRounding = -1;
    GLint m_uGlassGlare = -1;
    GLint m_uColorBleeding = -1;
    GLint m_uNoise = -1;
    GLint m_uVsyncJitter = -1;
    GLint m_uPhosphorDecay = -1;
    GLint m_uBloom = -1;
    GLint m_uGhosting = -1;
    GLint m_uHalation = -1;
    GLint m_uMoire = -1;
    GLint m_uGamma = -1;
    GLint m_uSharpPixels = -1;
    GLint m_uHumBar = -1;
    GLint m_uMonitorType = -1;
};

}  // namespace GUI
