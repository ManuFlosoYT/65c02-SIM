# Hardware — Modular Core Architecture & Bus Subsystem

The hardware subsystem in **65c02-SIM** models a complete 8-bit personal computer architecture built around the Western Design Center (WDC) 65C02 microprocessor. Built in **modern C++23**, the architecture is decomposed into decoupled, highly cohesive modular engines managed by an overarching orchestrator façade.

---

## Architecture Overview

```mermaid
graph TB
    subgraph Frontend_and_Host ["Host / User Interface Layer"]
        GUI[ImGui / SDL3 Frontend]
        Script[ScriptEngine CLI / Headless]
        Debugger[Integrated Debugger & Profiler]
    end

    subgraph Core_Facade ["Core::Emulator (Central Façade)"]
        direction TB
        Emu[Emulator]
    end

    subgraph Core_Services ["Modular Core Subsystems"]
        Rig[HardwareRig<br/>Owned Hardware & Hot/Cold Layout]
        Kernel[ExecutionKernel<br/>GpuStepPolicy Dispatch & Batching]
        IRQCtrl[InterruptController<br/>Atomic IRQ / NMI Arbitration]
        Engine[EmulationEngine<br/>Worker Thread & IPS Scheduler]
        Config[SystemConfigurator<br/>Layout & Hardware Builder]
        RomLoader[RomImageLoader<br/>File & Memory Image Loading]
        SSM[SavestateManager / SavestateFormat<br/>SHA-256 State & TTD History]
        Bridge[SerialIOBridge<br/>Input FIFO & ACIA-ESP Bridge]
        LASampler[LogicAnalyzerSampler<br/>Bus & Pin Snapshot Capture]
    end

    subgraph Bus_Subsystem ["Hardware::Bus (64 KB Address Space)"]
        direction TB
        PT[Fast 256-Entry Page Table<br/>pageReadMap / pageWriteMap]
        DM[Two-Level BusDeviceTable<br/>PageDeviceEntry×256 + mixedPages]
        Mapper[BusAddressMapper<br/>Map Rebuild & Layout I/O]
        Telem[BusTelemetry<br/>Lazy CDL, Profiler & Decay Heatmap]
    end

    subgraph Hardware_Peripherals ["Physical & Virtual Peripherals"]
        CPU[Hardware::CPU<br/>WDC 65C02 CMOS Core]
        RAM[Hardware::RAM<br/>AlignedMemoryBuffer 32 KB]
        ROM[Hardware::ROM<br/>AlignedMemoryBuffer 32 KB]
        VIA[Hardware::VIA<br/>MOS 6522 Timers & I/O]
        ACIA[Hardware::ACIA<br/>MOS 6551 Serial UART]
        GPU[Hardware::GPU<br/>TripleBuffer&lt;VRAMBuffer&gt;]
        SID[Hardware::SID<br/>MOS 6581/8580 Sound]
        SD[Hardware::SDCard<br/>SPI + SDBlockStorage]
        ESP[Hardware::ESP8266<br/>Virtual Wi-Fi Modem]
        LCD[Hardware::LCD<br/>HD44780 + Seqlock Snapshot]
        Term[Console::TerminalSession<br/>Thread-Safe Terminal State]
    end

    GUI --> Emu
    Script --> Emu
    Debugger --> Emu

    Emu --> Rig
    Emu --> Engine
    Emu --> Config
    Emu --> RomLoader
    Emu --> SSM
    Engine --> Kernel
    Kernel --> Rig
    Kernel --> IRQCtrl
    Kernel --> LASampler
    Config --> Rig
    RomLoader --> Rig
    SSM --> Rig
    SSM --> Term
    Rig --> Bridge

    Kernel --> CPU
    CPU --> PT
    CPU --> DM
    PT --> RAM
    PT --> ROM
    Mapper --> PT
    Mapper --> DM
    DM --> VIA
    DM --> ACIA
    DM --> GPU
    DM --> SID
    DM --> SD
    DM --> ESP
    VIA -.->|"Port B Pins"| LCD
    Bridge <--> ACIA
    Bridge <--> ESP
    PT -.->|"Read/Write Access"| Telem
    DM -.->|"MMIO Access"| Telem
```

---

## The `Core::Emulator` Façade

The [`Core::Emulator`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/Emulator.h) class serves as the **unifying façade** for the entire emulation system. Rather than implementing execution scheduling, configuration parsing, or serialization directly, it aggregates specialized components and coordinates interactions between the user interface, scripting engine, and virtual hardware.

