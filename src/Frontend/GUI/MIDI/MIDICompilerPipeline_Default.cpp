#include "Frontend/GUI/MIDI/MIDICompilerPipeline.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"
#include "Backend/IEmulatorBackend.h"
#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Platform/PlatformUtils.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

namespace GUI::MIDI {

namespace {

std::vector<std::uint8_t> ReadBinaryFileBytes(const std::string& path) {
    std::ifstream inFile(path, std::ios::binary | std::ios::ate);
    if (!inFile) {
        return {};
    }
    const auto fileSize = inFile.tellg();
    if (fileSize <= 0) {
        return {};
    }
    inFile.seekg(0, std::ios::beg);
    std::vector<char> buf(static_cast<std::size_t>(fileSize));
    inFile.read(buf.data(), fileSize);
    return {buf.begin(), buf.end()};
}

std::string ReadTextFileContent(const std::string& path) {
    std::ifstream inFile(path, std::ios::binary);
    if (!inFile) {
        return {};
    }
    return {std::istreambuf_iterator<char>(inFile), std::istreambuf_iterator<char>()};
}

bool IsWritableDirectory(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        return false;
    }
    const std::filesystem::path probe = dir / ".write_probe";
    {
        std::ofstream testOut(probe, std::ios::binary | std::ios::trunc);
        if (!testOut.is_open()) {
            return false;
        }
    }
    std::filesystem::remove(probe, ec);
    return true;
}

std::string PublishArtifact(const std::filesystem::path& src, const std::filesystem::path& dst) {
    std::error_code ec;
    if (src == dst) {
        return dst.string();
    }
    std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
    return (!ec && std::filesystem::exists(dst, ec)) ? dst.string() : src.string();
}

struct MIDIToolPaths {
    std::filesystem::path toolRoot;
    std::filesystem::path buildDir;
    std::filesystem::path outputMidiDir;
    std::filesystem::path audioToSidPath;
    std::filesystem::path midiToBinPath;
};

MIDIToolPaths ResolveToolPaths() {
    std::error_code ec;
    const std::filesystem::path cwd = std::filesystem::current_path(ec);
    const std::filesystem::path appDataDir = Frontend::Platform::GetAppDataDirectory();
    const std::filesystem::path sdkDir = Control::SDKInstaller::GetSDKDir();

    const bool localToolsExist = std::filesystem::exists("tools/sid/audio_to_sid.py", ec);
    const bool localWritable =
        localToolsExist && IsWritableDirectory("tools/sid/build") && IsWritableDirectory("output/midi");
    const bool sdkToolsExist = std::filesystem::exists(sdkDir / "tools/sid/audio_to_sid.py", ec);

    MIDIToolPaths paths{
        .toolRoot = cwd,
        .buildDir = appDataDir / "tools/sid/build",
        .outputMidiDir = appDataDir / "output/midi",
        .audioToSidPath = "tools/sid/audio_to_sid.py",
        .midiToBinPath = "sdk/scripts/midi-to-bin.sh",
    };

    if (localWritable) {
        paths.buildDir = cwd / "tools/sid/build";
        paths.outputMidiDir = cwd / "output/midi";
    } else if (sdkToolsExist) {
        paths.toolRoot = sdkDir;
        paths.audioToSidPath = sdkDir / "tools/sid/audio_to_sid.py";
        if (std::filesystem::exists(sdkDir / "sdk/scripts/midi-to-bin.sh", ec)) {
            paths.midiToBinPath = sdkDir / "sdk/scripts/midi-to-bin.sh";
        }
    } else if (localToolsExist) {
        paths.audioToSidPath = cwd / "tools/sid/audio_to_sid.py";
        if (std::filesystem::exists(cwd / "sdk/scripts/midi-to-bin.sh", ec)) {
            paths.midiToBinPath = cwd / "sdk/scripts/midi-to-bin.sh";
        }
    }

    std::filesystem::create_directories(paths.buildDir, ec);
    std::filesystem::create_directories(paths.outputMidiDir, ec);
    return paths;
}

std::string BuildCommonToolArgs(const MIDIProject& project, Hardware::SIDModel chipModel, bool isNtsc) {
    const std::string chipStr = (chipModel == Hardware::SIDModel::MOS6581) ? "6581" : "8580";
    const std::string sysStr = isNtsc ? "NTSC" : "PAL";
    const int mainTrackIdx = project.GetMainTrackIndex();

    std::string extraArgs = std::format("--chip {} --system {}", chipStr, sysStr);
    if (mainTrackIdx >= 0 && static_cast<std::size_t>(mainTrackIdx) < project.tracks.size()) {
        const auto& mainTrk = project.tracks.at(static_cast<std::size_t>(mainTrackIdx));
        extraArgs += std::format(" --main-track {} --melody-channel {}", mainTrackIdx + 1, mainTrk.channel);
    }
    for (const auto& trk : project.tracks) {
        if (trk.role == MIDITrackRole::Bass && trk.channel != 9) {
            extraArgs += std::format(" --bass-channel {}", trk.channel);
            break;
        }
    }
    return extraArgs;
}

int RunCommandInToolRoot(const std::filesystem::path& toolRoot, const std::string& cmd, std::string& outLog) {
    return CompilerFrontend::RunCommand(cmd, outLog, toolRoot);
}

bool CompileMicroDosSid(MIDIProjectSession& session, const MIDIToolPaths& paths,
                        const std::string& effectiveMidPath, const std::string& cleanName,
                        const std::string& extraArgs, std::vector<std::uint8_t>& outBinary,
                        std::string& outSavedPath, std::string& outLog) {
    std::error_code ec;
    const std::filesystem::path toolSidPath = paths.toolRoot / "output/midi" / (cleanName + ".sid");
    const std::filesystem::path outSidPath = paths.outputMidiDir / (cleanName + ".sid");
    std::filesystem::remove(toolSidPath, ec);
    std::filesystem::remove(outSidPath, ec);

    const std::string cmd = std::format("python3 \"{}\" \"{}\" --mode max_quality --microDOS {}",
                                        paths.audioToSidPath.string(), effectiveMidPath, extraArgs);
    std::string cmdOut;
    const int rc = RunCommandInToolRoot(paths.toolRoot, cmd, cmdOut);
    if (rc == 0 && std::filesystem::exists(toolSidPath, ec)) {
        outBinary = ReadBinaryFileBytes(toolSidPath.string());
        if (!outBinary.empty()) {
            outSavedPath = PublishArtifact(toolSidPath, outSidPath);
            session.SetStatusLog(std::format("Built MicroDOS .sid ({} bytes): {}", outBinary.size(), outSavedPath));
            return true;
        }
    }
    session.SetStatusLog("audio_to_sid.py (--microDOS) failed. Check console/output.");
    outLog = cmdOut;
    return false;
}

bool CompileWithMidiToBinScript(MIDIProjectSession& session, const MIDIToolPaths& paths,
                                const std::string& effectiveMidPath, const std::string& cleanName,
                                const std::string& extraArgs, std::vector<std::uint8_t>& outBinary,
                                std::string& outSavedPath, std::string& outLog) {
    std::error_code ec;
    const std::filesystem::path toolBinPath = paths.toolRoot / "output/midi" / (cleanName + ".bin");
    const std::filesystem::path outBinPath = paths.outputMidiDir / (cleanName + ".bin");
    std::filesystem::remove(toolBinPath, ec);
    std::filesystem::remove(outBinPath, ec);

    const std::string scriptCmd =
        std::format("bash \"{}\" \"{}\" {}", paths.midiToBinPath.string(), effectiveMidPath, extraArgs);
    std::string scriptOut;
    const int scriptRc = RunCommandInToolRoot(paths.toolRoot, scriptCmd, scriptOut);
    outLog = scriptOut;

    if (scriptRc == 0 && std::filesystem::exists(toolBinPath, ec)) {
        outBinary = ReadBinaryFileBytes(toolBinPath.string());
        if (!outBinary.empty()) {
            outSavedPath = PublishArtifact(toolBinPath, outBinPath);
            session.SetStatusLog(std::format("midi-to-bin.sh succeeded ({} bytes): {}", outBinary.size(), outSavedPath));
            return true;
        }
    }
    return false;
}

bool CompileWithFallbackModes(MIDIProjectSession& session, const MIDIToolPaths& paths,
                              const std::string& effectiveMidPath, const std::string& cleanName,
                              const std::string& extraArgs, std::vector<std::uint8_t>& outBinary,
                              std::string& outSavedPath, std::string& outLog) {
    static constexpr std::array<const char*, 5> FALLBACK_MODES = {
        "max_quality", "quality", "balanced", "compressed", "max_compression"
    };
    std::error_code ec;
    const std::filesystem::path asmPath = paths.toolRoot / "tools/sid/build" / (cleanName + ".s");
    const std::filesystem::path outBinPath = paths.outputMidiDir / (cleanName + ".bin");

    for (const char* mode : FALLBACK_MODES) {
        std::filesystem::remove(asmPath, ec);
        const std::string pyCmd = std::format("python3 \"{}\" \"{}\" --mode {} {}",
                                              paths.audioToSidPath.string(), effectiveMidPath, mode, extraArgs);
        std::string pyOut;
        const int pyRc = RunCommandInToolRoot(paths.toolRoot, pyCmd, pyOut);
        outLog += pyOut;
        if (pyRc != 0 || !std::filesystem::exists(asmPath, ec)) {
            continue;
        }
        const std::string asmCode = ReadTextFileContent(asmPath.string());
        if (asmCode.empty()) {
            continue;
        }
        auto buildRes = CompilerFrontend::Compile(CompilerFrontend::BuildType::Assembly, asmCode, cleanName + ".s");
        outLog += buildRes.log;
        if (buildRes.success && !buildRes.binary.empty()) {
            outBinary = std::move(buildRes.binary);
            std::ofstream binOut(outBinPath, std::ios::binary);
            if (binOut) {
                for (const auto byteVal : outBinary) {
                    binOut.put(static_cast<char>(byteVal));
                }
            }
            outSavedPath = outBinPath.string();
            session.SetStatusLog(std::format("Compiled SID ROM [mode: {}] ({} bytes).", mode, outBinary.size()));
            return true;
        }
    }
    return false;
}

} // namespace

