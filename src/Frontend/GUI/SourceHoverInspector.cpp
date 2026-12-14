#include "Frontend/GUI/SourceHoverInspector.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <string>

#include "Backend/IEmulatorBackend.h"
#include "Hardware/Core/SymbolTable.h"

namespace GUI {

namespace {

std::string FormatByteRegister(std::string_view name, uint8_t val) {
    return std::format(
        "Register: {}\n"
        "Hex: 0x{:02X}\n"
        "Dec: {}\n"
        "Bin: 0b{:08b}",
        name, val, val, val);
}

}  // namespace

std::string SourceHoverInspector::InspectWord(const Backend::IEmulatorBackend* backend,
                                              const Control::SymbolTable& symbols,
                                              std::string_view word) {
    if (backend == nullptr || (backend->IsRunning() && !backend->IsPaused()) || word.empty()) {
        return {};
    }

    if (symbols.IsLoaded() || symbols.GetSymbolCount() > 0) {
        if (const auto* sym = symbols.FindSymbol(word)) {
            if (sym->val >= 0) {
                const auto addr = static_cast<uint16_t>(sym->val);
                const auto& bus = backend->GetMem();
                const uint8_t byteVal = bus.ReadDirect(addr);
                const uint8_t highByte = bus.ReadDirect(static_cast<uint16_t>(addr + 1));
                const auto wordVal = static_cast<uint16_t>(byteVal | (highByte << 8));

                return std::format(
                    "Symbol: {}\n"
                    "Address: 0x{:04X}\n"
                    "Hex: 0x{:02X} (Word: 0x{:04X})\n"
                    "Dec: {} (Word: {})\n"
                    "Bin: 0b{:08b}",
                    sym->name, addr, byteVal, wordVal, byteVal, wordVal, byteVal);
            }
        }
    }

    std::string lower(word);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    const auto& cpu = backend->GetCPU();
    if (lower == "a") {
        return FormatByteRegister("A", cpu.A);
    }
    if (lower == "x") {
        return FormatByteRegister("X", cpu.X);
    }
    if (lower == "y") {
        return FormatByteRegister("Y", cpu.Y);
    }
    if (lower == "pc") {
        const uint16_t val = cpu.PC;
        return std::format(
            "Register: PC\n"
            "Hex: 0x{:04X}\n"
            "Dec: {}\n"
            "Bin: 0b{:08b} {:08b}",
            val, val, (val >> 8) & 0xFF, val & 0xFF);
    }
    if (lower == "sp") {
        const uint16_t val = cpu.SP;
        return std::format(
            "Register: SP\n"
            "Hex: 0x{:04X} (0x{:02X})\n"
            "Dec: {} ({})\n"
            "Bin: 0b{:08b}",
            val, val & 0xFF, val, val & 0xFF, val & 0xFF);
    }
    if (lower == "p" || lower == "sr" || lower == "flags") {
        return FormatByteRegister("P (Flags)", cpu.GetStatus());
    }

    return {};
}

}  // namespace GUI