### Lifecycle Management

```cpp
Core::Emulator emulator;
std::string errorMsg;

// Load a 32 KB ROM binary or cartridge
if (emulator.Init("firmware.bin", errorMsg)) {
    emulator.Start();    // Spawns dedicated worker thread
}

// Runtime Execution Controls
emulator.Pause();        // Pauses execution deterministically
emulator.Resume();       // Resumes thread execution
emulator.Reset();        // Performs hardware cold reset
emulator.Stop();         // Joins emulation thread and terminates
```

### Component Delegation Matrix

| Concern | Delegated Subsystem | Description |
| :--- | :--- | :--- |
| **Hardware Ownership & Layout** | `Core::HardwareRig` | Owns CPU, peripherals, bus, breakpoints, and profiling state with `alignas(64)` cache-line isolation between hot emulation scalars and UI atomics (zero `friend` declarations across `src/Hardware/`). |
| **Instruction Stepping & Batching** | `Core::ExecutionKernel` | Runs policy-specialized `StepInternal<Debug, CycleAccurateMode, Policy>` via `GpuStepPolicy` (`NoGpuPolicy`, `StandardGpuPolicy`, `MicroDosGpuPolicy`) and `ProcessBatch`, with bulk-skip for `remainingCycles > 0`, `WAI`, and `StandardGpuPolicy::TrySkipDrawing`. |
| **Interrupt Arbitration** | `Core::InterruptController` | Coordinates atomic `pendingIRQ`, `pendingNMI`, and `pendingInterruptAny` flags and services CPU IRQ/NMI transitions. |
| **Worker Thread & Throttling** | `Core::EmulationEngine` | Controls the dedicated execution thread, slice timing, and IPS clock rate. |
| **Hardware Configuration** | `Core::SystemConfigurator` | Configures memory maps, mounts disk images, and binds devices. |
| **ROM & Image Loading** | `Core::RomImageLoader` | Loads binaries/cartridges from file or memory spans and arms `BinaryFileWatcher`. |
| **Save States & Rewind** | `Core::SavestateManager` & `Core::SavestateFormat` | Orchestrates SHA-256 `SIM65C02SST` file/buffer serialization and circular XOR delta history. |
| **Serial Input/Output** | `Core::SerialIOBridge` | Thread-safe input FIFO, baud rate throttling, and ACIA/ESP bridging. |
| **Bus Mapping & Layout I/O** | `Hardware::BusAddressMapper` | Rebuilds `pageReadMap`/`pageWriteMap` and `deviceMap`, and serializes `DeviceRegistration` entries. |
| **Address Constants & Types** | `Hardware::MemoryMap.h` | Shared `Byte`/`Word`, MMIO register addresses, and `DefaultMap` ranges without pulling in `Bus.h`. |
| **Aligned Memory Backing** | `Hardware::AlignedMemoryBuffer` | Shared 64-byte-aligned owning buffer with `SaveState`/`LoadState` used by `RAM` and `ROM`. |
| **Lock-Free Primitives** | `Hardware::Seqlock`, `Hardware::TripleBuffer<T>`, `Hardware::SPSCQueue<T, N>` | Reusable wait-free/lock-free cross-thread synchronization for snapshots (`LCD`, `SID`), frames (`GPU` with out-of-line `std::unique_ptr<TripleBuffer<VRAMBuffer>>`), and queues. `TripleBuffer` aligns slots to 64 B and publishes `producerVersion` with `store(release)`; `Seqlock` yields via `std::this_thread::yield()` under contention. |
| **Platform Hooks** | `Hardware::Platform` (`HardwarePlatform.h`) | Link-time TU-selected host utilities (`_Default.cpp` / `_Wasm.cpp`, zero `#ifdef TARGET_WASM`). |
| **Terminal State** | `Console::TerminalSession` | Owns `TerminalBuffer`, `AnsiVt100Parser`, and `sessionMutex` as an `ISerializable` session (`Console::DefaultSession()`). |
| **Subroutine Profiling** | `Hardware::SubroutineProfiler` | Call-graph, cycle timing, and page-cross penalty tracing. |
| **Logic Analysis** | `Hardware::LogicAnalyzer` & `Core::LogicAnalyzerSampler` | Cycle-by-cycle signal transition logging sampled from `HardwareRig` pins. |

