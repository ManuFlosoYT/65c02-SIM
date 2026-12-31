#pragma once

namespace Control {
struct SDKState;
class RomCartridgeController;
}  // namespace Control

namespace GUI {

void DrawSDKBrowserPopup(Control::SDKState& sdk, Control::RomCartridgeController& romCartridge, float uiScale = 1.0F);

}  // namespace GUI
