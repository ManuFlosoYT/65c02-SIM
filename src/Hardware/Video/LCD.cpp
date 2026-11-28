#include "Hardware/Video/LCD.h"

#include <algorithm>

#include "Hardware/Core/Bus.h"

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
    const uint32_t seq = snapshotSeq.load(std::memory_order_relaxed);
    snapshotSeq.store(seq + 1U, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acq_rel);
    publishedSnapshot = LCDSnapshot{
        .screen = screen,
        .cursorX = cursorX,
        .cursorY = cursorY,
        .displayOn = display_on,
        .cursorOn = cursor_on,
        .initialized = busLatch.is_init,
    };
    snapshotSeq.store(seq + 2U, std::memory_order_release);
}

LCD::LCDSnapshot LCD::GetSnapshot() const noexcept {
    LCDSnapshot snap{};
    for (;;) {
        const uint32_t seq1 = snapshotSeq.load(std::memory_order_acquire);
        if ((seq1 & 1U) != 0U) {
            continue;
        }
        snap = publishedSnapshot;
        std::atomic_thread_fence(std::memory_order_acq_rel);
        const uint32_t seq2 = snapshotSeq.load(std::memory_order_relaxed);
        if (seq1 == seq2) {
            return snap;
        }
    }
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

    if (cursorX >= 0 && cursorX < 16 && cursorY >= 0 && cursorY < 2) {
        screen[static_cast<size_t>(cursorY)][static_cast<size_t>(cursorX)] = character;
    }

    if (cursor_increment) {
        cursorX++;
        if (cursorX >= 16) {
            cursorX = 0;
            cursorY = static_cast<int8_t>(cursorY ^ 1);
        }
    } else {
        cursorX--;
        if (cursorX < 0) {
            cursorX = 15;
            cursorY = static_cast<int8_t>(cursorY ^ 1);
        }
    }
}

void LCD::HandleCommand(Byte cmd) {
    switch (cmd) {
        case 0x01:
            for (auto& row : screen) {
                row.fill(' ');
            }
            cursorX = 0;
            cursorY = 0;
            break;
        case 0x02:
            cursorX = 0;
            cursorY = 0;
            break;
        case 0x06:
            cursor_increment = true;
            break;
        case 0x0C:
            display_on = true;
            cursor_on = false;
            break;
        case 0x0E:
            display_on = true;
            cursor_on = true;
            break;
        case 0x28:
            busLatch.four_bit_mode = true;
            break;
        default:
            if ((cmd & 0x80) == 0x80) {
                Byte addr = cmd & 0x7F;
                if (addr >= 0x40) {
                    cursorY = 1;
                    cursorX = static_cast<int8_t>(addr - 0x40);
                } else {
                    cursorY = 0;
                    cursorX = static_cast<int8_t>(addr);
                }
                cursorX = std::min<int8_t>(cursorX, 15);
            }
            break;
    }
}

bool LCD::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, busLatch.last_portb);
    ISerializable::Serialize(out, busLatch.four_bit_mode);
    ISerializable::Serialize(out, busLatch.waiting_low_nibble);
    ISerializable::Serialize(out, busLatch.current_high_nibble);
    ISerializable::Serialize(out, busLatch.last_portb);
    ISerializable::Serialize(out, busLatch.is_init);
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
    Byte portbDataDiscard = 0;
    ISerializable::Deserialize(inputStream, portbDataDiscard);
    ISerializable::Deserialize(inputStream, busLatch.four_bit_mode);
    ISerializable::Deserialize(inputStream, busLatch.waiting_low_nibble);
    ISerializable::Deserialize(inputStream, busLatch.current_high_nibble);
    ISerializable::Deserialize(inputStream, busLatch.last_portb);
    ISerializable::Deserialize(inputStream, busLatch.is_init);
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