---

## Multithreaded `EmulationEngine`

Execution runs decoupled from the GUI rendering loop on an independent `std::thread`. This guarantees that simulator clock timing remains rock-solid regardless of frontend frame rates (V-Sync, window resizing, or UI load).

### Time-Slice Scheduler & IPS Throttling

The engine achieves accurate instruction-per-second (IPS) pacing through a **10-millisecond time-slice scheduler** (`ThreadLoop` in [`EmulationEngine.cpp`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/EmulationEngine.cpp)):

```cpp
int sliceDurationMs = 10;
double targetPerSlice = (double)currentTargetIPS / (1000.0 / sliceDurationMs);

instructionAccumulator += targetPerSlice;
int instructionsPerSlice = (int)instructionAccumulator;
instructionAccumulator -= instructionsPerSlice;

const auto sliceStart = std::chrono::high_resolution_clock::now();
const SliceResult slice = EmulateSlice(instructionsPerSlice);
const auto sliceEnd = std::chrono::high_resolution_clock::now();
```

- **Target IPS**: Controlled with `SetTargetIPS(int ips)`. Standard frequency is 1 MHz (`1'000'000`), but it can be set anywhere from 1 Hz up to 100+ MHz (or uncapped turbo mode).
- **Instruction Accumulator**: Fractional instruction counts are accumulated across slices, preventing cumulative drift.
- **Dynamic Sleep vs. Yield**: If the slice finishes ahead of wall-clock deadline (`sleepCheckTime < nextSliceTime`), the worker sleeps via `std::this_thread::sleep_until()`. If execution lags behind, it yields to prevent thread starvation and logs latency via `SchedulerTelemetry`.

### Lock-Free Telemetry (`SchedulerTelemetry`)

[`Core::SchedulerTelemetry`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SchedulerTelemetry.h) exposes live per-second performance counters (`RuntimeStats`) to the UI thread without blocking `EmulationEngine`:
- **Seqlock Protocol**: `CommitSecond()` increments `alignas(64) std::atomic<uint32_t> seq` to an odd value with a release fence before updating atomic metrics and stores `s + 2U` with `std::memory_order_release` when done. `Snapshot()` loops on `seq` (retrying if odd or changed across an acquire fence) to obtain a tear-free `RuntimeStats` snapshot.
- **False-Sharing Isolation**: Per-batch accumulators (`batchDurationThisSecond`, `batchCyclesThisSecond`, `batchesThisSecond`) reside on a separate `alignas(64)` cache line so UI `Snapshot()` reads never invalidate emulation-thread batch updates.

### Batch Execution Pipeline

Calling `Step()` in a tight loop across millions of instructions incurs excessive function call overhead. Inside `EmulateSlice()`, instructions are dispatched in batches of up to **500,000 instructions** (`ProcessBatch`):

```cpp
int Emulator::ProcessBatch(int count, bool hooks, bool hasBreakpoints,
                           bool hasComplex, int& batchInstructions,
                           uint64_t& batchCpuCycles, uint64_t& batchGpuCycles,
                           int& stopCode);
```

- **Compile-Time `GpuMode` Dispatch**: `Emulator::ProcessBatch` (and `Emulator::Step<Debug>()`) specializes execution on `Emulator::GpuMode` (`None`, `Standard`, `MicroDos`) and `cycleAccurate` via `ProcessBatchImpl<Mode, CycleAccurateMode>` (`StepInternal<Debug, CycleAccurateMode, Mode>`), eliminating runtime GPU pointer indirection and mode branching inside the inner loop. Headless/scripted callers can also execute slices directly via `Emulator::StepBatch` / `IEmulatorBackend::StepBatch`.
- **Unhooked, Bulk-Skip & Idle Fast Paths**: When active hooks (debugger breakpoints, watchpoints, CDL logging) are absent, `ProcessBatchImpl` executes the unhooked register-local fast path without double peripheral clocking. `ExecutionKernel` bulk-skips remaining `remainingCycles > 0`, `WAI` wait intervals, and in `GpuMode::Standard`, delegates active-scanline skipping to `StandardGpuPolicy::TrySkipDrawing` (including active SID clocking via `SID::ClockBatch`). In `MicroDosGpuPolicy`, `MicroDosGPU` stores `extraRam` out-of-line (`std::unique_ptr`) and gates mouse timing with branchless `MouseBlankingArbiter::NeedsClock(bool)`.
- If a breakpoint, watchpoint, or processor stop instruction (`STP`) triggers, `ProcessBatch` halts early and returns the exact stopping code.

