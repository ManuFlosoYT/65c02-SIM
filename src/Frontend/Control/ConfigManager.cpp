#include "Frontend/Control/ConfigManager.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>

#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/ConfigWatcher.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"

namespace Control {

namespace {

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

std::string ToLower(std::string_view s) {
    std::string res;
    res.reserve(s.size());
    for (char c : s) {
        res.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return res;
}

bool ParseBool(std::string_view s, bool defaultVal) {
    const auto low = ToLower(Trim(s));
    if (low == "true" || low == "1" || low == "on" || low == "yes") {
        return true;
    }
    if (low == "false" || low == "0" || low == "off" || low == "no") {
        return false;
    }
    return defaultVal;
}

float ParseFloat(std::string_view s, float defaultVal) {
    try {
        std::string str(Trim(s));
        if (str.empty()) {
            return defaultVal;
        }
        std::replace(str.begin(), str.end(), ',', '.');
        return std::stof(str);
    } catch (...) {
        return defaultVal;
    }
}

CRTMonitorType ParseMonitorType(std::string_view s, CRTMonitorType defaultVal) {
    const auto low = ToLower(Trim(s));
    if (low == "rgb" || low == "0") {
        return CRTMonitorType::RGB;
    }
    if (low == "green p1" || low == "green" || low == "1") {
        return CRTMonitorType::GreenP1;
    }
    if (low == "amber p3" || low == "amber" || low == "2") {
        return CRTMonitorType::AmberP3;
    }
    if (low == "white p4" || low == "white" || low == "3") {
        return CRTMonitorType::WhiteP4;
    }
    return defaultVal;
}

const char* MonitorTypeToString(CRTMonitorType type) {
    switch (type) {
        case CRTMonitorType::RGB: return "RGB";
        case CRTMonitorType::GreenP1: return "Green P1";
        case CRTMonitorType::AmberP3: return "Amber P3";
        case CRTMonitorType::WhiteP4: return "White P4";
        default: return "RGB";
    }
}

}  // namespace

std::filesystem::path ConfigManager::GetConfigPath() {
    return Frontend::Platform::GetAppConfigDirectory() / "config.ini";
}

void ConfigManager::Init(EmulationState& emulation, CRTParams& crt) {
    std::error_code ec;
    const auto configPath = GetConfigPath();
    if (std::filesystem::exists(configPath, ec)) {
        if (Load(emulation, crt)) {
            Core::Logger::Info("Loaded configuration from {}", configPath.string());
        }
    } else if (Save(emulation, crt)) {
        Core::Logger::Info("Created default configuration at {}", configPath.string());
    }
}

bool ConfigManager::Save(const EmulationState& emulation, const CRTParams& crt) {
    const auto configPath = GetConfigPath();
    std::ofstream ofs(configPath);
    if (!ofs.is_open()) {
        Core::Logger::Warn("Failed to open {} for writing", configPath.string());
        return false;
    }

    ofs << "[Emulation]\n";
    ofs << "cycle_accurate = " << (emulation.cycleAccurate ? "true" : "false") << "\n";
    ofs << "force_load_savestate = " << (emulation.forceLoadSaveState ? "true" : "false") << "\n";
    ofs << "auto_reload = " << (emulation.autoReload ? "true" : "false") << "\n";
    ofs << "sd_latency = " << (emulation.sdLatencyEnabled ? "true" : "false") << "\n";
    ofs << "ram_power_on_pattern = " << (emulation.ramPowerOnPattern ? "true" : "false") << "\n";
    ofs << "sid_phase_trigger = " << (emulation.sidPhaseTrigger ? "true" : "false") << "\n";
    ofs << "sid_adsr_warning = " << (emulation.sidADSRWarning ? "true" : "false") << "\n";
    ofs << "vram_pixel_inspector = " << (emulation.vramPixelInspector ? "true" : "false") << "\n\n";

    ofs << "[CRT]\n";
    ofs << "scanlines = " << (crt.scanlines ? "true" : "false") << "\n";
    ofs << "interlacing = " << (crt.interlacing ? "true" : "false") << "\n";
    ofs << "curvature = " << (crt.curvature ? "true" : "false") << "\n";
    ofs << "chromatic = " << (crt.chromatic ? "true" : "false") << "\n";
    ofs << "blur = " << (crt.blur ? "true" : "false") << "\n";
    ofs << "shadow_mask = " << (crt.shadowMask ? "true" : "false") << "\n";
    ofs << "vignette = " << (crt.vignette ? "true" : "false") << "\n";
    ofs << "corner_rounding = " << (crt.cornerRounding ? "true" : "false") << "\n";
    ofs << "glass_glare = " << (crt.glassGlare ? "true" : "false") << "\n";
    ofs << "color_bleeding = " << (crt.colorBleeding ? "true" : "false") << "\n";
    ofs << "noise = " << (crt.noise ? "true" : "false") << "\n";
    ofs << "vsync_jitter = " << (crt.vsyncJitter ? "true" : "false") << "\n";
    ofs << "phosphor_decay = " << (crt.phosphorDecay ? "true" : "false") << "\n";
    ofs << "bloom = " << (crt.bloom ? "true" : "false") << "\n";
    ofs << "halation = " << (crt.halation ? "true" : "false") << "\n";
    ofs << "ghosting = " << (crt.ghosting ? "true" : "false") << "\n";
    ofs << "moire = " << (crt.moire ? "true" : "false") << "\n";
    ofs << "# Range: 1.00 - 3.50\n";
    ofs << "gamma = " << std::format("{:.2f}", crt.gamma) << "\n";
    ofs << "sharp_pixels = " << (crt.sharpPixels ? "true" : "false") << "\n";
    ofs << "hum_bar = " << (crt.humBar ? "true" : "false") << "\n";
    ofs << "# Options: RGB, Green P1, Amber P3, White P4\n";
    ofs << "monitor_type = " << MonitorTypeToString(crt.monitorType) << "\n";
    ofs << "raster_beam = " << (crt.rasterBeam ? "true" : "false") << "\n\n";

    ofs << "[SDK]\n";
    ofs << "ignore_missing_sdk = " << (emulation.ignoreMissingSdk ? "true" : "false") << "\n";
    ofs << "ignore_outdated_sdk = " << (emulation.ignoreOutdatedSdk ? "true" : "false") << "\n";

    ofs.close();

    ConfigWatcher::UpdateFileTimestamp(configPath);
    return true;
}

bool ConfigManager::Load(EmulationState& emulation, CRTParams& crt) {
    const auto configPath = GetConfigPath();
    std::ifstream ifs(configPath);
    if (!ifs.is_open()) {
        return false;
    }

    std::string line;
    std::string currentSection;

    while (std::getline(ifs, line)) {
        const auto trimmed = Trim(line);
        if (trimmed.empty() || trimmed.starts_with('#') || trimmed.starts_with(';')) {
            continue;
        }

        if (trimmed.starts_with('[') && trimmed.ends_with(']')) {
            currentSection = ToLower(Trim(trimmed.substr(1, trimmed.size() - 2)));
            continue;
        }

        const auto eqPos = trimmed.find('=');
        if (eqPos == std::string_view::npos) {
            continue;
        }

        const auto key = ToLower(Trim(trimmed.substr(0, eqPos)));
        const auto val = Trim(trimmed.substr(eqPos + 1));

        if (currentSection == "emulation") {
            if (key == "cycle_accurate") {
                emulation.cycleAccurate = ParseBool(val, emulation.cycleAccurate);
            } else if (key == "force_load_savestate") {
                emulation.forceLoadSaveState = ParseBool(val, emulation.forceLoadSaveState);
            } else if (key == "auto_reload") {
                emulation.autoReload = ParseBool(val, emulation.autoReload);
            } else if (key == "sd_latency") {
                emulation.sdLatencyEnabled = ParseBool(val, emulation.sdLatencyEnabled);
            } else if (key == "ram_power_on_pattern") {
                emulation.ramPowerOnPattern = ParseBool(val, emulation.ramPowerOnPattern);
            } else if (key == "sid_phase_trigger") {
                emulation.sidPhaseTrigger = ParseBool(val, emulation.sidPhaseTrigger);
            } else if (key == "sid_adsr_warning") {
                emulation.sidADSRWarning = ParseBool(val, emulation.sidADSRWarning);
            } else if (key == "vram_pixel_inspector") {
                emulation.vramPixelInspector = ParseBool(val, emulation.vramPixelInspector);
            }
        } else if (currentSection == "crt") {
            if (key == "scanlines") {
                crt.scanlines = ParseBool(val, crt.scanlines);
            } else if (key == "interlacing") {
                crt.interlacing = ParseBool(val, crt.interlacing);
            } else if (key == "curvature") {
                crt.curvature = ParseBool(val, crt.curvature);
            } else if (key == "chromatic") {
                crt.chromatic = ParseBool(val, crt.chromatic);
            } else if (key == "blur") {
                crt.blur = ParseBool(val, crt.blur);
            } else if (key == "shadow_mask") {
                crt.shadowMask = ParseBool(val, crt.shadowMask);
            } else if (key == "vignette") {
                crt.vignette = ParseBool(val, crt.vignette);
            } else if (key == "corner_rounding") {
                crt.cornerRounding = ParseBool(val, crt.cornerRounding);
            } else if (key == "glass_glare") {
                crt.glassGlare = ParseBool(val, crt.glassGlare);
            } else if (key == "color_bleeding") {
                crt.colorBleeding = ParseBool(val, crt.colorBleeding);
            } else if (key == "noise") {
                crt.noise = ParseBool(val, crt.noise);
            } else if (key == "vsync_jitter") {
                crt.vsyncJitter = ParseBool(val, crt.vsyncJitter);
            } else if (key == "phosphor_decay") {
                crt.phosphorDecay = ParseBool(val, crt.phosphorDecay);
            } else if (key == "bloom") {
                crt.bloom = ParseBool(val, crt.bloom);
            } else if (key == "halation") {
                crt.halation = ParseBool(val, crt.halation);
            } else if (key == "ghosting") {
                crt.ghosting = ParseBool(val, crt.ghosting);
            } else if (key == "moire") {
                crt.moire = ParseBool(val, crt.moire);
            } else if (key == "gamma") {
                crt.gamma = ParseFloat(val, crt.gamma);
            } else if (key == "sharp_pixels") {
                crt.sharpPixels = ParseBool(val, crt.sharpPixels);
            } else if (key == "hum_bar") {
                crt.humBar = ParseBool(val, crt.humBar);
            } else if (key == "monitor_type") {
                crt.monitorType = ParseMonitorType(val, crt.monitorType);
            } else if (key == "raster_beam") {
                crt.rasterBeam = ParseBool(val, crt.rasterBeam);
            }
        } else if (currentSection == "sdk") {
            if (key == "ignore_missing_sdk") {
                emulation.ignoreMissingSdk = ParseBool(val, emulation.ignoreMissingSdk);
            } else if (key == "ignore_outdated_sdk") {
                emulation.ignoreOutdatedSdk = ParseBool(val, emulation.ignoreOutdatedSdk);
            }
        }
    }

    ConfigWatcher::UpdateFileTimestamp(configPath);
    return true;
}

bool ConfigManager::CheckAutoReload(EmulationState& emulation, CRTParams& crt) {
    static const auto configPath = GetConfigPath();
    if (ConfigWatcher::CheckFileModified(configPath)) {
        Core::Logger::Info("External change detected in {}. Reloading...", configPath.string());
        return Load(emulation, crt);
    }
    return false;
}

}  // namespace Control
