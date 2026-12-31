#include "Hardware/Video/LCD.h"

#include <algorithm>

#include "Hardware/Core/MemoryMap.h"

namespace Hardware {

LCD::LCD() : screen{} { Reset(); }

void LCD::Reset() {
    busLatch.Reset();

    for (auto& row : screen) {
        row.fill(' ');
    }
    cursorX = 0;
    cursorY = 0;
    display_on = true;
    cursor_on = false;
    cursor_increment = true;
    PublishSnapshot();
}

Byte LCD::Read(Word address) {
    if (address == PORTB) {
        return busLatch.last_portb;
    }
    return 0;
}

void LCD::Write(Word address, Byte data) {
    if (address == PORTB) {
        Update(data);
    }
}

void LCD::Update(Byte val) {
    const bool wasInit = busLatch.is_init;
    if (auto transfer = busLatch.ProcessPortB(val)) {
        if (transfer.is_data) {
            WriteCharToScreen(static_cast<char>(transfer.value));
        } else {
            HandleCommand(transfer.value);
        }
        PublishSnapshot();
    } else if (busLatch.is_init != wasInit) {
        PublishSnapshot();
    }
}

void LCD::PublishSnapshot() noexcept {
    snapshotLock.Write([this]() noexcept {
        publishedSnapshot = LCDSnapshot{
            .screen = screen,
            .cursorX = cursorX,
            .cursorY = cursorY,
            .displayOn = display_on,
            .cursorOn = cursor_on,
            .initialized = busLatch.is_init,
        };
    });
}

LCD::LCDSnapshot LCD::GetSnapshot() const noexcept {
    LCDSnapshot snap{};
    snapshotLock.Read([&snap, this]() noexcept {
        snap = publishedSnapshot;
    });
    return snap;
}

void LCD::WriteCharToScreen(char character) {
    if (onChar) {
        if (character == '\n') {
            onChar('\r');
        }
        onChar(character);
        if (character == '\n') {
            return;  // LCD hardware omits newline glyph
        }
    }

    if (character == '\n' || character == '\r') {
        cursorX = 0;
        cursorY = static_cast<int8_t>(cursorY ^ 1);
        return;
    }

    if (cursorX >= 0 && cursorX < static_cast<int8_t>(kCols) && cursorY >= 0 && cursorY < static_cast<int8_t>(kRows)) {
        screen[static_cast<size_t>(cursorY)][static_cast<size_t>(cursorX)] = character;
    }

    if (cursor_increment) {
        cursorX++;
        if (cursorX >= static_cast<int8_t>(kCols)) {
            cursorX = 0;
            cursorY = static_cast<int8_t>(cursorY ^ 1);
        }
    } else {
        cursorX--;
        if (cursorX < 0) {
            cursorX = static_cast<int8_t>(kCols - 1U);
            cursorY = static_cast<int8_t>(cursorY ^ 1);
        }
    }
}

void LCD::HandleCommand(Byte cmd) {
    switch (cmd) {
        case kCmdClearDisplay:
            for (auto& row : screen) {
                row.fill(' ');
            }
            cursorX = 0;
            cursorY = 0;
            break;
        case kCmdReturnHome:
            cursorX = 0;
            cursorY = 0;
            break;
        case kCmdEntryModeInc:
            cursor_increment = true;
            break;
        case kCmdDisplayOnCursorOff:
            display_on = true;
            cursor_on = false;
            break;
        case kCmdDisplayOnCursorOn:
            display_on = true;
            cursor_on = true;
            break;
        case kCmdFunctionSet4Bit:
            busLatch.four_bit_mode = true;
            break;
        default:
            if ((cmd & kCmdSetDdramAddr) == kCmdSetDdramAddr) {
                Byte addr = cmd & kDdramAddrMask;
                if (addr >= kDdramRow1Base) {
                    cursorY = 1;
                    cursorX = static_cast<int8_t>(addr - kDdramRow1Base);
                } else {
                    cursorY = 0;
                    cursorX = static_cast<int8_t>(addr);
                }
                cursorX = std::min<int8_t>(cursorX, static_cast<int8_t>(kCols - 1U));
            }
            break;
    }
}

bool LCD::SaveState(std::ostream& out) const {
    if (!busLatch.SaveState(out)) {
        return false;
    }
    ISerializable::Serialize(out, screen);
    const int cx = cursorX;
    const int cy = cursorY;
    ISerializable::Serialize(out, cx);
    ISerializable::Serialize(out, cy);
    ISerializable::Serialize(out, display_on);
    ISerializable::Serialize(out, cursor_on);
    ISerializable::Serialize(out, cursor_increment);
    return out.good();
}

bool LCD::LoadState(std::istream& inputStream) {
    if (!busLatch.LoadState(inputStream)) {
        return false;
    }
    ISerializable::Deserialize(inputStream, screen);
    int cx = 0;
    int cy = 0;
    ISerializable::Deserialize(inputStream, cx);
    ISerializable::Deserialize(inputStream, cy);
    cursorX = static_cast<int8_t>(cx);
    cursorY = static_cast<int8_t>(cy);
    ISerializable::Deserialize(inputStream, display_on);
    ISerializable::Deserialize(inputStream, cursor_on);
    ISerializable::Deserialize(inputStream, cursor_increment);
    PublishSnapshot();
    return inputStream.good();
}

}  // namespace Hardware
