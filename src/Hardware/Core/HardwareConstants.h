#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

#include "Hardware/Core/MemoryMap.h"

namespace Hardware {

inline constexpr size_t kBusSize = 0x10000U;
inline constexpr size_t kPageSize = 256U;
inline constexpr size_t kPageCount = 256U;
inline constexpr size_t kCacheLineSize = 64U;

inline constexpr Word kVectorNMI = 0xFFFAU;
inline constexpr Word kVectorReset = 0xFFFCU;
inline constexpr Word kVectorIRQ = 0xFFFEU;

inline constexpr Word kStackBase = 0x0100U;
inline constexpr Byte kStackInitialSP = 0xFFU;

inline constexpr size_t kDefaultRomResetOffset = static_cast<size_t>(kVectorReset - DefaultMap::ROM_START);

inline constexpr int kDefaultCpuClockHz = 1000000;
inline constexpr uint64_t kMaxInstructionCycles = 7ULL;
inline constexpr int kMaxExecutionBatchSize = 500000;
inline constexpr int kNoStopCode = std::numeric_limits<int>::min();

inline constexpr size_t kSectorSize = 512U;
inline constexpr unsigned int kSectorShift = 9U;
inline constexpr std::string_view kSdMountSentinel = ".65C02_SIM_mount";

inline constexpr std::string_view kSavestateMagic = "SIM65C02SST";
inline constexpr size_t kInitialRewindBufferCapacity = 262144U;

namespace VideoConstants {

inline constexpr Byte kVramWidth = 100;
inline constexpr Byte kVramHeight = 75;
inline constexpr Byte kDisplayWidth = 132;
inline constexpr Byte kDisplayHeight = 78;
inline constexpr Byte kVramHeightDrawableByCpu = 64;
inline constexpr uint32_t kVramRowStride = 128U;
inline constexpr Word kVramCoordMask = 0x7FU;
inline constexpr unsigned int kVramRowShift = 7U;

}  // namespace VideoConstants

namespace SidConstants {

inline constexpr double kNativeClockNtscHz = 1000000.0;
inline constexpr double kNativeClockPalHz = 985248.0;
inline constexpr int kDefaultSampleRate = 48000;
inline constexpr double kPhaseAccumulatorScale = 16777216.0;
inline constexpr size_t kMaxVoices = 3U;
inline constexpr uint64_t kDefaultTrackerFramePeriod = 16666ULL;
inline constexpr uint32_t kNoiseLfsrSeed = 0x7FFFF8U;

inline constexpr uint8_t kRegVoiceStride = 7U;
inline constexpr uint8_t kRegFreqLo = 0x00U;
inline constexpr uint8_t kRegFreqHi = 0x01U;
inline constexpr uint8_t kRegPwLo = 0x02U;
inline constexpr uint8_t kRegPwHi = 0x03U;
inline constexpr uint8_t kRegControl = 0x04U;
inline constexpr uint8_t kRegAttackDecay = 0x05U;
inline constexpr uint8_t kRegSustainRelease = 0x06U;
inline constexpr uint8_t kRegFilterFcLo = 0x15U;
inline constexpr uint8_t kRegFilterFcHi = 0x16U;
inline constexpr uint8_t kRegFilterResFilt = 0x17U;
inline constexpr uint8_t kRegFilterModeVol = 0x18U;
inline constexpr uint8_t kRegOsc3Out = 0x1BU;
inline constexpr uint8_t kRegEnv3Out = 0x1CU;

inline constexpr uint8_t kCtrlGate = 0x01U;
inline constexpr uint8_t kCtrlSync = 0x02U;
inline constexpr uint8_t kCtrlRing = 0x04U;
inline constexpr uint8_t kCtrlTest = 0x08U;
inline constexpr uint8_t kCtrlTriangle = 0x10U;
inline constexpr uint8_t kCtrlSawtooth = 0x20U;
inline constexpr uint8_t kCtrlPulse = 0x40U;
inline constexpr uint8_t kCtrlNoise = 0x80U;

inline constexpr uint8_t kModeLP = 0x10U;
inline constexpr uint8_t kModeBP = 0x20U;
inline constexpr uint8_t kModeHP = 0x40U;
inline constexpr uint8_t kMode3Off = 0x80U;

}  // namespace SidConstants

}  // namespace Hardware