std::string MIDICompilerPipeline::SanitizeCleanStem(const std::string& path) {
    std::string stem = std::filesystem::path(path).stem().string();
    std::erase(stem, ' ');
    if (stem.empty()) {
        stem = "ide_preview";
    }
    return stem;
}

bool MIDICompilerPipeline::CompileMIDIProjectToBinary(
    MIDIProjectSession& session,
    Hardware::SIDModel chipModel,
    bool isNtsc,
    bool microDosSid,
    std::vector<std::uint8_t>& outBinary,
    std::string& outSavedPath,
    std::string& outLog) {

    const auto& project = session.GetProject();
    const MIDIToolPaths paths = ResolveToolPaths();

    std::string midPath = project.filePath;
    if (midPath.empty()) {
        midPath = (paths.buildDir / "ide_preview.mid").string();
    }
    std::string saveErr;
    if (!MIDIFile::SaveToFile(midPath, project, saveErr)) {
        session.SetStatusLog("Failed to save temporary MIDI: " + saveErr);
        return false;
    }

    std::error_code absEc;
    const std::filesystem::path absMidPath = std::filesystem::absolute(midPath, absEc);
    const std::string effectiveMidPath = (!absEc && !absMidPath.empty()) ? absMidPath.string() : midPath;
    const std::string cleanName = SanitizeCleanStem(midPath);
    const std::string extraArgs = BuildCommonToolArgs(project, chipModel, isNtsc);

    if (microDosSid) {
        return CompileMicroDosSid(session, paths, effectiveMidPath, cleanName, extraArgs, outBinary, outSavedPath,
                                  outLog);
    }

    if (CompileWithMidiToBinScript(session, paths, effectiveMidPath, cleanName, extraArgs, outBinary, outSavedPath,
                                   outLog)) {
        return true;
    }

    if (CompileWithFallbackModes(session, paths, effectiveMidPath, cleanName, extraArgs, outBinary, outSavedPath,
                                 outLog)) {
        return true;
    }

    session.SetStatusLog("Failed to compile MIDI to 65C02 ROM.");
    return false;
}

