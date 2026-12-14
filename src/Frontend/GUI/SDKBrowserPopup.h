#pragma once

namespace Control {
struct SDKState;
class RomCartridgeController;
}  // namespace Control

namespace GUI {

void DrawSDKBrowserPopup(Control::SDKState& sdk, Control::RomCartridgeController& romCartridge);

}  // namespace GUI