### Safe Mutation Barrier

To allow the GUI thread to read or mutate emulator state (e.g., injecting a cartridge, modifying memory in the hex editor, capturing a savestate) without race conditions:

```cpp
void EmulationEngine::WaitUntilSafeToMutate() {
    if (!running || std::this_thread::get_id() == emulatorThread.get_id()) {
        paused = true;
        isActuallyPaused = true;
        return;
    }
    if (!paused) {
        Pause();
    }
    while (!isActuallyPaused.load(std::memory_order_acquire)) {
        if (!running) return;
        std::this_thread::yield();
    }
}
```

The calling thread signals pause and spins lightly until `isActuallyPaused` is asserted by the worker thread loop, guaranteeing an immutable memory snapshot.

---

## Hardware Configuration (`SystemConfigurator`)

The [`SystemConfigurator`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SystemConfigurator.h) dynamically constructs the memory layout and sets up peripheral attachments.

### Dynamic Cartridge vs. Default Layout

When loading a program:
1. **Cartridge Layout (`.65c`)**: If a cartridge defines custom bus devices in its metadata, `RegisterCartridgeLayout()` iterates over the defined memory segments and registers them into the bus.
2. **Default Layout**: If no cartridge is loaded, `RegisterDefaultLayout()` initializes the classic Ben Eater extended memory map:
   - RAM: `$0000`–`$7FFF` (32 KB)
   - ROM: `$8000`–`$FFFF` (32 KB)
   - ACIA: `$5000`–`$5003`
   - VIA: `$6000`–`$600F`
   - ESP8266: `$5004`–`$5007`
   - SD Card: `$5008`–`$500B`
   - SID: `$4800`–`$481F`
   - GPU: `$2000`–`$3FFF` (overlapping RAM when GPU is enabled)

### Automatic Asset Attachment

- **VRAM Initialization**: Cartridges with embedded graphics (`.vramData`) have their contents automatically copied to GPU memory via `LoadCartridgeVRAMIfPresent()`.
- **Disk Image Mounting**: Cartridges with an embedded `.sd` image or standalone binaries with an adjacent `.sd` file are mounted automatically into `Hardware::SDCard`.
- **VIA Port B Callback & Cached `lcdEnabled`**: Attaches a lambda callback to VIA Port B to forward LCD control commands (`HandleVIAPortB`). `SystemConfigurator` caches `emu.lcdEnabled` during layout setup (resetting it to `false` in `SetupHardware` and setting it to `true` when the LCD virtual device is mapped), avoiding per-write bus device lookups.

---

## Serial I/O Bridge (`SerialIOBridge`)

The [`SerialIOBridge`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SerialIOBridge.h) handles communication between host input devices and serial peripherals:

```cpp
class SerialIOBridge {
    static constexpr size_t BUFFER_SIZE = 4096;
    std::array<char, BUFFER_SIZE> inputBuffer{};
    size_t head = 0, tail = 0, count = 0;
    mutable std::mutex bufferMutex;
    alignas(64) std::atomic<uint8_t> pendingFlags{0};

    alignas(64) int baudDelay = 0;
    int cachedBaudRate = 0, cachedTargetIps = 0, cachedFrameBits = 0, cachedBaudDelay = 0;
};
```

1. **Fixed 4096-Byte Ring Buffer & Packed Pending Flags**: GUI keypresses (`InjectKey`, `InjectText`) push into a zero-allocation 4096-byte circular array (`BUFFER_SIZE = 4096`, indexed via bitmask `(idx + 1U) & (BUFFER_SIZE - 1U)`) guarded by `bufferMutex`. The hot step loop checks `HasPendingInput(const Hardware::ESP8266& esp8266)` inline via a single `alignas(64)` 1-byte atomic (`pendingFlags`, relaxed load) rather than separate boolean atomics, avoiding calls into `ProcessSerialInput` when idle.
2. **Cached Baud Rate Throttling**: The 65C02 CPU reads characters from ACIA at simulated bus speeds; pushing characters too fast causes firmware buffer overruns. `SerialIOBridge` caches `cachedBaudDelay` (`(ips * frameBits) / baudRate`) and only recomputes it when `targetIps`, `baudRate`, or `frameBits` changes, isolating `baudDelay` on its own `alignas(64)` cache line away from `bufferMutex` and `hasInput`.
3. **ACIA <-> ESP8266 Bridge**: When enabled (`SetACIAESPBridge(true)`), serial characters emitted by ACIA are routed directly into the virtual ESP8266 modem, while incoming ESP8266 bytes are pulled one byte at a time via `ESP8266::TryPopRxByte()` with `RDRF` virtual flow control (`acia.CanReceive()`) and `baudDelay` frame pacing to prevent 6551 receiver overruns during large network transfers or CPU interrupts.

