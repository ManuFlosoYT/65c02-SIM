#pragma once

#include <charconv>
#include <cstddef>
#include <string_view>

namespace Hardware {

class ATCommandParser {
public:
    static inline std::string_view ParseQuotedParam(std::string_view cmd, size_t& pos) noexcept {
        size_t firstQuote = cmd.find('"', pos);
        if (firstQuote == std::string_view::npos) {
            return {};
        }
        size_t lastQuote = cmd.find('"', firstQuote + 1);
        if (lastQuote == std::string_view::npos) {
            return {};
        }
        pos = lastQuote + 1;
        return cmd.substr(firstQuote + 1, lastQuote - firstQuote - 1);
    }

    static inline bool TryParseIntParam(std::string_view cmd, size_t& pos, int& outValue) noexcept {
        size_t nextComma = cmd.find(',', pos);
        std::string_view slice = (nextComma != std::string_view::npos)
            ? cmd.substr(pos, nextComma - pos)
            : cmd.substr(pos);
        pos = (nextComma != std::string_view::npos) ? nextComma : cmd.size();
        while (!slice.empty() && (slice.front() == ' ' || slice.front() == '\t')) {
            slice.remove_prefix(1);
        }
        int parsed = 0;
        auto [ptr, ec] = std::from_chars(slice.data(), slice.data() + slice.size(), parsed);
        if (ec != std::errc{} || ptr == slice.data()) {
            return false;
        }
        outValue = parsed;
        return true;
    }

    static inline void SkipComma(std::string_view cmd, size_t& pos) noexcept {
        if (pos < cmd.size() && cmd[pos] == ',') {
            pos++;
        }
    }

    static inline int ParseIntParam(std::string_view cmd, size_t& pos) noexcept {
        int value = -1;
        TryParseIntParam(cmd, pos, value);
        return value;
    }
};

}  // namespace Hardware
