#include "Hardware/Core/Emulator/RomImageLoader.h"

#include <cstring>
#include <filesystem>
#include <system_error>
#include <vector>

#include "Hardware/Core/Emulator/BinaryFileWatcher.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/FileUtils.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/HardwarePlatform.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/MemoryMap.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"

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

    std::error_code ec;
    const std::uintmax_t fileSize = std::filesystem::file_size(binPath, ec);
    if (ec) {
        errorMsg = "Error opening file " + binPath;
        Core::Logger::Error("{}", errorMsg);
        return false;
    }
    if (fileSize > Hardware::ROM_SIZE) {
        errorMsg = "Error: File size too large (max 32KB, got " + std::to_string(fileSize) + ")";
        Core::Logger::Error("{}", errorMsg);
        return false;
    }

    std::vector<uint8_t> buffer;
    if (!Hardware::FileUtils::ReadBinaryFile(binPath, buffer)) {
        errorMsg = "Error reading file " + binPath;
        Core::Logger::Error("{}", errorMsg);
        return false;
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

    std::memset(romRaw, Hardware::INS_STP, Hardware::ROM_SIZE);
    if (!data.empty()) {
        std::memcpy(romRaw, data.data(), data.size());
    }

    if (data.empty()) {
        // Default reset vector to 0x8000 for empty ROM
        rig.rom.WriteDirect(static_cast<Hardware::Word>(Hardware::kDefaultRomResetOffset),
                            static_cast<Hardware::Byte>(Hardware::DefaultMap::ROM_START & 0xFFU));
        rig.rom.WriteDirect(static_cast<Hardware::Word>(Hardware::kDefaultRomResetOffset + 1U),
                            static_cast<Hardware::Byte>((Hardware::DefaultMap::ROM_START >> 8U) & 0xFFU));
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
