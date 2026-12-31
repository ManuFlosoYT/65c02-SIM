#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Core/Seqlock.h"
#include "Hardware/Video/HD44780BusLatch.h"

namespace Hardware {

class LCD final : public IBusDevice {
   public:
    static constexpr size_t kCols = 16U;
    static constexpr size_t kRows = 2U;

    static constexpr Byte kCmdClearDisplay = 0x01U;
    static constexpr Byte kCmdReturnHome = 0x02U;
    static constexpr Byte kCmdEntryModeInc = 0x06U;
    static constexpr Byte kCmdDisplayOnCursorOff = 0x0CU;
    static constexpr Byte kCmdDisplayOnCursorOn = 0x0EU;
    static constexpr Byte kCmdFunctionSet4Bit = 0x28U;
    static constexpr Byte kCmdSetDdramAddr = 0x80U;
    static constexpr Byte kDdramAddrMask = 0x7FU;
    static constexpr Byte kDdramRow1Base = 0x40U;

    struct LCDSnapshot {
        std::array<std::array<char, kCols>, kRows> screen{};
        int cursorX = 0;
        int cursorY = 0;
        bool displayOn = false;
        bool cursorOn = false;
        bool initialized = false;
    };

    LCD();
    void Reset() override;

    Byte Read(Word address) override;
    void Write(Word address, Byte data) override;
    [[nodiscard]] std::string GetName() const override;

    void Update(Byte portBVal);

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

    void SetOutputCallback(std::function<void(char)> callback);

    [[nodiscard]] LCDSnapshot GetSnapshot() const noexcept;

    [[nodiscard]] bool IsInitialized() const;

   private:
    std::function<void(char)> onChar;
    std::array<std::array<char, kCols>, kRows> screen;
    HD44780BusLatch busLatch;
    int8_t cursorX = 0;
    int8_t cursorY = 0;
    bool display_on = true;
    bool cursor_on = false;
    bool cursor_increment = true;

    Seqlock snapshotLock;
    LCDSnapshot publishedSnapshot{};

    void WriteCharToScreen(char character);
    void HandleCommand(Byte cmd);
    void PublishSnapshot() noexcept;
};

}  // namespace Hardware

inline std::string Hardware::LCD::GetName() const { return "LCD"; }
inline void Hardware::LCD::SetOutputCallback(std::function<void(char)> callback) { onChar = std::move(callback); }
inline bool Hardware::LCD::IsInitialized() const { return busLatch.is_init; }
