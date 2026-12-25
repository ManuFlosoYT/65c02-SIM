#include "Hardware/Core/Emulator/SavestateFormat.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#if __has_include(<spanstream>)
#include <spanstream>
#endif
#include <streambuf>
#include <utility>

#include "Hardware/Core/Console.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/SHA256.h"
#include "Hardware/Core/TerminalSession.h"

namespace Core {

namespace {

constexpr std::string_view kMagic = "SIM65C02SST";
constexpr size_t kHashLen = 64;
constexpr uint32_t kMaxVersionLen = 64;
constexpr uint32_t kMaxBinPathLen = 4096;

class StringBufferStreamBuf final : public std::streambuf {
   public:
    explicit StringBufferStreamBuf(std::string& target) noexcept : buffer(target) { buffer.clear(); }

   protected:
    int_type overflow(int_type ch) override {
        if (traits_type::eq_int_type(ch, traits_type::eof())) {
            return traits_type::not_eof(ch);
        }
        buffer.push_back(traits_type::to_char_type(ch));
        return ch;
    }

    std::streamsize xsputn(const char* s, std::streamsize count) override {
        if (count > 0) {
            buffer.append(s, static_cast<size_t>(count));
        }
        return count;
    }

   private:
    std::string& buffer;
};

#if !defined(__cpp_lib_spanstream) || __cpp_lib_spanstream < 202106L
class SpanStreamBuf final : public std::streambuf {
   public:
    explicit SpanStreamBuf(std::span<char> data) noexcept {
        setg(data.data(), data.data(), data.data() + data.size());
    }
};
#endif

bool SaveComponents(std::ostream& stateStream, std::span<Hardware::ISerializable* const> components) {
    for (auto* component : components) {
        if (!component->SaveState(stateStream)) {
            return false;
        }
    }
    return true;
}

bool LoadComponents(std::istream& stateStream, std::span<Hardware::ISerializable* const> components) {
    for (auto* component : components) {
        if (!component->LoadState(stateStream)) {
            return false;
        }
    }
    return true;
}

}  // namespace

void SavestateFormat::SaveInternalState(std::ostream& stateStream,
                                        const HardwareRig& rig,
                                        int targetIps,
                                        bool autoReload) {
    const int baud = rig.serialBridge.GetBaudDelay();
    Hardware::ISerializable::Serialize(stateStream, baud);

    const bool gpuE = rig.gpuEnabled;
    Hardware::ISerializable::Serialize(stateStream, gpuE);

    const int tIPS = targetIps;
    Hardware::ISerializable::Serialize(stateStream, tIPS);

    rig.serialBridge.SerializeBuffer(stateStream);

    const auto binPathLen = static_cast<uint32_t>(rig.currentBinPath.length());
    Hardware::ISerializable::Serialize(stateStream, binPathLen);
    stateStream.write(rig.currentBinPath.data(), static_cast<std::streamsize>(binPathLen));

    const bool autoRel = autoReload;
    Hardware::ISerializable::Serialize(stateStream, autoRel);

    const uint64_t totalCyc = rig.totalCycles.load(std::memory_order_relaxed);
    Hardware::ISerializable::Serialize(stateStream, totalCyc);

    const uint64_t totalInst = rig.totalInstructions.load(std::memory_order_relaxed);
    Hardware::ISerializable::Serialize(stateStream, totalInst);

    Hardware::ISerializable::Serialize(stateStream, rig.espEnabled);
    Hardware::ISerializable::Serialize(stateStream, rig.sdEnabled);
    const bool aciaEsp = rig.serialBridge.IsACIAESPBridge();
    Hardware::ISerializable::Serialize(stateStream, aciaEsp);
}

bool SavestateFormat::LoadInternalState(std::istream& stateStream,
                                        HardwareRig& rig,
                                        int& outTargetIps,
                                        bool& outAutoReload) {
    int baud = 0;
    Hardware::ISerializable::Deserialize(stateStream, baud);
    rig.serialBridge.SetBaudDelay(baud);

    bool gpuE = false;
    Hardware::ISerializable::Deserialize(stateStream, gpuE);
    rig.gpuEnabled = gpuE;

    int tIPS = 0;
    Hardware::ISerializable::Deserialize(stateStream, tIPS);
    outTargetIps = tIPS;

    if (!rig.serialBridge.DeserializeBuffer(stateStream)) {
        return false;
    }

    uint32_t binPathLen = 0;
    Hardware::ISerializable::Deserialize(stateStream, binPathLen);
    if (binPathLen > kMaxBinPathLen) {
        return false;
    }
    rig.currentBinPath.assign(binPathLen, '\0');
    stateStream.read(rig.currentBinPath.data(), static_cast<std::streamsize>(binPathLen));

    bool autoRel = false;
    Hardware::ISerializable::Deserialize(stateStream, autoRel);
    outAutoReload = autoRel;

    uint64_t totalCyc = 0;
    Hardware::ISerializable::Deserialize(stateStream, totalCyc);
    rig.totalCycles.store(totalCyc, std::memory_order_relaxed);

    uint64_t totalInst = 0;
    Hardware::ISerializable::Deserialize(stateStream, totalInst);
    rig.totalInstructions.store(totalInst, std::memory_order_relaxed);

    Hardware::ISerializable::Deserialize(stateStream, rig.espEnabled);
    Hardware::ISerializable::Deserialize(stateStream, rig.sdEnabled);
    bool aciaEsp = false;
    Hardware::ISerializable::Deserialize(stateStream, aciaEsp);
    rig.serialBridge.SetACIAESPBridge(aciaEsp);

    return true;
}

bool SavestateFormat::SaveToBuffer(std::string& target,
                                   std::span<Hardware::ISerializable* const> components,
                                   const HardwareRig& rig,
                                   int targetIps,
                                   bool autoReload) {
    StringBufferStreamBuf streamBuf(target);
    std::ostream stateStream(&streamBuf);
    if (!SaveComponents(stateStream, components)) {
        return false;
    }
    SaveInternalState(stateStream, rig, targetIps, autoReload);
    return true;
}

bool SavestateFormat::LoadFromBuffer(std::span<char> buffer,
                                     std::span<Hardware::ISerializable* const> components,
                                     HardwareRig& rig,
                                     int& outTargetIps,
                                     bool& outAutoReload) {
#if defined(__cpp_lib_spanstream) && __cpp_lib_spanstream >= 202106L
    std::ispanstream stateStream(buffer);
#else
    SpanStreamBuf spanBuf(buffer);
    std::istream stateStream(&spanBuf);
#endif
    if (!LoadComponents(stateStream, components)) {
        return false;
    }
    return LoadInternalState(stateStream, rig, outTargetIps, outAutoReload);
}

bool SavestateFormat::SaveRewindBuffer(std::string& target,
                                       const HardwareRig& rig,
                                       int targetIps,
                                       bool autoReload) {
    StringBufferStreamBuf streamBuf(target);
    std::ostream stateStream(&streamBuf);

    // Fixed-size prefix first so variable tail growth stays isolated from XOR diff offsets
    if (!rig.ram.SaveState(stateStream) ||
        !rig.cpu.SaveState(stateStream) ||
        !rig.via.SaveState(stateStream) ||
        !rig.acia.SaveState(stateStream) ||
        !rig.sid.SaveState(stateStream) ||
        !rig.lcd.SaveState(stateStream)) {
        return false;
    }

    const int baud = rig.serialBridge.GetBaudDelay();
    Hardware::ISerializable::Serialize(stateStream, baud);
    const bool gpuE = rig.gpuEnabled;
    Hardware::ISerializable::Serialize(stateStream, gpuE);
    Hardware::ISerializable::Serialize(stateStream, targetIps);
    Hardware::ISerializable::Serialize(stateStream, autoReload);
    const uint64_t totalCyc = rig.totalCycles.load(std::memory_order_relaxed);
    Hardware::ISerializable::Serialize(stateStream, totalCyc);
    const uint64_t totalInst = rig.totalInstructions.load(std::memory_order_relaxed);
    Hardware::ISerializable::Serialize(stateStream, totalInst);
    Hardware::ISerializable::Serialize(stateStream, rig.espEnabled);
    Hardware::ISerializable::Serialize(stateStream, rig.sdEnabled);
    const bool aciaEsp = rig.serialBridge.IsACIAESPBridge();
    Hardware::ISerializable::Serialize(stateStream, aciaEsp);

    const GpuMode gpuMode = rig.GetActiveGpuMode();
    const auto gpuModeVal = static_cast<uint8_t>(gpuMode);
    Hardware::ISerializable::Serialize(stateStream, gpuModeVal);
    if (gpuMode == GpuMode::Standard && !rig.gpu.SaveState(stateStream)) {
        return false;
    }
    if (gpuMode == GpuMode::MicroDos && !rig.microDosGpu.SaveState(stateStream)) {
        return false;
    }

    // Variable-size tail (rig.rom omitted as immutable)
    if (!rig.bus.SaveState(stateStream) ||
        !rig.sdcard.SaveState(stateStream) ||
        !rig.esp8266.SaveState(stateStream)) {
        return false;
    }
    rig.serialBridge.SerializeBuffer(stateStream);
    const auto binPathLen = static_cast<uint32_t>(rig.currentBinPath.length());
    Hardware::ISerializable::Serialize(stateStream, binPathLen);
    stateStream.write(rig.currentBinPath.data(), static_cast<std::streamsize>(binPathLen));
    if (!Console::DefaultSession().SaveState(stateStream)) {
        return false;
    }

    return stateStream.good();
}

bool SavestateFormat::LoadRewindBuffer(std::span<char> buffer,
                                       HardwareRig& rig,
                                       int& outTargetIps,
                                       bool& outAutoReload) {
#if defined(__cpp_lib_spanstream) && __cpp_lib_spanstream >= 202106L
    std::ispanstream stateStream(buffer);
#else
    SpanStreamBuf spanBuf(buffer);
    std::istream stateStream(&spanBuf);
#endif

    if (!rig.ram.LoadState(stateStream) ||
        !rig.cpu.LoadState(stateStream) ||
        !rig.via.LoadState(stateStream) ||
        !rig.acia.LoadState(stateStream) ||
        !rig.sid.LoadState(stateStream) ||
        !rig.lcd.LoadState(stateStream)) {
        return false;
    }

    int baud = 0;
    Hardware::ISerializable::Deserialize(stateStream, baud);
    rig.serialBridge.SetBaudDelay(baud);
    bool gpuE = false;
    Hardware::ISerializable::Deserialize(stateStream, gpuE);
    rig.gpuEnabled = gpuE;
    int tIPS = 0;
    Hardware::ISerializable::Deserialize(stateStream, tIPS);
    outTargetIps = tIPS;
    bool autoRel = false;
    Hardware::ISerializable::Deserialize(stateStream, autoRel);
    outAutoReload = autoRel;
    uint64_t totalCyc = 0;
    Hardware::ISerializable::Deserialize(stateStream, totalCyc);
    rig.totalCycles.store(totalCyc, std::memory_order_relaxed);
    uint64_t totalInst = 0;
    Hardware::ISerializable::Deserialize(stateStream, totalInst);
    rig.totalInstructions.store(totalInst, std::memory_order_relaxed);
    Hardware::ISerializable::Deserialize(stateStream, rig.espEnabled);
    Hardware::ISerializable::Deserialize(stateStream, rig.sdEnabled);
    bool aciaEsp = false;
    Hardware::ISerializable::Deserialize(stateStream, aciaEsp);
    rig.serialBridge.SetACIAESPBridge(aciaEsp);

    uint8_t gpuModeVal = 0;
    Hardware::ISerializable::Deserialize(stateStream, gpuModeVal);
    if (gpuModeVal > static_cast<uint8_t>(GpuMode::MicroDos)) {
        return false;
    }
    const auto gpuMode = static_cast<GpuMode>(gpuModeVal);
    if (gpuMode == GpuMode::Standard && !rig.gpu.LoadState(stateStream)) {
        return false;
    }
    if (gpuMode == GpuMode::MicroDos && !rig.microDosGpu.LoadState(stateStream)) {
        return false;
    }

    if (!rig.bus.LoadState(stateStream) ||
        !rig.sdcard.LoadState(stateStream) ||
        !rig.esp8266.LoadState(stateStream)) {
        return false;
    }
    if (!rig.serialBridge.DeserializeBuffer(stateStream)) {
        return false;
    }
    uint32_t binPathLen = 0;
    Hardware::ISerializable::Deserialize(stateStream, binPathLen);
    if (binPathLen > kMaxBinPathLen) {
        return false;
    }
    rig.currentBinPath.assign(binPathLen, '\0');
    stateStream.read(rig.currentBinPath.data(), static_cast<std::streamsize>(binPathLen));
    if (!Console::DefaultSession().LoadState(stateStream)) {
        return false;
    }

    return !stateStream.fail();
}

bool SavestateFormat::SaveFile(std::string_view filename,
                               std::span<Hardware::ISerializable* const> components,
                               const HardwareRig& rig,
                               int targetIps,
                               bool autoReload) {
    std::string payload;
    payload.reserve(262144);
    StringBufferStreamBuf streamBuf(payload);
    std::ostream stateStream(&streamBuf);
    if (!SaveComponents(stateStream, components)) {
        return false;
    }
    SaveInternalState(stateStream, rig, targetIps, autoReload);

    const std::string payloadHash = Hardware::SHA256::HashHex(payload);

    const std::string version = PROJECT_VERSION;
    const auto versionLen = static_cast<uint32_t>(version.length());

    const std::string metadata = std::string(kMagic) + version;
    const std::string metadataHash = Hardware::SHA256::HashHex(metadata);

    std::ofstream out(std::filesystem::path(filename), std::ios::binary);
    if (!out.is_open()) {
        return false;
    }

    out.write(kMagic.data(), static_cast<std::streamsize>(kMagic.size()));
    Hardware::ISerializable::Serialize(out, versionLen);
    out.write(version.c_str(), static_cast<std::streamsize>(versionLen));
    out.write(payload.c_str(), static_cast<std::streamsize>(payload.size()));
    out.write(payloadHash.c_str(), static_cast<std::streamsize>(payloadHash.size()));
    out.write(metadataHash.c_str(), static_cast<std::streamsize>(metadataHash.size()));

    return out.good();
}

bool SavestateFormat::LoadFile(std::string_view filename,
                               bool forceLoad,
                               std::span<Hardware::ISerializable* const> components,
                               HardwareRig& rig,
                               int& outTargetIps,
                               bool& outAutoReload,
                               SavestateLoadResult& outLoadResult,
                               std::string& outLoadVersion,
                               const std::function<void()>& onResetHardware) {
    std::ifstream inFile(std::filesystem::path(filename), std::ios::binary | std::ios::ate);
    if (!inFile.is_open()) {
        return false;
    }

    const std::streamsize size = inFile.tellg();
    if (size < 0) {
        return false;
    }
    inFile.seekg(0, std::ios::beg);

    if (size < static_cast<std::streamsize>(kMagic.size() + sizeof(uint32_t) + (kHashLen * 2))) {
        return false;
    }

    std::array<char, 16> fileMagic{};
    inFile.read(fileMagic.data(), static_cast<std::streamsize>(kMagic.size()));
    if (std::string_view(fileMagic.data(), kMagic.size()) != kMagic) {
        return false;
    }

    uint32_t versionLen = 0;
    Hardware::ISerializable::Deserialize(inFile, versionLen);
    if (versionLen > kMaxVersionLen) {
        return false;
    }
    outLoadVersion.assign(versionLen, '\0');
    inFile.read(outLoadVersion.data(), static_cast<std::streamsize>(versionLen));

    const std::string metadata = std::string(kMagic) + outLoadVersion;
    const std::string computedMetadataHash = Hardware::SHA256::HashHex(metadata);

    const size_t headerFooterSize = kMagic.size() + sizeof(versionLen) + versionLen + (kHashLen * 2);
    if (static_cast<size_t>(size) < headerFooterSize) {
        return false;
    }
    const size_t payloadSize = static_cast<size_t>(size) - headerFooterSize;
    std::string payload(payloadSize, '\0');
    inFile.read(payload.data(), static_cast<std::streamsize>(payloadSize));

    std::array<char, kHashLen> filePayloadHash{};
    inFile.read(filePayloadHash.data(), static_cast<std::streamsize>(kHashLen));

    std::array<char, kHashLen> fileMetadataHash{};
    inFile.read(fileMetadataHash.data(), static_cast<std::streamsize>(kHashLen));

    outLoadResult = SavestateLoadResult::Success;

    if (std::string_view(fileMetadataHash.data(), kHashLen) != computedMetadataHash) {
        Core::Logger::Error("Error: Savestate metadata corruption detected!");
        outLoadResult = SavestateLoadResult::GenericError;
        if (!forceLoad) {
            return false;
        }
    }

    if (onResetHardware) {
        onResetHardware();
    }

    const std::string computedPayloadHash = Hardware::SHA256::HashHex(payload);
    if (std::string_view(filePayloadHash.data(), kHashLen) != computedPayloadHash) {
        outLoadResult = SavestateLoadResult::HashMismatch;
        Core::Logger::Warn("Warning: Savestate payload hash mismatch!");
    }

    if (outLoadVersion != PROJECT_VERSION) {
        if (outLoadResult == SavestateLoadResult::Success) {
            outLoadResult = SavestateLoadResult::VersionMismatch;
        }
        Core::Logger::Warn("Warning: Savestate version mismatch! File: {} Current: {}", outLoadVersion, PROJECT_VERSION);
    }

#if defined(__cpp_lib_spanstream) && __cpp_lib_spanstream >= 202106L
    std::ispanstream stateStream(std::span<char>(payload.data(), payload.size()));
#else
    SpanStreamBuf spanBuf(std::span<char>(payload.data(), payload.size()));
    std::istream stateStream(&spanBuf);
#endif

    bool structuralSuccess = LoadComponents(stateStream, components);
    if (structuralSuccess) {
        structuralSuccess = LoadInternalState(stateStream, rig, outTargetIps, outAutoReload);
    }

    if (!structuralSuccess || (!stateStream.good() && !stateStream.eof())) {
        outLoadResult = SavestateLoadResult::StructuralError;
        if (!forceLoad) {
            return false;
        }
    }

    return true;
}

}  // namespace Core
