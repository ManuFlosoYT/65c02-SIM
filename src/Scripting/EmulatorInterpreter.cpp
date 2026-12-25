#include "Scripting/EmulatorInterpreter.h"
#include "Scripting/Lang/InterpreterImpl.h"

namespace System::Hardware::Scripting::Lang {

template class BasicInterpreter<::Hardware::EmulatorScriptContext>;

} // namespace System::Hardware::Scripting::Lang
