#pragma once

#include "Scripting/EmulatorScriptContext.h"
#include "Scripting/Lang/Interpreter.h"

namespace System::Hardware::Scripting::Lang {
extern template class BasicInterpreter<::Hardware::EmulatorScriptContext>;
} // namespace System::Hardware::Scripting::Lang

namespace Hardware {

class EmulatorInterpreter : public System::Hardware::Scripting::Lang::BasicInterpreter<EmulatorScriptContext> {
public:
    using BasicInterpreter::BasicInterpreter;

    void setContext(const CPU* cpu, const Bus* bus) noexcept {
        hostContext().SetContext(cpu, bus);
    }
};

} // namespace Hardware
