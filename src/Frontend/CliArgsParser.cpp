#include "Frontend/CliArgsParser.h"

#include <algorithm>
#include <charconv>
#include <iostream>
#include <string_view>

#include "Frontend/FrontendConstants.h"

namespace Frontend {

namespace {

bool ParseStrictInt(std::string_view text, int& outValue) {
    if (text.empty()) {
        return false;
    }
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(begin, end, outValue);
    return ec == std::errc() && ptr == end;
}

bool ParseStrictDouble(std::string_view text, double& outValue) {
    if (text.empty()) {
        return false;
    }
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(begin, end, outValue);
    return ec == std::errc() && ptr == end;
}

bool ParseOnOffFlag(std::span<const char* const> argv, std::size_t& idx, std::string_view flag,
                    bool& outValue, ParseArgsResult& result) {
    if (idx + 1 >= argv.size()) {
        result.ok = false;
        result.error = "Missing value for " + std::string(flag);
        return false;
    }
    const std::string_view value = argv[++idx];
    if (value == "on") {
        outValue = true;
        return true;
    }
    if (value == "off") {
        outValue = false;
        return true;
    }
    result.ok = false;
    result.error = "Invalid value for " + std::string(flag) + ": " + std::string(value);
    return false;
}

bool ParseNonNegativeInt(std::span<const char* const> argv, std::size_t& idx, std::string_view flag,
                         int& outValue, ParseArgsResult& result) {
    if (idx + 1 >= argv.size()) {
        result.ok = false;
        result.error = "Missing value for " + std::string(flag);
        return false;
    }
    int parsed = 0;
    if (!ParseStrictInt(argv[++idx], parsed) || parsed < 0) {
        result.ok = false;
        result.error = "Invalid value for " + std::string(flag) + ": " + std::string(argv[idx]);
        return false;
    }
    outValue = parsed;
    return true;
}

}  // namespace

void CliArgsParser::PrintUsage(const char* exeName) {
    std::cerr << "Usage: " << exeName << " [OPTIONS] [ROM_PATH]\n"
              << "Options:\n"
              << "  --headless              Run without GUI\n"
              << "  --rom <path>            Load ROM from path (fallback: output/rom/room.bin)\n"
              << "  --script <path>         Load and run Python script\n"
              << "  --run-cycles <N>        Run N cycles (N >= 0)\n"
              << "  --sid-sound <on|off>    Enable or disable SID audio processing\n"
              << "  --sid-device <on|off>  Enable or disable the SID device\n"
              << "  --profile-sid           Print SID timing counters\n"
              << "  --dump-mem <file>       Dump 64KB memory to file\n"
              << "  --nsf-trace <path>      Simulate NSF and write 60Hz APU trace JSON\n"
              << "  --nsf-max-duration <S>  Maximum NSF duration in seconds (0 = auto)\n"
              << "  --nsf-song <N>          1-based NSF song index (0 = header default)\n"
              << "  --log-console           Log to console\n"
              << "  --log-file <path>       Write logs to file\n"
              << "  --log-level <level>     Log level (trace, debug, info, warn, error, off)\n"
              << "  --help                  Show this help\n";
}

ParseArgsResult CliArgsParser::Parse(std::span<const char* const> argv) {
    ParseArgsResult result;
    Args& args = result.args;
    for (std::size_t i = 1; i < argv.size(); ++i) {
        std::string_view arg = argv[i];
        if (arg == "--help") {
            result.showUsage = true;
            return result;
        }
        if (arg == "--headless") {
            args.headless = true;
        } else if (arg == "--profile-sid") {
            args.profileSID = true;
        } else if (arg == "--sid-sound") {
            if (!ParseOnOffFlag(argv, i, "--sid-sound", args.sidSound, result)) {
                return result;
            }
        } else if (arg == "--sid-device") {
            if (!ParseOnOffFlag(argv, i, "--sid-device", args.sidDevice, result)) {
                return result;
            }
        } else if (arg == "--script") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --script";
                return result;
            }
            args.scriptPath = argv[++i];
        } else if (arg == "--run-cycles") {
            if (!ParseNonNegativeInt(argv, i, "--run-cycles", args.runCycles, result)) {
                return result;
            }
        } else if (arg == "--dump-mem") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --dump-mem";
                return result;
            }
            args.dumpMemPath = argv[++i];
        } else if (arg == "--rom") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --rom";
                return result;
            }
            args.romPath = argv[++i];
        } else if (arg == "--nsf-trace") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --nsf-trace";
                return result;
            }
            args.nsfTracePath = argv[++i];
        } else if (arg == "--nsf-max-duration") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --nsf-max-duration";
                return result;
            }
            double parsedDuration = 0.0;
            if (!ParseStrictDouble(argv[++i], parsedDuration) || parsedDuration < 0.0) {
                result.ok = false;
                result.error = "Invalid value for --nsf-max-duration: " + std::string(argv[i]);
                return result;
            }
            args.nsfMaxDuration = parsedDuration;
        } else if (arg == "--nsf-song") {
            if (!ParseNonNegativeInt(argv, i, "--nsf-song", args.nsfSong, result)) {
                return result;
            }
        } else if (arg == "--log-console") {
            args.logConsole = true;
        } else if (arg == "--log-file") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --log-file";
                return result;
            }
            args.logFile = argv[++i];
        } else if (arg == "--log-level") {
            if (i + 1 >= argv.size()) {
                result.ok = false;
                result.error = "Missing value for --log-level";
                return result;
            }
            std::string_view value = argv[++i];
            if (std::ranges::find(kLogLevelNames, value) == kLogLevelNames.end()) {
                result.ok = false;
                result.error = "Invalid value for --log-level: " + std::string(value);
                return result;
            }
            args.logLevel = value;
        } else if (!arg.empty() && arg[0] == '-') {
            result.ok = false;
            result.error = "Unknown option: " + std::string(arg);
            return result;
        } else if (args.romPath.empty()) {
            args.romPath = std::string(arg);
        } else {
            result.ok = false;
            result.error = "Unexpected positional argument: " + std::string(arg);
            return result;
        }
    }
    return result;
}

}  // namespace Frontend
