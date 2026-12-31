#include <SDL3/SDL_main.h>

#include <array>
#include <iostream>
#include <span>
#include <string_view>

#include "Frontend/CliArgsParser.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/FrontendApplication.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/HeadlessRunner.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Frontend/PlatformBootstrap.h"
#include "Hardware/Core/Logger.h"

namespace {

void ConfigureLogger(const Frontend::Args& args) {
    Core::Logger::Instance().SetMode(args.headless || args.logConsole ? Core::LogMode::Console
                                                                      : Core::LogMode::Discard);
    if (!args.logFile.empty()) {
        Core::Logger::Instance().SetFileSink(args.logFile);
    }
    static constexpr std::array<Core::LogLevel, 6> kLevels = {
        Core::LogLevel::Trace, Core::LogLevel::Debug, Core::LogLevel::Info,
        Core::LogLevel::Warn, Core::LogLevel::Error, Core::LogLevel::Off,
    };
    for (std::size_t i = 0; i < Frontend::kLogLevelNames.size(); ++i) {
        if (args.logLevel == Frontend::kLogLevelNames[i]) {
            Core::Logger::Instance().SetLevel(kLevels[i]);
            break;
        }
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    Frontend::Platform::InstallCrashHandler();
    Frontend::Platform::EnsurePlatformDependencies();

    const Frontend::ParseArgsResult parseResult =
        Frontend::CliArgsParser::Parse(std::span<const char* const>(argv, static_cast<std::size_t>(argc)));
    if (parseResult.showUsage) {
        Frontend::CliArgsParser::PrintUsage(argv[0]);
        return 0;
    }
    if (!parseResult.ok) {
        std::cerr << "Argument error: " << parseResult.error << "\n";
        Frontend::CliArgsParser::PrintUsage(argv[0]);
        return -1;
    }

    const Frontend::Args& args = parseResult.args;
    ConfigureLogger(args);
    Frontend::PlatformBootstrap::ConfigureHeadlessServices();

    if (args.headless) {
        const int ret = Frontend::HeadlessRunner::Run(args, Control::kDefaultSidSampleRate);
        Frontend::PlatformBootstrap::ShutdownServices();
        return ret;
    }

    Frontend::FrontendApplication app;
    return app.Run(args);
}
