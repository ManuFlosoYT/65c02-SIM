#pragma once

#include "Frontend/CliArgsParser.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Frontend {

class HeadlessRunner {
public:
    static int Run(const Args& args, int sidSampleRate = Hardware::SidConstants::kDefaultSampleRate);
    static int RunNSFTrace(const Args& args);
    static int RunEmulation(const Args& args, int sidSampleRate = Hardware::SidConstants::kDefaultSampleRate);
};

}  // namespace Frontend
