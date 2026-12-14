#pragma once
#include <filesystem>
#include <string>

class ProcessRunner {
public:
    static int RunCommand(const std::string& cmd,
                          std::string& output,
                          const std::filesystem::path& workingDir = {});
    static int PlatformRunCommand(const std::string& cmd,
                                  const std::string& logFile,
                                  const std::filesystem::path& workingDir = {});
};