---

## Memory Bus Architecture (`Hardware::Bus`)

The [`Hardware::Bus`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Bus.h) class orchestrates the entire 16-bit address space (65,536 bytes) with high performance and zero unnecessary abstractions.

```
+-------------------------------------------------------------------+
|                     64 KB Address Space                           |
+-------------------------------------------------------------------+
| 0x0000 - 0x7FFF | RAM (32 KB)                                     |
|   0x2000-0x3FFF |   [Overlaid by GPU VRAM when GPU enabled]       |
| 0x4800 - 0x481F | SID Sound Synthesizer                           |
| 0x5000 - 0x5003 | ACIA Serial UART                                |
| 0x5004 - 0x5007 | ESP8266 Virtual Modem                           |
| 0x5008 - 0x500B | SD Card SPI Storage                             |
| 0x6000 - 0x600F | VIA Parallel I/O & Timers                       |
| 0x8000 - 0xFFFF | ROM (32 KB, Read-Only)                          |
|   0xFFFA-0xFFFB |   NMI Vector                                    |
|   0xFFFC-0xFFFD |   RESET Vector                                  |
|   0xFFFE-0xFFFF |   IRQ / BRK Vector                              |
+-------------------------------------------------------------------+
```

### The Fast 256-Entry Page Table

Traditional emulators query a map or vector on every byte read/write. In 65c02-SIM, the bus implements a **direct-mapped 256-entry Page Table** (`pageReadMap` and `pageWriteMap`):

- The 64 KB memory space is divided into 256 pages of 256 bytes each (`addr >> 8`).
- During `RebuildDeviceMap()`, the bus examines each page. If all 256 bytes of a page belong to a single device that provides contiguous raw memory via `IBusDevice::GetRawMemory()` (such as RAM or ROM), the bus caches the direct host pointer:

```cpp
// Bus.cpp: UpdateCache()
if (pageIsUniform) {
    Byte* rawPtr = firstDevice->GetRawMemory();
    Byte* memoryBase = rawPtr + baseOffset;

    pageReadMap[page] = memoryBase;
    if (!firstDevice->IsReadOnly()) {
        pageWriteMap[page] = memoryBase;
    }
}
```

#### Fast-Path Single-Cycle Reads & Writes

When the CPU reads or writes memory without active debug hooks:

```cpp
template <bool Debug>
inline Byte Bus::Read(Word address) {
    if constexpr (Debug) {
        telemetry.LogRead(address);
    }

    // FAST PATH: Direct raw pointer lookup
    if (Byte* memoryBase = pageReadMap[address >> 8]) [[likely]] {
        return memoryBase[address & 0xFFU];
    }

    // FALLBACK PATH: MMIO peripheral dispatch
    const auto& slot = deviceMap[address];
    if (slot.device != nullptr) {
        return slot.device->Read(slot.offset);
    }
    return 0;
}
```

