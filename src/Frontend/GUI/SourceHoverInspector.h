#pragma once

#include <string>
#include <string_view>

namespace Backend {
class IEmulatorBackend;
}

namespace Control {
class SymbolTable;
}

namespace GUI {

class SourceHoverInspector {
public:
    [[nodiscard]] static std::string InspectWord(const Backend::IEmulatorBackend* backend,
                                                 const Control::SymbolTable& symbols,
                                                 std::string_view word);
};

}  // namespace GUI
