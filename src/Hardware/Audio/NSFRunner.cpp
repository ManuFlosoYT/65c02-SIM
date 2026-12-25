#include "Hardware/Audio/NSFRunner.h"

#include "Hardware/Audio/NSF/NSFBusDevice.h"
#include "Hardware/Audio/NSF/NSFImageParser.h"
#include "Hardware/Audio/NSF/NSFLoopDetector.h"
#include "Hardware/Audio/NSF/NSFTraceWriter.h"
#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Core/Logger.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <istream>
#include <memory>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Hardware {

namespace {

class NesRamMirrorView final : public IBusDevice {
public:
    explicit NesRamMirrorView(std::span<uint8_t, 0x0800> ram) noexcept : ram_(ram) {}
    ~NesRamMirrorView() override = default;
    NesRamMirrorView(const NesRamMirrorView&) = delete;
    NesRamMirrorView& operator=(const NesRamMirrorView&) = delete;
    NesRamMirrorView(NesRamMirrorView&&) = delete;
    NesRamMirrorView& operator=(NesRamMirrorView&&) = delete;

    Byte Read(Word address) override { return ram_[static_cast<size_t>(address) & 0x07FFU]; }
    void Write(Word address, Byte data) override { ram_[static_cast<size_t>(address) & 0x07FFU] = data; }
    [[nodiscard]] std::string GetName() const override { return "NesRamMirrorView"; }
    bool SaveState(std::ostream& out) const override { return out.good(); }
    bool LoadState(std::istream& inStream) override { return inStream.good(); }
    [[nodiscard]] Byte* GetRawMemory() override { return ram_.data(); }
    [[nodiscard]] size_t GetRawMemorySize() const override { return ram_.size(); }

private:
    std::span<uint8_t, 0x0800> ram_;
};

void CallSubroutine(CPU& cpu, Bus& bus, uint16_t targetAddr, uint32_t maxCycles) {
    cpu.SP = 0x01FFU;
    cpu.PushWord<false>(static_cast<Word>(NSF::kSentinelAddr - 1U), bus);
    cpu.PC = targetAddr;
    cpu.isInit = true;
    cpu.waiting = false;
    cpu.UpdatePagePtr(bus);

    uint32_t elapsed = 0U;
    cpu.remainingCycles = 0;
    while (cpu.PC != NSF::kSentinelAddr && elapsed < maxCycles && !cpu.waiting) {
        const int status = cpu.StepFast<false>(bus);
        const int stepCycles = std::max(1, cpu.remainingCycles + 1);
        cpu.remainingCycles = 0;
        elapsed += static_cast<uint32_t>(stepCycles);
        if (status != 0) {
            break;
        }
    }
}

}  // namespace

NSFRunResult NSFRunner::RunFile(const std::string& nsfPath, const NSFRunConfig& config) {
    std::ifstream in(nsfPath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        NSFRunResult res;
        res.errorMessage = "Failed to open NSF file: " + nsfPath;
        return res;
    }
    const auto fileSize = in.tellg();
    if (fileSize <= 0) {
        NSFRunResult res;
        res.errorMessage = "NSF file is empty: " + nsfPath;
        return res;
    }
    std::vector<uint8_t> buffer(static_cast<size_t>(fileSize));
    in.seekg(0, std::ios::beg);
    in.read(std::bit_cast<char*>(buffer.data()), fileSize);
    return RunFromMemory(buffer, config);
}