- **99%+ of memory operations** (RAM variables, zero page, stack, ROM instructions) resolve with a single pointer addition and dereference (`memoryBase[address & 0xFF]`).
- **Two-Level `BusDeviceTable`**: Instead of a flat 65,536-entry `deviceMap` (~1 MB), the fallback table uses `BusDeviceTable` with 256 `PageDeviceEntry` descriptors (16 B × 256) and on-demand `mixedPages` of 4-byte `CompactBusSlot` entries (`static_assert(sizeof(CompactBusSlot) == 4)`), shrinking typical footprint to ~7 KB while resolving uniform MMIO pages in one lookup.
- **Read-Only Protection**: For ROM pages, `pageWriteMap[page]` is set to `nullptr`. Any write attempt to ROM bypasses the fast path and is silently ignored or intercepted by the fallback table without corrupting memory.
- **1-Byte Active Hooks Gate (`activeHooksMask`)**: `Bus` gates write/debug hooks with a single 1-byte relaxed atomic `activeHooksMask` before consulting `watchpointTarget` or telemetry.
- **64-Byte Cache-Line Alignment & Hot-First `Bus` Layout**: `HardwareRig` aligns its hot `cpu`, `interrupts`, `via`, `acia`, `serialBridge`, and `sid` members on 64-byte boundaries (`alignas(64)`), isolating hot emulation scalars from UI atomics. Inside [`Hardware::Bus`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Bus.h), the hot `alignas(64)` `pageReadMap` and `pageWriteMap` arrays (and `watchpointTarget`/`activeHooksMask`) are placed before the `BusDeviceTable`, `registeredDevices`, and `telemetry` fields to keep fast-path lookups on the leading cache lines. [`Hardware::RAM`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Memory/RAM.h) and [`Hardware::ROM`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Memory/ROM.h) both delegate their 32 KB backing storage to [`Hardware::AlignedMemoryBuffer`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Memory/AlignedMemoryBuffer.h) (`std::align_val_t{64}`).

### Device Registration & Conflict Resolution

Peripherals implement the [`IBusDevice`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/IBusDevice.h) interface:

```cpp
class IBusDevice : public ISerializable {
public:
    virtual std::string GetName() const = 0;
    virtual Byte Read(Word offset) = 0;
    virtual void Write(Word offset, Byte data) = 0;
    virtual Byte ReadDirect(Word offset) const { return 0; }
    virtual void WriteDirect(Word offset, Byte data) {}
    virtual Byte* GetRawMemory() { return nullptr; }
    virtual size_t GetRawMemorySize() const { return 0; }
    virtual bool IsReadOnly() const { return false; }
};
```

Devices are registered into the bus with address boundaries:

```cpp
bus.RegisterDevice(0x6000, 0x600F, &via, true, true);
```

1. **Collision Checking**: Unless `ignoreCollision` is true, registering overlapping memory regions causes `RebuildDeviceMap()` to throw `std::runtime_error`, preventing accidental address decoding conflicts in custom cartridges.
2. **Prioritized Overlay**: Devices registered with `ignoreCollision = true` (e.g., MMIO registers that puncture RAM ranges) overwrite earlier registrations in the secondary `deviceMap`.

### Virtual Devices

Peripherals that do not possess dedicated address lines on the physical memory bus—such as the **LCD** (which is controlled via VIA Port B pins) or internal controllers—are registered via:

```cpp
bus.RegisterVirtualDevice(&lcd, true);
```

Virtual devices:
- Do not participate in address decoding or collision detection (`startAddress = 0, endAddress = 0, isVirtual = true`).
- Appear in the GUI debugger's Memory Layout window.
- Participate in state serialization and queryable enabled status.

### Direct Watchpoint Target & Atomic Breakpoint Bitmasks

Instead of invoking type-erased `std::function` callbacks on every write, [`Hardware::Bus`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Bus.h) holds a direct pointer `Hardware::BreakpointManager* watchpointTarget` configured via `SetWatchpointTarget(target)`:

```cpp
if constexpr (Debug) {
    lastAddress = address;
    lastData = data;
    lastRw = false;
    if (watchpointTarget != nullptr) {
        watchpointTarget->NotifyWrite(address, data);
    }
}
```

Inside [`Hardware::BreakpointManager`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/BreakpointManager.h), hot read-mostly state is `alignas(64)`-isolated from `bpMutex` and mutated vectors, maintaining two **1024-word atomic bitmasks** (`std::array<std::atomic<uint64_t>, 1024> pcBreakpointMask` and `watchpointWriteMask`) covering the full 64 KB address space (64 addresses per `uint64_t`). PC breakpoints and write watchpoints are gated independently, watchpoint hits are signaled lock-free, and conditional expressions compile into an RPN bytecode evaluator (in `BreakpointConditionEvaluator`). Both `IsPCBreakpoint(address)` and `NotifyWrite(address, value)` check `(mask[address >> 6].load(std::memory_order_relaxed) & (1ULL << (address & 63U))) != 0` lock-free in O(1), acquiring `bpMutex` only on matching addresses or complex condition expressions.

For debugger symbol and source lookups, [`SymbolTable`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/SymbolTable.h) builds dense `std::deque`-indexed lookup tables and releases temporary parsed `spans`/`segs`/`spanIds` after loading, while [`SourceCodeCache`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/SourceCodeCache.h) guards cached source files with a mutex for safe concurrent access.

