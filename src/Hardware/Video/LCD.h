#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Core/Seqlock.h"
#include "Hardware/Video/HD44780BusLatch.h"

namespace Hardware {

class LCD final : public IBusDevice {
   public:
    struct LCDSnapshot {
        std::array<std::array<char, 16>, 2> screen{};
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

    [[nodiscard]] const std::array<std::array<char, 16>, 2>& GetScreen() const;

    [[nodiscard]] bool IsInitialized() const;

    [[nodiscard]] bool IsDisplayOn() const;
    [[nodiscard]] bool IsCursorOn() const;
    [[nodiscard]] int GetCursorX() const;
    [[nodiscard]] int GetCursorY() const;

   private:
    std::function<void(char)> onChar;
    std::array<std::array<char, 16>, 2> screen;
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
inline const std::array<std::array<char, 16>, 2>& Hardware::LCD::GetScreen() const { return screen; }
inline bool Hardware::LCD::IsInitialized() const { return busLatch.is_init; }
inline bool Hardware::LCD::IsDisplayOn() const { return display_on; }
inline bool Hardware::LCD::IsCursorOn() const { return cursor_on; }
inline int Hardware::LCD::GetCursorX() const { return cursorX; }
inline int Hardware::LCD::GetCursorY() const { return cursorY; }
