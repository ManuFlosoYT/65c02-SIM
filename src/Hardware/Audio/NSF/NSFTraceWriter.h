#pragma once

#include "Hardware/Audio/NSFRunner.h"

#include <string>

namespace Hardware::NSF {

class NSFTraceWriter {
public:
    [[nodiscard]] static bool WriteJson(const NSFRunResult& result, const std::string& outputPath);
};

}  // namespace Hardware::NSF
