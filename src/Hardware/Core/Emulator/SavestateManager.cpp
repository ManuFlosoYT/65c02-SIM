#include "Hardware/Core/Emulator/SavestateManager.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/SHA256.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#if __has_include(<spanstream>)
#include <spanstream>
#endif
#include <sstream>
#include <streambuf>
#include <utility>

namespace Core {

namespace {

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

}  // namespace

SavestateManager::SavestateManager(Emulator& emulator) : emulator(emulator) {
    scratchBuffer.reserve(131072);
}

bool SavestateManager::SaveComponentsState(std::ostream& stateStream) {
    for (auto* component : emulator.components) {
        if (!component->SaveState(stateStream)) {
            return false;
        }
    }
    return true;
}

void SavestateManager::SaveInternalState(std::ostream& stateStream) {
    emulator.SaveInternalState(stateStream);
}

bool SavestateManager::SaveState(std::string_view filename) {
    emulator.WaitUntilSafeToMutate();

    std::stringstream stateStream;
    if (!SaveComponentsState(stateStream)) {
        return false;
    }
    emulator.SaveInternalState(stateStream);

    std::string payload = std::move(stateStream).str();
    std::string payloadHash = Hardware::SHA256::HashHex(payload);

    std::string version = PROJECT_VERSION;
    auto versionLen = static_cast<uint32_t>(version.length());
    std::array<char, 12> magic{"SIM65C02SST"};

    std::string metadata = std::string(magic.data()) + version;
    std::string metadataHash = Hardware::SHA256::HashHex(metadata);

    std::ofstream out(std::filesystem::path(filename), std::ios::binary);
    if (!out.is_open()) {
        return false;
    }

    out.write(magic.data(), magic.size() - 1);
    Hardware::ISerializable::Serialize(out, versionLen);
    out.write(version.c_str(), static_cast<std::streamsize>(versionLen));
    out.write(payload.c_str(), static_cast<std::streamsize>(payload.size()));
    out.write(payloadHash.c_str(), static_cast<std::streamsize>(payloadHash.size()));
    out.write(metadataHash.c_str(), static_cast<std::streamsize>(metadataHash.size()));

    return out.good();
}

bool SavestateManager::LoadState(std::string_view filename, bool forceLoad) {
    emulator.WaitUntilSafeToMutate();

    std::ifstream inFile(std::filesystem::path(filename), std::ios::binary | std::ios::ate);

    if (!inFile.is_open()) {
        return false;
    }

    std::streamsize size = inFile.tellg();
    if (size < 0) {
        return false;
    }
    inFile.seekg(0, std::ios::beg);

    std::array<char, 12> magic{"SIM65C02SST"};
    size_t magicLen = magic.size() - 1;
    size_t hashLen = 64;

    if (size < static_cast<std::streamsize>(magicLen + sizeof(uint32_t) + (hashLen * 2))) {
        return false;
    }

    std::array<char, 16> fileMagic{};
    inFile.read(fileMagic.data(), static_cast<std::streamsize>(magicLen));
    if (strncmp(fileMagic.data(), magic.data(), magicLen) != 0) {
        return false;
    }

    uint32_t versionLen = 0;
    Hardware::ISerializable::Deserialize(inFile, versionLen);
    if (versionLen > 64) {
        return false;
    }
    lastLoadVersion.assign(versionLen, '\0');
    inFile.read(lastLoadVersion.data(), static_cast<std::streamsize>(versionLen));

    std::string metadata = std::string(magic.data()) + lastLoadVersion;
    std::string computedMetadataHash = Hardware::SHA256::HashHex(metadata);

    const size_t headerFooterSize = magicLen + sizeof(versionLen) + versionLen + (hashLen * 2);
    if (static_cast<size_t>(size) < headerFooterSize) {
        return false;
    }
    size_t payloadSize = static_cast<size_t>(size) - headerFooterSize;
    std::string payload(payloadSize, '\0');
    inFile.read(payload.data(), static_cast<std::streamsize>(payloadSize));

    std::array<char, 64> filePayloadHash{};
    inFile.read(filePayloadHash.data(), static_cast<std::streamsize>(hashLen));

    std::array<char, 64> fileMetadataHash{};
    inFile.read(fileMetadataHash.data(), static_cast<std::streamsize>(hashLen));

    lastLoadResult = SavestateLoadResult::Success;

    if (strncmp(fileMetadataHash.data(), computedMetadataHash.c_str(), hashLen) != 0) {
        Core::Logger::Error("Error: Savestate metadata corruption detected!");
        lastLoadResult = SavestateLoadResult::GenericError;
        if (!forceLoad) {
            return false;
        }
    }

    emulator.SetupHardware();

    std::string computedPayloadHash = Hardware::SHA256::HashHex(payload);
    if (strncmp(filePayloadHash.data(), computedPayloadHash.c_str(), hashLen) != 0) {
        lastLoadResult = SavestateLoadResult::HashMismatch;
        Core::Logger::Warn("Warning: Savestate payload hash mismatch!");
    }

    if (lastLoadVersion != PROJECT_VERSION) {
        if (lastLoadResult == SavestateLoadResult::Success) {
            lastLoadResult = SavestateLoadResult::VersionMismatch;
        }
        Core::Logger::Warn("Warning: Savestate version mismatch! File: {} Current: {}", lastLoadVersion, PROJECT_VERSION);
    }

#if defined(__cpp_lib_spanstream) && __cpp_lib_spanstream >= 202106L
    std::ispanstream stateStream(std::span<char>(payload.data(), payload.size()));
#else
    SpanStreamBuf spanBuf(std::span<char>(payload.data(), payload.size()));
    std::istream stateStream(&spanBuf);
#endif

    bool structuralSuccess = LoadComponentsState(stateStream);

    if (structuralSuccess) {
        structuralSuccess = emulator.LoadInternalState(stateStream);
    }

    if (!structuralSuccess || (!stateStream.good() && !stateStream.eof())) {
        lastLoadResult = SavestateLoadResult::StructuralError;
        if (!forceLoad) {
            return false;
        }
    }

    emulator.engine.SetHalted(false);
    emulator.pendingInterruptAny.store(
        emulator.pendingIRQ.load() || emulator.pendingNMI.load() || emulator.via.isIRQAsserted() || emulator.acia.HasIRQ(),
        std::memory_order_relaxed);
    return true;
}

void SavestateManager::Rewind() {
    emulator.WaitUntilSafeToMutate();
    uint64_t cycles = 0;
    uint64_t instructions = 0;
    if (!rewindHistory.PopRewind(scratchBuffer, cycles, instructions)) {
        return;
    }

    emulator.totalCycles.store(cycles, std::memory_order_relaxed);
    emulator.totalInstructions.store(instructions, std::memory_order_relaxed);

#if defined(__cpp_lib_spanstream) && __cpp_lib_spanstream >= 202106L
    std::ispanstream stateStream(std::span<char>(scratchBuffer.data(), scratchBuffer.size()));
#else
    SpanStreamBuf spanBuf(std::span<char>(scratchBuffer.data(), scratchBuffer.size()));
    std::istream stateStream(&spanBuf);
#endif
    if (LoadComponentsState(stateStream)) {
        emulator.LoadInternalState(stateStream);
    }
    emulator.engine.SetHalted(false);
    emulator.pendingInterruptAny.store(
        emulator.pendingIRQ.load() || emulator.pendingNMI.load() || emulator.via.isIRQAsserted() || emulator.acia.HasIRQ(),
        std::memory_order_relaxed);
}

bool SavestateManager::LoadComponentsState(std::istream& stateStream) {
    for (auto* component : emulator.components) {
        if (!component->LoadState(stateStream)) {
            return false;
        }
    }
    return true;
}

bool SavestateManager::LoadInternalState(std::istream& stateStream) {
    return emulator.LoadInternalState(stateStream);
}

void SavestateManager::SaveStateToBuffer() {
    StringBufferStreamBuf streamBuf(scratchBuffer);
    std::ostream stateStream(&streamBuf);
    if (!SaveComponentsState(stateStream)) {
        return;
    }
    emulator.SaveInternalState(stateStream);

    uint64_t currentCycles = emulator.totalCycles.load(std::memory_order_relaxed);
    uint64_t currentInstructions = emulator.totalInstructions.load(std::memory_order_relaxed);

    rewindHistory.PushState(scratchBuffer, currentCycles, currentInstructions);
}

void SavestateManager::CapturePreStepSnapshot() {
    StringBufferStreamBuf streamBuf(scratchBuffer);
    std::ostream stateStream(&streamBuf);
    if (!SaveComponentsState(stateStream)) {
        return;
    }
    emulator.SaveInternalState(stateStream);

    uint64_t currentCycles = emulator.totalCycles.load(std::memory_order_relaxed);
    uint64_t currentInstructions = emulator.totalInstructions.load(std::memory_order_relaxed);

    rewindHistory.PushPreStepState(scratchBuffer, currentCycles, currentInstructions);
}

void SavestateManager::OnSliceStep() {
    if (rewindHistory.ShouldCaptureOnSlice()) {
        SaveStateToBuffer();
    }
}

}  // namespace Core
