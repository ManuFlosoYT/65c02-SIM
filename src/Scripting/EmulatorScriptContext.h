#pragma once

#include "Scripting/Lang/HostContext.h"
#include <cstdint>
#include <optional>
#include <string_view>

namespace Hardware {

class CPU;
class Bus;

class EmulatorScriptContext {
public:
    EmulatorScriptContext() = default;
    EmulatorScriptContext(const CPU* cpu, const Bus* bus) noexcept : m_cpu(cpu), m_bus(bus) {}

    void SetContext(const CPU* cpu, const Bus* bus) noexcept {
        m_cpu = cpu;
        m_bus = bus;
    }

    [[nodiscard]] const CPU* GetCPU() const noexcept { return m_cpu; }
    [[nodiscard]] const Bus* GetBus() const noexcept { return m_bus; }

    [[nodiscard]] std::optional<int64_t> resolveVariable(std::string_view name) const noexcept;
    [[nodiscard]] static constexpr bool isIndexedSource(std::string_view name) noexcept {
        return name == "MEM" || name == "mem";
    }
    [[nodiscard]] int64_t readIndexed(std::string_view name, uint16_t address) const;

private:
    const CPU* m_cpu = nullptr;
    const Bus* m_bus = nullptr;
};

static_assert(System::Hardware::Scripting::Lang::HostContext<EmulatorScriptContext>);

}  // namespace Hardware
