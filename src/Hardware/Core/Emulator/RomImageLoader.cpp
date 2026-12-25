#include "Hardware/Core/Emulator/RomImageLoader.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

#include "Hardware/Core/Emulator/BinaryFileWatcher.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/HardwarePlatform.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/MemoryMap.h"

namespace Core {

bool RomImageLoader::LoadFromFile(HardwareRig& rig, const std::string& binPath, std::string& errorMsg,
                                  BinaryFileWatcher& watcher, const std::function<void()>& setupHardware) {
    if (binPath.empty()) {
        if (setupHardware) {
            setupHardware();
        }
        rig.currentBinPath.clear();
        return true;
    }

    std::ifstream file(binPath, std::ios::binary);
    if (!file.is_open()) {
        errorMsg = "Error opening file " + binPath;
        Core::Logger::Error("{}", errorMsg);
        return false;
    }

    std::error_code ec;
    const std::uintmax_t fileSize = std::filesystem::file_size(binPath, ec);
    if (ec) {
        errorMsg = "Error reading file size for " + binPath;
        Core::Logger::Error("{}", errorMsg);
        return false;
    }
    if (fileSize > Hardware::ROM_SIZE) {
        errorMsg = "Error: File size too large (max 32KB, got " + std::to_string(fileSize) + ")";
        Core::Logger::Error("{}", errorMsg);
        return false;
    }

    std::vector<char> raw(static_cast<size_t>(fileSize));
    if (fileSize > 0) {
        file.read(raw.data(), static_cast<std::streamsize>(fileSize));
        if (file.gcount() != static_cast<std::streamsize>(fileSize)) {
            errorMsg = "Error reading file " + binPath;
            Core::Logger::Error("{}", errorMsg);
            return false;
        }
    }
    std::vector<uint8_t> buffer(raw.size());
    if (!buffer.empty()) {
        std::memcpy(buffer.data(), raw.data(), buffer.size());
    }

    return LoadFromMemory(rig, buffer, binPath, errorMsg, watcher, setupHardware);
}

bool RomImageLoader::LoadFromMemory(HardwareRig& rig, std::span<const uint8_t> data, const std::string& name,
                                    std::string& errorMsg, BinaryFileWatcher& watcher,
                                    const std::function<void()>& setupHardware) {
    if (data.size() > Hardware::ROM_SIZE) {
        errorMsg = "Error: ROM data too large (max 32KB, got " + std::to_string(data.size()) + ")";
        Core::Logger::Error("{}", errorMsg);
        return false;
    }

    Hardware::Byte* romRaw = rig.rom.GetRawMemory();
    if (romRaw == nullptr || rig.rom.GetRawMemorySize() < Hardware::ROM_SIZE) {
        errorMsg = "Error: ROM raw memory is not available or too small";
        Core::Logger::Error("{}", errorMsg);
        return false;
    }

    std::memset(romRaw, 0xDB, Hardware::ROM_SIZE);
    if (!data.empty()) {
        std::memcpy(romRaw, data.data(), data.size());
    }

    if (data.empty()) {
        // Default reset vector to 0x8000 for empty ROM
        rig.rom.WriteDirect(0x7FFC, 0x00);
        rig.rom.WriteDirect(0x7FFD, 0x80);
    }

    rig.currentBinPath = name;
    rig.serialBridge.Clear();

    if (setupHardware) {
        setupHardware();
    }
    Core::Logger::Info("Loaded ROM from memory: {} ({} bytes)", name, data.size());

    if (const auto mtime = Hardware::Platform::TryGetFileLastWriteTime(name)) {
        watcher.SetLastBinModificationTime(*mtime);
    }

    return true;
}

}  // namespace Core