NSFRunResult NSFRunner::RunFromMemory(std::span<const uint8_t> nsfData, const NSFRunConfig& config) {
    NSFRunResult result;
    NSF::ParsedNSFImage parsed = NSF::NSFImageParser::Parse(nsfData, config.songIndex);
    if (!parsed.valid) {
        result.errorMessage = std::move(parsed.error);
        return result;
    }

    const bool isPal = (parsed.palNtscBits & 0x03U) == 0x01U;
    const uint16_t speedUs = isPal ? ((parsed.playSpeedPal > 0U) ? parsed.playSpeedPal : 19997U)
                                   : ((parsed.playSpeedNtsc > 0U) ? parsed.playSpeedNtsc : 16639U);
    result.fps = 1000000.0 / static_cast<double>(speedUs);
    result.songName = std::move(parsed.songName);
    result.artist = std::move(parsed.artist);
    result.copyright = std::move(parsed.copyright);

    int songOneBased = (config.songIndex > 0) ? config.songIndex : static_cast<int>(parsed.startingSong);
    songOneBased = std::clamp(songOneBased, 1, static_cast<int>(parsed.totalSongs));
    const auto songZeroBased = static_cast<uint8_t>(songOneBased - 1);

    auto nsfDevice = std::make_unique<NSF::NSFBusDevice>();
    nsfDevice->LoadImage(parsed);
    NesRamMirrorView ramView(nsfDevice->GetNesRam());
    auto bus = std::make_unique<Bus>();
    bus->RegisterDevice(0x0000U, 0xFFFFU, nsfDevice.get());
    bus->RegisterDevice(0x0000U, 0x07FFU, &ramView, true, true);
    bus->RegisterDevice(0x0800U, 0x0FFFU, &ramView, true, true);
    bus->RegisterDevice(0x1000U, 0x17FFU, &ramView, true, true);
    bus->RegisterDevice(0x1800U, 0x1FFFU, &ramView, true, true);

    CPU cpu;
    cpu.Reset();
    cpu.SetCycleAccurate(false);

    nsfDevice->GetAPU().Reset();
    nsfDevice->Write(0x4015U, 0x0FU);

    cpu.A = songZeroBased;
    cpu.X = isPal ? 1U : 0U;
    cpu.Y = 0U;
    CallSubroutine(cpu, *bus, parsed.initAddr, 2000000U);

    double capSec = 300.0;
    std::string defaultStopReason = "max_duration";
    if (config.maxDurationSec > 0.0) {
        capSec = config.maxDurationSec;
    } else if (parsed.metaDurationSec > 0.0) {
        capSec = parsed.metaDurationSec;
        defaultStopReason = "metadata";
    }

    const auto maxFrames = std::max<uint32_t>(1U, static_cast<uint32_t>(std::ceil(capSec * result.fps)));
    result.frames.reserve(std::min<uint32_t>(maxFrames, 2048U));
    NSF::NSFLoopDetector loopDetector(result.fps, maxFrames);

    uint32_t effectiveTotalFrames = maxFrames;
    result.stopReason = std::move(defaultStopReason);
    std::array<NSFChannelFrameState, 4> prevChannels{};

    for (uint32_t frame = 0U; frame < maxFrames; ++frame) {
        nsfDevice->GetAPU().BeginFrame();
        CallSubroutine(cpu, *bus, parsed.playAddr, 200000U);

        const auto currentChannels = nsfDevice->GetAPU().EvaluateFrameState(prevChannels, frame == 0U);
        nsfDevice->GetAPU().StepFrameSequencer();

        if (frame == 0U || NSF::NSFLoopDetector::ChannelStatesDifferIgnoringRetrigger(currentChannels, prevChannels) ||
            NSF::NSFLoopDetector::HasAnyRetrigger(currentChannels)) {
            result.frames.push_back(NSFFrameRecord{
                .frameIndex = frame,
                .channels = currentChannels,
            });
        }
        prevChannels = currentChannels;

        auto decision = loopDetector.RecordFrame(frame, currentChannels, nsfDevice->GetAPU().DidWriteAnyRegisterThisFrame());
        if (decision.shouldStop) {
            result.stopReason = std::move(decision.stopReason);
            result.loopStartFrame = decision.loopStartFrame;
            result.loopEndFrame = decision.loopEndFrame;
            effectiveTotalFrames = decision.effectiveTotalFrames;
            break;
        }
    }

    std::erase_if(result.frames,
                  [effectiveTotalFrames](const NSFFrameRecord& rec) { return rec.frameIndex >= effectiveTotalFrames; });

    result.totalFrames = effectiveTotalFrames;
    result.durationSec = static_cast<double>(effectiveTotalFrames) / result.fps;
    result.success = true;
    return result;
}

bool NSFRunner::WriteTraceJson(const NSFRunResult& result, const std::string& outputPath) {
    return NSF::NSFTraceWriter::WriteJson(result, outputPath);
}

bool NSFRunner::RunAndWriteTrace(const std::string& nsfPath, const std::string& outputPath,
                                 const NSFRunConfig& config) {
    const NSFRunResult res = RunFile(nsfPath, config);
    if (!res.success) {
        Core::Logger::Error("[NSFRunner] Error: {}", res.errorMessage);
        return false;
    }
    if (!WriteTraceJson(res, outputPath)) {
        Core::Logger::Error("[NSFRunner] Failed to write trace JSON to: {}", outputPath);
        return false;
    }
    return true;
}

}  // namespace Hardware
