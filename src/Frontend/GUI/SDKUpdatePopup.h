#pragma once

namespace Control {
struct CRTParams;
struct EmulationState;
struct SDKState;
}  // namespace Control

namespace GUI {

void DrawSDKUpdatePopup(Control::SDKState& sdk,
                        Control::EmulationState& emulation,
                        const Control::CRTParams& crt);

}  // namespace GUI