MIDICompileRunResult MIDICompilerPipeline::HandleCompileAndRunROM(
    MIDIProjectSession& session,
    MIDIAudioEngine& audioEngine,
    Control::RomCartridgeController& romCartridge,
    Backend::IEmulatorBackend* backend) {

    MIDICompileRunResult result;
    audioEngine.Stop(backend);

    const Hardware::SIDModel chipModel =
        (backend != nullptr) ? backend->GetSID().GetModel() : Hardware::SIDModel::MOS8580;

    std::vector<std::uint8_t> binary;
    std::string binPath;
    if (!CompileMIDIProjectToBinary(session, chipModel, audioEngine.IsNTSC(), false, binary, binPath,
                                    result.outputLog)) {
        return result;
    }

    const std::string romName = std::filesystem::path(binPath).filename().string();
    if (!romCartridge.LoadRomOrCartridge(romName, binary, false, false)) {
        session.SetStatusLog("Emulator load failed for " + romName);
        return result;
    }

    if (backend != nullptr) {
        backend->GetSID().EnableSound(true);
        backend->SetSIDEnabled(true);
        backend->Resume();
    }
    result.success = true;
    result.closeIde = true;
    session.SetStatusLog("Loaded & running on 65C02 Emulator: " + romName);
    return result;
}

} // namespace GUI::MIDI
