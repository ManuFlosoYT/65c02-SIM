# Save States & Time-Travel Debugging (TTD)

The save-state and time-travel debugging system in **65c02-SIM** provides deterministic, instantaneous state preservation and bidirectional execution history. Built using **modern C++23**, the system combines a strict component serialization protocol, SHA-256 cryptographic integrity verification, and a high-performance circular snapshot buffer with dynamic XOR delta compression.

**Primary Files:**
- Manager: [`src/Hardware/Core/Emulator/SavestateManager.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateManager.h) / [`.cpp`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateManager.cpp)
- Wire Format: [`src/Hardware/Core/Emulator/SavestateFormat.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateFormat.h) / [`.cpp`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateFormat.cpp)
- Rewind Buffer: [`src/Hardware/Core/Emulator/RewindHistoryBuffer.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/RewindHistoryBuffer.h) / [`.cpp`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/RewindHistoryBuffer.cpp)
- Interface: [`src/Hardware/Core/ISerializable.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/ISerializable.h)
- Serializer: [`src/Hardware/Core/BinarySerializer.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/BinarySerializer.h)
- Cryptography: [`src/Hardware/Core/SHA256.h`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/SHA256.h)

---

## Architecture Overview

```mermaid
graph TD
    subgraph Trigger_Sources ["Save / Rewind Triggers"]
        UI[GUI Menu: Save/Load State]
        StepBack[Debugger: Step Back Button]
        Slice[EmulationEngine Slice Tick: Periodic Snapshot]
        PreStep[Debugger Single Step: CapturePreStepSnapshot]
    end

    subgraph Synchronization ["Thread Safety Barrier"]
        Barrier[Emulator::WaitUntilSafeToMutate]
    end

    subgraph Serialization_Pipeline ["Serialization Pipeline"]
        CompList["Component Vector: Bus, CPUSerializable, RAM, ROM, VIA, SID, ACIA, SD, ESP, LCD, GPU, Console"]
        Internal["Emulator Internal State: Baud, IPS, Cycles, Input Buffer"]
        PayloadStream["Binary Stream: scratchBuffer / Payload + Zero-Copy Span Reader"]
    end

    subgraph Storage_and_Verification ["Storage & Integrity Validation"]
        DiskFile["Binary .state File on Disk"]
        SHA["Dual SHA-256 Checksums: Payload Hash + Metadata Hash"]
        RewindBuf["RewindHistoryBuffer: Fixed 600-Slot Circular Array"]
        XOR["64-bit XOR Delta Compression Engine"]
    end

    UI --> Barrier
    StepBack --> Barrier
    Slice --> Barrier
    PreStep --> Barrier

    Barrier --> CompList
    CompList --> PayloadStream
    Internal --> PayloadStream

    PayloadStream --> SHA --> DiskFile
    PayloadStream --> XOR --> RewindBuf
```

---

## The `ISerializable` Interface & C++23 Binary Serializer

Every physical peripheral, memory unit, and internal controller implements the [`ISerializable`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/ISerializable.h) interface:

```cpp
class ISerializable {
public:
    virtual ~ISerializable() = default;
    virtual bool SaveState(std::ostream& out) const = 0;
    virtual bool LoadState(std::istream& inStream) = 0;
};
```

Low-level primitives and trivially copyable structs are serialized via [`Hardware::BinarySerializer`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/BinarySerializer.h) using modern C++23 type traits and `std::bit_cast`:

```cpp
template <typename T>
inline void Serialize(std::ostream& out, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be serialized");
    out.write(std::bit_cast<const char*>(&value), sizeof(T));
}

template <typename T>
inline void Deserialize(std::istream& inputStream, T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be deserialized");
    inputStream.read(std::bit_cast<char*>(&value), sizeof(T));
}
```

Strings and dynamic vectors are encoded with an explicit 32-bit length prefix and checked against a 16 MB safety limit to prevent allocation attacks on corrupted files.

### Hardware Component Serialization Sequence

When serializing machine state, [`SavestateManager`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateManager.cpp) builds the 13-element component list via `MakeComponents(rig, cpuAdapter)` — wrapping the non-virtual `Hardware::CPU` in the file-local `CPUSerializable` adapter and referencing the terminal directly via `Console::DefaultSession()` (`Console::TerminalSession`) — and hands it to [`SavestateFormat`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateFormat.cpp) in strict deterministic order:

| Step | Component | Class | Contents Serialized |
| :---: | :--- | :--- | :--- |
| **1** | **Memory Bus** | `Hardware::Bus` | Registered device list count, address boundaries (`startAddress`, `endAddress`), device names, `enabled`, `ignoreCollision`. |
| **2** | **CPU Core** | `Hardware::CPU` (`CPUSerializable`) | Registers (`PC`, `SP`, `A`, `X`, `Y`), Status byte (`GetStatus()`), `isInit`, `waiting`, `remainingCycles`, `cycleAccurate`, `cycleCount`. |
| **3** | **RAM** | `Hardware::RAM` | Complete 32 KB raw SRAM memory buffer (`0x0000`–`0x7FFF`). |
| **4** | **ROM** | `Hardware::ROM` | Complete 32 KB raw ROM memory buffer (`0x8000`–`0xFFFF`). |
| **5** | **VIA 6522** | `Hardware::VIA` | Port A & B I/O data, Data Direction Registers (`DDRA`, `DDRB`), Timers T1/T2 counters and latches, Shift Register (`SR`), `ACR`, `PCR`, `IFR`, `IER`. |
| **6** | **SID 6581** | `Hardware::SID` | Voice 1–3 oscillator frequencies, pulse widths, waveforms, ADSR state machines, filter cutoff/resonance/modes, master volume. |
| **7** | **ACIA 6551** | `Hardware::ACIA` | Data register, Status register, Command register, Control register, internal RX/TX FIFOs, baud clocks. |
| **8** | **SD Card** | `Hardware::SDCard` | SPI command state machine, active block address, data token buffer, transfer status, mounted image path. |
| **9** | **ESP8266** | `Hardware::ESP8266` | Virtual AT modem state, connection pool, TCP/IP socket mappings, command buffer, response FIFOs. |
| **10**| **LCD Display**| `Hardware::LCD` | 16×2 character DDRAM buffer, CGRAM custom characters, cursor position, display on/off and shift modes. |
| **11**| **GPU** | `Hardware::GPU` | 7.5 KB VRAM buffer (`$2000`–`$3DFF`), raster beam coordinates, color palette registers, render flags. |
| **12**| **MicroDOS GPU**| `Hardware::MicroDosGPU`| 80×25 text buffer, attribute matrix, cursor position, hardware font bank. |
| **13**| **Console** | `Console::TerminalSession` (`Console::DefaultSession()`) | Cursor/color state, scrollback history, and bulk-buffered `screen` / `altScreen` cell grids (13-byte packed wire format per cell). |

- **Bulk-Buffered `TerminalBuffer` Serialization**: In [`TerminalBuffer.cpp`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/TerminalBuffer.cpp), `SaveState()` and `LoadState()` pack/unpack each cell's 13-byte wire layout (`kSerializedCellSize = 13`: 4-byte `codepoint`, 4-byte `fg`, 4-byte `bg`, 1-byte `attributes`) into a single contiguous staging buffer (`std::vector<char> gridBuf(kSerializedGridBytes)`) and execute one `out.write` / `inputStream.read` per grid (`screen` and `altScreen`), eliminating thousands of per-field stream calls while preserving exact binary wire compatibility.

### Zero-Copy Span Deserialization & Reusable Snapshot Buffer

[`SavestateFormat`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateFormat.cpp) owns the `SIM65C02SST` wire-format framing (`SaveFile`, `LoadFile`, `SaveToBuffer`, `LoadFromBuffer`, `SaveInternalState`, `LoadInternalState`) and the dedicated in-memory rewind format (`SaveRewindBuffer`, `LoadRewindBuffer`):
- **100% Unchanged On-Disk `.sst` Format:** `SaveFile` / `LoadFile` remain **bit-for-bit compatible** with existing savestate files, now written in a single pass through a pre-reserved `StringBufferStreamBuf` and flushing SD backing storage via `SDCard::FlushStorage()` only on disk saves.
- **Dedicated In-Memory Rewind Format (`SaveRewindBuffer` / `LoadRewindBuffer`):** Used by the TTD ring buffer, omitting immutable ROM and inactive GPU state and placing fixed-size blocks before the variable-size tail so XOR diffs stay small and fast.
- **Zero-Copy Deserialization (`std::ispanstream` / `SpanStreamBuf`)**: Both `LoadFile()` and `LoadFromBuffer()`/`LoadRewindBuffer()` read directly from the in-memory `std::span<char>` buffer using C++23 `std::ispanstream` when `__cpp_lib_spanstream >= 202106L` is available, or a lightweight `SpanStreamBuf` (`std::streambuf::setg`) fallback otherwise.
- **Reusable `scratchBuffer` (`StringBufferStreamBuf`)**: Pre-reserved to `131072` bytes in `SavestateManager`'s constructor, `scratchBuffer` is written directly via a custom `StringBufferStreamBuf` (`overflow` / `xsputn`) during `SaveToBuffer()` / `SaveRewindBuffer()` calls from `CapturePreStepSnapshot()` and periodic slices.

### Internal Emulator State Serialization

Following the hardware components, [`SavestateFormat::SaveInternalState()`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateFormat.cpp) appends runtime engine configuration from `HardwareRig` and `EmulationEngine`:
- `baudDelay` (current ACIA serial delay counter)
- `gpuEnabled` (active GPU flag)
- `targetIPS` (target execution frequency)
- `inputBuffer` (thread-safe keyboard FIFO queue in `SerialIOBridge`)
- `currentBinPath` (path of loaded ROM or Cartridge)
- `autoReload` (file watcher status)
- `totalCycles` (64-bit cumulative master cycle counter)
- `totalInstructions` (64-bit cumulative master instruction counter)
- `espEnabled`, `sdEnabled`, and `aciaEspBridge` (peripheral enable flags)

---

## Binary Save-State File Format (`SIM65C02SST`)

Binary state files (`.state`) written to disk adhere to a robust, self-describing container structure:

```
+-----------------------------------------------------------------------------------------+
|                                65c02-SIM Savestate Binary Layout                         |
+-------------------+---------------------------------------------------------------------+
| Field             | Size / Type               | Content / Purpose                           |
+-------------------+---------------------------------------------------------------------+
| Magic Identifier  | 11 Bytes ASCII            | "SIM65C02SST" (no null terminator)          |
| Version Length    | 4 Bytes (uint32_t LE)     | Length N of project version string          |
| Version String    | N Bytes ASCII             | PROJECT_VERSION (e.g. "v1.4.2" or git hash) |
| State Payload     | Variable Binary Stream    | Serialized components + internal state      |
| Payload Hash      | 64 Bytes ASCII Hex        | SHA-256 cryptographic hash of Payload       |
| Metadata Hash     | 64 Bytes ASCII Hex        | SHA-256 cryptographic hash of (Magic+Version)|
+-------------------+---------------------------------------------------------------------+
```

### Dual SHA-256 Cryptographic Verification

To protect against file truncation, silent bit-rot, and malicious corruption, the file embeds two independent SHA-256 checksums:
1. **Metadata Hash**: Computed as `SHA256(Magic + Version)`. Read first on load to verify that the file header and version string have not been tampered with.
2. **Payload Hash**: Computed over the entire serialized binary payload. Checked after reading to verify 100% bit-exact integrity.

---

## Loading & Integrity Validation Workflow

When loading a save state via [`SavestateManager::LoadState(filename, forceLoad)`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/SavestateManager.cpp):

```mermaid
flowchart TD
    Start([LoadState Called]) --> StopEmu[WaitUntilSafeToMutate]
    StopEmu --> CheckSize{"File Size >= Minimum Header+Footer?"}
    CheckSize -->|"No"| FailGeneric["Return GenericError / false"]
    CheckSize -->|"Yes"| CheckMagic{"Magic == 'SIM65C02SST'?"}
    CheckMagic -->|"No"| FailGeneric
    CheckMagic -->|"Yes"| ReadMeta[Read Version & Compute Metadata Hash]
    ReadMeta --> CheckMetaHash{"Metadata Hash Matches?"}
    CheckMetaHash -->|"No"| CheckForce1{"forceLoad == true?"}
    CheckForce1 -->|"No"| FailGeneric
    CheckForce1 -->|"Yes"| WarnMeta[Log Warning] --> SetupHW[SetupHardware]
    CheckMetaHash -->|"Yes"| SetupHW

    SetupHW --> CheckPayloadHash{"Payload SHA-256 Matches?"}
    CheckPayloadHash -->|"No"| SetHashMismatch["Set Result: HashMismatch"]
    CheckPayloadHash -->|"Yes"| CheckVersion{"Version == PROJECT_VERSION?"}
    SetHashMismatch --> CheckVersion
    CheckVersion -->|"No"| SetVerMismatch["Set Result: VersionMismatch"]
    CheckVersion -->|"Yes"| Deserialize[Deserialize Components & Internal State]
    SetVerMismatch --> Deserialize

    Deserialize --> StructCheck{"Stream Valid & Good?"}
    StructCheck -->|"No"| CheckForce2{"forceLoad == true?"}
    CheckForce2 -->|"No"| FailStruct["Return StructuralError / false"]
    CheckForce2 -->|"Yes"| Success([State Loaded with Warnings])
    StructCheck -->|"Yes"| Success
```

### Result Codes (`SavestateLoadResult`)

The loader assigns a status code queryable via `GetLastLoadResult()`:
- `SavestateLoadResult::Success`: File is 100% bit-exact and matching current version.
- `SavestateLoadResult::HashMismatch`: Payload checksum failed (file edited or corrupted).
- `SavestateLoadResult::VersionMismatch`: File was created by a different build/release of 65c02-SIM.
- `SavestateLoadResult::StructuralError`: Stream encountered an unexpected EOF, bad length prefix, or incompatible memory layout.
- `SavestateLoadResult::GenericError`: Missing file, incorrect magic header, or corrupted metadata.

### The "Force Load Savestate" Feature

In development or reverse-engineering scenarios, users may intentionally modify state files or load saves from previous git commits. When **"Force load savestate"** is enabled in the Settings Menu (`forceLoad = true`):
- The emulator ignores metadata hash failures and payload checksum mismatches.
- It attempts to unpack all components regardless of version discrepancies.
- If individual fields fail, the system continues initializing remaining peripherals rather than aborting.

---

## Time-Travel Debugging (TTD) & Rewind Engine

65c02-SIM features native **Time-Travel Debugging**, allowing developers to step backwards in time to inspect bug origins, memory corruption, and control-flow anomalies.

### Circular History Buffer (`RewindHistoryBuffer`)

The rewind buffer maintains a lazily allocated **600-slot circular vector** ([`MAX_REWIND_STATES = 600`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/RewindHistoryBuffer.h)) with steady-state slot reuse (`scratchDelta`) and lock-free UI availability checks:

```cpp
class RewindHistoryBuffer {
    static constexpr size_t MAX_REWIND_STATES = 600;
    std::vector<SnapshotDelta> rewindBuffer;
    SnapshotDelta scratchDelta;
    size_t head = 0;
    size_t count = 0;
    uint64_t stateEpoch = 0;

    std::string lastCapturedState;
    uint64_t lastCapturedCycles = 0;
    uint64_t lastCapturedInstructions = 0;
    mutable std::mutex rewindMutex;

    std::atomic<int> rewindInterval{1};
    std::atomic<bool> rewindSnapshotsEnabled{true};
    std::atomic<bool> canRewind{false};
    int rewindSliceCounter = 0;
};
```

- **Lock-Free `CanRewind()`, Lazy Vector & Steady-State Slot Reuse**: `CanRewind()` reads `canRewind.load(std::memory_order_acquire)` without acquiring `rewindMutex`. `rewindBuffer` is allocated only when snapshots are captured, and evicted slots are swapped into `scratchDelta` to reuse `xorBlob`/`runs`/`oldTail` heap capacity across pushes. `PushState()` and `PushPreStepState()` run `CreateXORDiff()` *outside* `rewindMutex` (checking `stateEpoch` before committing via `PushDeltaLocked`) so concurrent `Clear()` or `CanRewind()` calls never stall behind a full-state XOR scan, and `PushDeltaLocked` swaps `currentStateStr` with `prevState` to preserve `scratchBuffer` capacity.
- At a default capture interval of 1 slice (10 ms), the 600-slot ring provides **6 full seconds of continuous real-time rewind**, or hundreds of discrete single-step operations.

### Flattened 64-Bit XOR Delta Compression

Storing 600 full snapshots of the machine state (64 KB RAM/ROM + 7.5 KB VRAM + peripherals ≈ 80 KB per snapshot) would require ~50 MB of memory and introduce cache thrashing during execution.

Instead, [`RewindHistoryBuffer`](https://github.com/ManuFlosoYT/65c02-SIM/blob/master/src/Hardware/Core/Emulator/RewindHistoryBuffer.cpp) employs a **flattened XOR delta compression layout** (`xorBlob` + `Run` table):

```cpp
struct SnapshotDelta {
    struct Run {
        uint32_t offset = 0;
        uint32_t length = 0;
    };
    std::vector<uint8_t> xorBlob;
    std::vector<Run> runs;
    std::string fullState;
    std::string oldTail;
    uint32_t oldSize = 0;
    uint64_t totalCycles = 0;
    uint64_t totalInstructions = 0;
    bool hasSizeChange = false;
};
```

1. **64-Bit Word-Scanning Delta Generation (`CreateXORDiff`) & Variable-Tail Diff**:
   Unchanged regions are skipped 8 bytes at a time via `uint64_t` `std::memcpy` comparisons before locating contiguous modified byte runs. Instead of allocating a `std::vector<uint8_t>` per chunk, all XOR bytes are appended sequentially into a single flat `xorBlob`, indexed by compact `{offset, length}` descriptors in `runs`. When the serialized tail changes length (e.g. as console scrollback grows), `CreateXORDiff` records `oldSize` and `oldTail` (`hasSizeChange = true`) instead of falling back to a full `fullState` keyframe.
2. **Keyframe Fallback (40% Rule)**:
   If an operation (such as loading a new cartridge, zeroing RAM, or filling VRAM) modifies more than 40% of the entire state size:
   ```cpp
   if (totalDiffBytes * 5 > len * 2) {
       delta.runs.clear();
       delta.xorBlob.clear();
       delta.fullState = oldState;
   }
   ```
   The engine automatically promotes the snapshot to a full keyframe (`!delta.fullState.empty()`), avoiding inefficient diff storage.
3. **Delta Application (`ApplyXORDiff`)**:
   To rewind, the most recent delta is popped and replayed sequentially from `delta.xorBlob` across each `{offset, length}` entry in `delta.runs`:
   ```cpp
   for (const auto& run : delta.runs) {
       for (size_t j = 0; j < run.length; ++j) {
           statePtr[run.offset + j] ^= static_cast<char>(blobPtr[blobOffset + j]);
       }
       blobOffset += run.length;
   }
   ```
   Because bitwise XOR is its own inverse (`(A ^ B) ^ B = A`), applying the diff instantly restores the exact predecessor state with **over 90% memory savings**.

---

## Snapshot Scheduling & Step Back

### 1. Periodic Slices (`OnSliceStep`)
During continuous execution, `EmulationEngine` triggers `savestateManager.OnSliceStep()` at the conclusion of every slice. If `rewindSliceCounter >= rewindInterval`, the state is serialized and pushed into the circular buffer.

### 2. Pre-Step Capture (`CapturePreStepSnapshot`)
When single-stepping through code in the debugger (`Step()`), `CapturePreStepSnapshot()` captures the machine state *immediately before* the instruction executes.
- Clicking **"Step Back"** in the debugger invokes `StepBack()`, which pops the snapshot and restores the exact CPU registers, memory, and bus state before that instruction occurred.
- Cumulative metrics (`totalCycles` and `totalInstructions`) are faithfully restored to their prior values, ensuring that profiling and timing logs remain strictly deterministic.
