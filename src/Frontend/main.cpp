#include <SDL3/SDL_main.h>

#include <iostream>
#include <span>
#include <string_view>

#include "Frontend/CliArgsParser.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/FrontendApplication.h"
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
    if (args.logLevel == "trace") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Trace);
    } else if (args.logLevel == "debug") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Debug);
    } else if (args.logLevel == "info") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Info);
    } else if (args.logLevel == "warn") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Warn);
    } else if (args.logLevel == "error") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Error);
    } else if (args.logLevel == "off") {
        Core::Logger::Instance().SetLevel(Core::LogLevel::Off);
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