---

## Telemetry, CDL & Profiling Subsystems

The [`BusTelemetry`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/BusTelemetry.h) structure aggregates profiling and instrumentation metrics lazily (zero heap allocation and zero overhead when disabled):

### Code-Data-Log (CDL) Engine

The CDL engine lazily allocates a 64 KB bitfield array (`std::unique_ptr<std::array<uint8_t, BUS_SIZE>> cdlMap`) on first use, categorizing how each byte of memory has been accessed by the CPU:

```cpp
enum CDLFlags : uint8_t {
    CDL_NONE       = 0,
    CDL_OPCODE     = 1 << 0,  // Byte was fetched as instruction opcode
    CDL_DATA       = 1 << 1,  // Byte was accessed as data operand
    CDL_ZP_POINTER = 1 << 2,  // Byte was read as Zero Page indirect pointer
    CDL_OPERAND    = 1 << 3,  // Byte was fetched as instruction parameter
};
```

- When the CPU executes `FetchOpcode<true>()`, it calls `bus.LogCDL(PC, CDL_OPCODE)`.
- When fetching parameters or reading zero-page pointers, the corresponding bits are set.
- The debugger uses the CDL map to generate perfect disassemblies, distinguishing executable code from embedded lookup tables.

### Memory Access Profiler

When enabled, `profilerData` (`std::unique_ptr<ProfilerData>`) lazily allocates flat 64K 32-bit integer arrays separated by 64-byte set-alias padding (`pad1`, `pad2`) between `counts`, `readCounts`, and `writeCounts`:
- `profilerReadCounts`: Number of reads per address.
- `profilerWriteCounts`: Number of writes per address.
- `profilerCounts`: Combined access frequency.

Data is accessible via `bus.GetProfilerCounts()` and displayed in the Memory Profiler window as real-time bar graphs and hot-spot tables.

### Real-Time Heatmaps with Exponential Decay

To visualize instantaneous memory activity, the bus lazily allocates atomic heat tables (`readHeat`, `writeHeat`) gated by atomic enable flags and tracked with a 256-bit `dirtyHeatPages` bitset (`std::array<std::atomic<uint64_t>, 4>`), so decay skips untouched pages:
- Accessing an address sets its atomic heat value to `255` and marks its page bit in `dirtyHeatPages`:
  ```cpp
  heatmapData->readHeat[address].store(255, std::memory_order_relaxed);
  MarkHeatPageDirty(address);
  ```
- Periodically, the GUI thread calls `bus.DecayHeatmap(amount)` (typically `amount = 2` or `4`), decaying only dirty pages toward `0`.
- Cells are rendered in the Hex Editor with color-coded luminescence (e.g., bright green for reads, bright red for writes), visually exposing stack activity, zero-page variables, and loop buffers.

### Lock-Free Logic Analyzer (`LogicAnalyzer`)

[`Hardware::LogicAnalyzer`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/LogicAnalyzer.h) captures cycle-by-cycle bus and peripheral pin states (`LogicSample`, 16 bytes each) into a lazily allocated (`EnsureAllocated()`) lock-free 4096-entry (64 KB) circular buffer (`BUFFER_SIZE = 4096`, power-of-two masked):
- **Producer Publication (`RecordSample`)**: Writes `buffer[idx & (BUFFER_SIZE - 1)]` first, then advances `alignas(64) std::atomic<uint64_t> writeIndex` with `std::memory_order_release` (`frozen` sits on its own `alignas(64)` cache line).
- **Consumer Snapshot (`CopyRecentSamples`)**: Loads `writeIndex` with `std::memory_order_acquire` and copies up to `out.size()` recent samples into `std::span<LogicSample> out` via at most two contiguous `std::copy_n` slices across the ring wraparound.

### Shared Zero-Overhead Core Headers (`Hardware/Core/`)

To eliminate duplicated constants and helpers across `Hardware`, `Scripting`, `Frontend`, and `MinimalNSFRunner` without adding runtime overhead or extra `.cpp` entries to `MinimalNSFRunnerSources.cmake`, the core provides three header-only utilities:

- [`HardwareConstants.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/HardwareConstants.h): `constexpr` single source of truth for bus/CPU geometry (`kBusSize`, `kPageSize`, `kPageCount`, `kCacheLineSize`, `kVectorNMI`/`Reset`/`IRQ`, `kStackBase`, `kDefaultCpuClockHz`, `kMaxInstructionCycles`, `kMaxExecutionBatchSize`), `VideoConstants::*`, `SidConstants::*`, `kSectorSize`/`kSectorShift`, `kSdMountSentinel`, `kSavestateMagic`, and `kInitialRewindBufferCapacity`.
- [`ByteUtils.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/ByteUtils.h): `constexpr` / `[[gnu::always_inline]]` primitives for `MakeWord`, LE/BE read/write/append, hex digits/formatting, locale-free ASCII trimming and case conversion, `std::from_chars`-based `ParseInteger`/`ParseHex`, `EncodeUtf8`, and `Fnv1a32`.
- [`FileUtils.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/FileUtils.h): cold-path `ReadBinaryFile`, `ReadTextFile`, `WriteBinaryFile`, and `WriteTextFile` (single allocation, no intermediate `vector<char>` copies).
- [`VIAConstants.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Comm/VIAConstants.h): circular-include-free bitmask constants shared across `VIA`, `VIATimer1`, `VIATimer2`, `VIAShiftRegister`, and `VIAControlLines`.

### Lock-Free SPSC Ring Buffer (`SPSCQueue`)

[`Hardware::SPSCQueue<T, N>`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/SPSCQueue.h) provides wait-free single-producer/single-consumer queuing (e.g., audio/event streaming):
- **Cache-Line Isolation**: Places `tail` + `cachedHead`, `head` + `cachedTail`, and `buffer` on separate `alignas(64)` cache lines to eliminate false sharing, using `cachedHead`/`cachedTail` to avoid cross-core atomic loads on the common path.
- **Power-of-2 Bitmasking**: `next_index()` selects `(idx + 1) & (N - 1)` at compile time via `if constexpr (std::has_single_bit(N))` (falling back to `(idx + 1) % N` otherwise).

---

## Default MMIO Register Reference

| Address | Register | Peripheral | Function |
| :--- | :--- | :--- | :--- |
| `0x4800`–`0x481F` | `SID_REGS` | SID 6581 | Voice 1–3 frequencies, pulse widths, control, ADSR, filter modes, volume |
| `0x5000` | `ACIA_DATA` | ACIA 6551 | Transmit / Receive serial data byte |
| `0x5001` | `ACIA_STATUS` | ACIA 6551 | Parity, overrun, framing, TX ready, RX full, IRQ status |
| `0x5002` | `ACIA_CMD` | ACIA 6551 | Command register: DTR, interrupt control, parity mode |
| `0x5003` | `ACIA_CTRL` | ACIA 6551 | Control register: Baud rate select, word length, stop bits |
| `0x5004`–`0x5007` | `ESP_REGS` | ESP8266 | Command, data, status, and network configuration registers |
| `0x5008` | `SD_CTRL` | SD Card | SPI chip select, transfer trigger, status |
| `0x5009` | `SD_DATA` | SD Card | SPI byte transfer data register |
| `0x6000` | `PORTB` | VIA 6522 | Bidirectional 8-bit Port B (drives LCD data/control pins) |
| `0x6001` | `PORTA` | VIA 6522 | Bidirectional 8-bit Port A |
| `0x6002` | `DDRB` | VIA 6522 | Data Direction Register B |
| `0x6003` | `DDRA` | VIA 6522 | Data Direction Register A |
| `0x6004`–`0x6005` | `T1C_L / T1C_H`| VIA 6522 | Timer 1 Counter Low / High bytes |
| `0x6006`–`0x6007` | `T1L_L / T1L_H`| VIA 6522 | Timer 1 Latch Low / High bytes |
| `0x6008`–`0x6009` | `T2C_L / T2C_H`| VIA 6522 | Timer 2 Counter Low / High bytes |
| `0x600A` | `VIA_SR` | VIA 6522 | Serial Shift Register |
| `0x600B` | `ACR` | VIA 6522 | Auxiliary Control Register (Timer & Shift Register modes) |
| `0x600C` | `PCR` | VIA 6522 | Peripheral Control Register (Handshake and interrupt control) |
| `0x600D` | `IFR` | VIA 6522 | Interrupt Flag Register |
| `0x600E` | `IER` | VIA 6522 | Interrupt Enable Register |
| `0x600F` | `ORA_NH` | VIA 6522 | Output Register A with No Handshake |
