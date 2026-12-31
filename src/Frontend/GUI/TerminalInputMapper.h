#pragma once

#include <imgui.h>

#include <array>
#include <cstdint>
#include <string>

#include "Hardware/Core/ByteUtils.h"

namespace GUI {

class TerminalInputMapper {
public:
    static inline bool MapNavigationKey(ImGuiKey key, bool shift, [[maybe_unused]] bool ctrl, [[maybe_unused]] bool alt,
                                        std::string& outSeq) {
        if (shift && key == ImGuiKey_Tab) {
            outSeq = "\x1b[Z";
            return true;
        }

        switch (key) {
            case ImGuiKey_UpArrow:    outSeq = "\x1b[A"; return true;
            case ImGuiKey_DownArrow:  outSeq = "\x1b[B"; return true;
            case ImGuiKey_RightArrow: outSeq = "\x1b[C"; return true;
            case ImGuiKey_LeftArrow:  outSeq = "\x1b[D"; return true;
            case ImGuiKey_Home:       outSeq = "\x1b[H"; return true;
            case ImGuiKey_End:        outSeq = "\x1b[F"; return true;
            case ImGuiKey_Insert:     outSeq = "\x1b[2~"; return true;
            case ImGuiKey_Delete:     outSeq = "\x1b[3~"; return true;
            case ImGuiKey_PageUp:     outSeq = "\x1b[5~"; return true;
            case ImGuiKey_PageDown:   outSeq = "\x1b[6~"; return true;
            default:                  return false;
        }
    }

    static inline bool MapCtrlKey(ImGuiKey key, std::string& outSeq) {
        if (key >= ImGuiKey_A && key <= ImGuiKey_Z) {
            outSeq.assign(1, static_cast<char>(1 + (static_cast<int>(key) - static_cast<int>(ImGuiKey_A))));
            return true;
        }
        return false;
    }

    static inline size_t CodepointToUtf8(uint32_t cp, std::array<char, 5>& out) noexcept {
        return Hardware::ByteUtils::EncodeUtf8(cp, out);
    }
};

}  // namespace GUI
