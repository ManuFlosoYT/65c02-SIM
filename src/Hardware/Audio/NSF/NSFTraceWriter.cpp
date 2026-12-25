#include "Hardware/Audio/NSF/NSFTraceWriter.h"

#include <cstddef>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <string>
#include <string_view>

namespace Hardware::NSF {

namespace {

void AppendEscapedJsonString(std::string& out, std::string_view input) {
    out.push_back('"');
    for (unsigned char ch : input) {
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20U || ch >= 0x7FU) {
                    constexpr std::string_view kHex = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(kHex[(ch >> 4U) & 0x0FU]);
                    out.push_back(kHex[ch & 0x0FU]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

}  // namespace

bool NSFTraceWriter::WriteJson(const NSFRunResult& result, const std::string& outputPath) {
    if (!result.success) {
        return false;
    }
    std::ofstream out(outputPath, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }

    constexpr size_t kChunkSize = 65536U;
    std::string buf;
    buf.reserve(kChunkSize + 512U);
    auto outIt = std::back_inserter(buf);
    auto flushIfNeeded = [&]() -> bool {
        if (buf.size() >= kChunkSize) {
            out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
            buf.clear();
            return out.good();
        }
        return true;
    };

    std::format_to(outIt,
                   "{{\n"
                   "  \"fps\": {:.6f},\n"
                   "  \"total_frames\": {},\n"
                   "  \"duration_sec\": {:.6f},\n"
                   "  \"stop_reason\": ",
                   result.fps, result.totalFrames, result.durationSec);
    AppendEscapedJsonString(buf, result.stopReason);
    std::format_to(outIt,
                   ",\n"
                   "  \"loop_start_frame\": {},\n"
                   "  \"loop_end_frame\": {},\n"
                   "  \"song_name\": ",
                   result.loopStartFrame, result.loopEndFrame);
    AppendEscapedJsonString(buf, result.songName);
    buf += ",\n  \"artist\": ";
    AppendEscapedJsonString(buf, result.artist);
    buf += ",\n  \"copyright\": ";
    AppendEscapedJsonString(buf, result.copyright);
    buf += ",\n  \"frames\": [\n";
    if (!flushIfNeeded()) {
        return false;
    }

    for (size_t i = 0; i < result.frames.size(); ++i) {
        const auto& rec = result.frames[i];
        std::format_to(outIt,
                       "    [{}, [{}, {}, {}, {}], [{}, {}, {}, {}], [{}, {}, {}, {}], [{}, {}, {}, {}]]{}",
                       rec.frameIndex,
                       rec.channels[0].volume, rec.channels[0].period, rec.channels[0].duty,
                       rec.channels[0].retrigger ? 1 : 0,
                       rec.channels[1].volume, rec.channels[1].period, rec.channels[1].duty,
                       rec.channels[1].retrigger ? 1 : 0,
                       rec.channels[2].volume, rec.channels[2].period, rec.channels[2].duty,
                       rec.channels[2].retrigger ? 1 : 0,
                       rec.channels[3].volume, rec.channels[3].period, rec.channels[3].duty,
                       rec.channels[3].retrigger ? 1 : 0,
                       (i + 1U < result.frames.size()) ? ",\n" : "\n");
        if (!flushIfNeeded()) {
            return false;
        }
    }

    buf += "  ]\n}\n";
    out.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    return out.good();
}

}  // namespace Hardware::NSF
