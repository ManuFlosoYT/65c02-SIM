#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "Hardware/Audio/NSF/NSFImageParser.h"
#include "Hardware/Audio/NSF/NSFLoopDetector.h"
#include "Hardware/Audio/NSF/SimulatedNESAPU.h"
#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/CPURegisters.h"
#include "Hardware/CPU/Disassembler.h"
#include "Hardware/Comm/ACIA.h"
#include "Hardware/Comm/ESP8266/ESPRxRingBuffer.h"
#include "Hardware/Comm/PS2MouseController.h"
#include "Hardware/Comm/VIA.h"
#include "Hardware/Comm/VIAControlLines.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/BusAddressMapper.h"
#include "Hardware/Core/Emulator/ExecutionKernel.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Emulator/InterruptController.h"
#include "Hardware/Core/Emulator/SavestateFormat.h"
#include "Hardware/Core/LogicAnalyzer.h"
#include "Hardware/Core/MemoryMap.h"
#include "Hardware/Core/Seqlock.h"
#include "Hardware/Core/TerminalSession.h"
#include "Hardware/Core/TripleBuffer.h"
#include "Hardware/Memory/AlignedMemoryBuffer.h"
#include "Hardware/Memory/RAM.h"
#include "Hardware/Memory/ROM.h"
#include "Hardware/Storage/SDBlockStorage.h"
#include "Hardware/Storage/SDCardCrc.h"
#include "Hardware/Video/MouseBlankingArbiter.h"

static_assert(sizeof(Hardware::CPURegisters) == 14);
static_assert(std::is_standard_layout_v<Hardware::CPURegisters>);
static_assert(std::is_trivially_copyable_v<Hardware::CPURegisters>);
static_assert(!std::is_polymorphic_v<Hardware::CPU>);
static_assert(Core::GpuStepPolicy<Core::NoGpuPolicy>);
static_assert(Core::GpuStepPolicy<Core::StandardGpuPolicy>);
static_assert(Core::GpuStepPolicy<Core::MicroDosGpuPolicy>);
static_assert(std::is_empty_v<Core::NoGpuPolicy>);
static_assert(std::is_empty_v<Core::StandardGpuPolicy>);
static_assert(std::is_empty_v<Core::MicroDosGpuPolicy>);
static_assert(alignof(Hardware::Seqlock) >= 64);
static_assert(sizeof(Hardware::LogicSample) == 16);
static_assert(sizeof(Hardware::BusDeviceTable) <= 8192);
static_assert(sizeof(Hardware::DecodedInstruction) == 8);

namespace {

class TempPathGuard {
   public:
    explicit TempPathGuard(std::filesystem::path target) : path_(std::move(target)) {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    ~TempPathGuard() noexcept {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempPathGuard(const TempPathGuard&) = delete;
    TempPathGuard& operator=(const TempPathGuard&) = delete;
    TempPathGuard(TempPathGuard&&) = delete;
    TempPathGuard& operator=(TempPathGuard&&) = delete;

    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return path_; }

   private:
    std::filesystem::path path_;
};

void WriteAsciiField(std::span<uint8_t> dst, std::string_view text) {
    for (size_t i = 0; i < text.size() && i < dst.size(); ++i) {
        dst[i] = static_cast<uint8_t>(text[i]);
    }
}

void SendText(Console::TerminalSession& session, std::string_view text) {
    for (char ch : text) {
        session.OutputCallback(ch);
    }
}

std::string ReadBinaryFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void WriteBinaryFile(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

}  // namespace

TEST(GRASPComponentsTest, AlignedMemoryBufferAlignmentBoundsAndRoundtrip) {
    Hardware::AlignedMemoryBuffer buf(256);
    ASSERT_NE(buf.Data(), nullptr);
    EXPECT_EQ(buf.Size(), 256U);
    EXPECT_EQ(std::bit_cast<std::uintptr_t>(buf.Data()) % 64U, 0U);

    buf.Write(0x0000, 0xA5);
    buf.Write(0x00FF, 0x5A);
    buf.Write(0x0100, 0xEE);
    EXPECT_EQ(buf.Read(0x0000), 0xA5);
    EXPECT_EQ(buf.Read(0x00FF), 0x5A);
    EXPECT_EQ(buf.Read(0x0100), 0x00);

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    ASSERT_TRUE(buf.SaveState(ss));

    Hardware::AlignedMemoryBuffer loaded(64);
    ASSERT_TRUE(loaded.LoadState(ss));
    EXPECT_EQ(loaded.Size(), 256U);
    EXPECT_EQ(std::bit_cast<std::uintptr_t>(loaded.Data()) % 64U, 0U);
    EXPECT_EQ(loaded.Read(0x0000), 0xA5);
    EXPECT_EQ(loaded.Read(0x00FF), 0x5A);
}

TEST(GRASPComponentsTest, SeqlockWriteReadAndValidatedRetry) {
    Hardware::Seqlock lock;
    uint32_t valueA = 0U;
    uint32_t valueB = 0U;

    lock.Write([&]() {
        valueA = 0x1234U;
        valueB = 0x5678U;
    });

    uint32_t readA = 0U;
    uint32_t readB = 0U;
    lock.Read([&]() {
        readA = valueA;
        readB = valueB;
    });
    EXPECT_EQ(readA, 0x1234U);
    EXPECT_EQ(readB, 0x5678U);

    int attempts = 0;
    uint32_t validatedA = 0U;
    lock.ReadValidated([&]() {
        ++attempts;
        if (attempts == 1) {
            return false;
        }
        validatedA = valueA;
        return validatedA == 0x1234U;
    });
    EXPECT_EQ(attempts, 2);
    EXPECT_EQ(validatedA, 0x1234U);
}

TEST(GRASPComponentsTest, TripleBufferVersionAndAcquireLatest) {
    struct Snapshot {
        uint32_t counter = 0U;
        uint32_t tag = 0U;
    };

    Hardware::TripleBuffer<Snapshot> buffer;
    EXPECT_EQ(buffer.GetVersion(), 1U);

    buffer.Publish(Snapshot{.counter = 10U, .tag = 0xAAU});
    EXPECT_EQ(buffer.GetVersion(), 2U);

    buffer.Publish(Snapshot{.counter = 20U, .tag = 0xBBU});
    EXPECT_EQ(buffer.GetVersion(), 3U);

    const Snapshot& latest = buffer.AcquireLatest();
    EXPECT_EQ(latest.counter, 20U);
    EXPECT_EQ(latest.tag, 0xBBU);
    EXPECT_EQ(buffer.GetFrontBuffer().counter, 20U);
}

TEST(GRASPComponentsTest, InterruptControllerPriorityWakeAndRefresh) {
    Core::InterruptController ic;
    Hardware::CPU cpu;
    Hardware::Bus bus;
    Hardware::RAM ram(0x8000);
    Hardware::ROM rom(0x8000);
    Hardware::VIA via;
    Hardware::ACIA acia;

    bus.RegisterDevice(0x0000, 0x7FFF, &ram);
    bus.RegisterDevice(0x8000, 0xFFFF, &rom);
    bus.RebuildDeviceMap();

    rom.WriteDirect(0x7FFA, 0x34);
    rom.WriteDirect(0x7FFB, 0x12);
    rom.WriteDirect(0x7FFE, 0x78);
    rom.WriteDirect(0x7FFF, 0x56);

    cpu.Reset();
    cpu.PC = 0x2000;
    cpu.SP = 0x01FF;
    cpu.I = 0;
    cpu.waiting = true;
    cpu.isInit = true;
    cpu.remainingCycles = 0;

    ic.TriggerIRQ();
    EXPECT_TRUE(ic.IsIRQPending());
    EXPECT_TRUE(ic.HasAnyPending());

    ic.TriggerNMI(cpu);
    EXPECT_TRUE(ic.IsNMIPending());
    EXPECT_TRUE(ic.HasAnyPending());

    // NMI must preempt IRQ and clear waiting state first
    ic.ServiceIfPending<false>(cpu, bus, via, acia);
    EXPECT_FALSE(cpu.waiting);
    EXPECT_EQ(cpu.PC, 0x1234);
    EXPECT_FALSE(ic.IsNMIPending());
    EXPECT_TRUE(ic.IsIRQPending());
    EXPECT_TRUE(ic.HasAnyPending());

    cpu.remainingCycles = 0;
    cpu.I = 0;
    cpu.waiting = true;
    ic.ServiceIfPending<false>(cpu, bus, via, acia);
    EXPECT_FALSE(cpu.waiting);
    EXPECT_EQ(cpu.PC, 0x5678);
    EXPECT_FALSE(ic.IsIRQPending());
    EXPECT_FALSE(ic.HasAnyPending());

    ic.TriggerIRQ();
    ic.Reset();
    EXPECT_FALSE(ic.HasAnyPending());
    ic.RefreshPendingFlag(via, acia);
    EXPECT_FALSE(ic.HasAnyPending());
}

TEST(GRASPComponentsTest, BusAddressMapperMappingCollisionOverlayUniformityAndLayout) {
    Hardware::RAM ram(0x1000);
    Hardware::RAM overlay(0x0200);
    Hardware::ROM rom(0x0200);

    Hardware::BusDeviceTable deviceTable;
    std::array<Hardware::Byte*, 256> pageReadMap{};
    std::array<Hardware::Byte*, 256> pageWriteMap{};

    std::vector<Hardware::DeviceRegistration> devices{
        {.device = &ram, .startAddress = 0x0000, .endAddress = 0x0FFF, .enabled = true, .ignoreCollision = false, .isVirtual = false},
        {.device = &rom, .startAddress = 0x1000, .endAddress = 0x11FF, .enabled = true, .ignoreCollision = false, .isVirtual = false},
    };

    Hardware::BusAddressMapper::RebuildMaps(devices, deviceTable, pageReadMap, pageWriteMap);
    EXPECT_EQ(deviceTable.Resolve(0x0010).device, &ram);
    EXPECT_EQ(deviceTable.Resolve(0x0010).offset, 0x0010);
    EXPECT_EQ(deviceTable.GetMixedPageCount(), 0U);
    EXPECT_NE(pageReadMap[0x00], nullptr);
    EXPECT_NE(pageWriteMap[0x00], nullptr);
    EXPECT_NE(pageReadMap[0x10], nullptr);
    EXPECT_EQ(pageWriteMap[0x10], nullptr);

    std::vector<Hardware::DeviceRegistration> colliding{
        {.device = &ram, .startAddress = 0x0000, .endAddress = 0x0FFF, .enabled = true, .ignoreCollision = false, .isVirtual = false},
        {.device = &overlay, .startAddress = 0x0100, .endAddress = 0x02FF, .enabled = true, .ignoreCollision = false, .isVirtual = false},
    };
    EXPECT_THROW(Hardware::BusAddressMapper::RebuildMaps(colliding, deviceTable, pageReadMap, pageWriteMap),
                 std::runtime_error);

    colliding[1].ignoreCollision = true;
    Hardware::BusAddressMapper::RebuildMaps(colliding, deviceTable, pageReadMap, pageWriteMap);
    EXPECT_EQ(deviceTable.Resolve(0x0100).device, &overlay);
    EXPECT_EQ(deviceTable.Resolve(0x0100).offset, 0x0000);
    EXPECT_EQ(deviceTable.Resolve(0x0300).device, &ram);

    // Partial page overlay breaks uniformity for page 0x01
    std::vector<Hardware::DeviceRegistration> partialPage{
        {.device = &ram, .startAddress = 0x0000, .endAddress = 0x0FFF, .enabled = true, .ignoreCollision = false, .isVirtual = false},
        {.device = &overlay, .startAddress = 0x0100, .endAddress = 0x017F, .enabled = true, .ignoreCollision = true, .isVirtual = false},
    };
    Hardware::BusAddressMapper::RebuildMaps(partialPage, deviceTable, pageReadMap, pageWriteMap);
    EXPECT_EQ(pageReadMap[0x01], nullptr);
    EXPECT_EQ(pageWriteMap[0x01], nullptr);
    EXPECT_EQ(deviceTable.GetMixedPageCount(), 1U);
    EXPECT_EQ(deviceTable.Resolve(0x0100).device, &overlay);
    EXPECT_EQ(deviceTable.Resolve(0x017F).offset, 0x007F);
    EXPECT_EQ(deviceTable.Resolve(0x0180).device, &ram);
    EXPECT_EQ(deviceTable.Resolve(0x0180).offset, 0x0180);
    EXPECT_EQ(deviceTable.Resolve(0x2000).device, nullptr);

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    ASSERT_TRUE(Hardware::BusAddressMapper::SaveLayout(ss, partialPage));
    partialPage[0].enabled = false;
    partialPage[1].ignoreCollision = false;
    ASSERT_TRUE(Hardware::BusAddressMapper::LoadLayout(ss, partialPage));
    EXPECT_TRUE(partialPage[0].enabled);
    EXPECT_TRUE(partialPage[1].ignoreCollision);
}

TEST(GRASPComponentsTest, SDCardCrcKnownVectorsAndBlockConsistency) {
    constexpr std::array<uint8_t, 6> kCmd0{0x40U, 0x00U, 0x00U, 0x00U, 0x00U, 0x95U};
    constexpr std::array<uint8_t, 6> kCmd8{0x48U, 0x00U, 0x00U, 0x01U, 0xAAU, 0x87U};
    static_assert(Hardware::SDCardCrc::ComputeCrc7(kCmd0) == 0x95U);
    static_assert(Hardware::SDCardCrc::ComputeCrc7(kCmd8) == 0x87U);
    EXPECT_EQ(Hardware::SDCardCrc::ComputeCrc7(kCmd0), 0x95U);
    EXPECT_EQ(Hardware::SDCardCrc::ComputeCrc7(kCmd8), 0x87U);

    std::array<uint8_t, 512> zeroBlock{};
    EXPECT_EQ(Hardware::SDCardCrc::ComputeCrc16(zeroBlock), 0x0000U);

    std::array<uint8_t, 512> pattern{};
    for (size_t i = 0; i < pattern.size(); ++i) {
        pattern[i] = static_cast<uint8_t>(i & 0xFFU);
    }
    const uint16_t crcFirst = Hardware::SDCardCrc::ComputeCrc16(pattern);
    const uint16_t crcSecond = Hardware::SDCardCrc::ComputeCrc16(pattern);
    EXPECT_NE(crcFirst, 0U);
    EXPECT_EQ(crcFirst, crcSecond);

    pattern[17] ^= 0x01U;
    EXPECT_NE(Hardware::SDCardCrc::ComputeCrc16(pattern), crcFirst);
}

TEST(GRASPComponentsTest, SDBlockStorageMountWriteReadAndRemount) {
    const TempPathGuard tempDir(std::filesystem::temp_directory_path() / "65c02_grasp_sd_test");
    ASSERT_TRUE(std::filesystem::create_directories(tempDir.Path()));

    Hardware::SDBlockStorage storage;
    ASSERT_TRUE(storage.MountFolder(tempDir.Path().string()));
    EXPECT_TRUE(storage.IsMounted());
    EXPECT_TRUE(storage.IsFolderMount());
    EXPECT_EQ(storage.GetTotalBlocks(), 65536U);

    std::array<uint8_t, 512> writeData{};
    for (size_t i = 0; i < writeData.size(); ++i) {
        writeData[i] = static_cast<uint8_t>((i * 3U + 7U) & 0xFFU);
    }
    storage.WriteBlock(1024U, writeData);

    std::array<uint8_t, 512> readData{};
    storage.ReadBlock(1024U, readData);
    EXPECT_EQ(readData, writeData);

    storage.Unmount();
    EXPECT_FALSE(storage.IsMounted());

    bool mounted = true;
    bool readOnly = false;
    uint32_t totalBlocks = 0U;
    storage.RemountFromState(tempDir.Path().string(), mounted, readOnly, totalBlocks);
    EXPECT_TRUE(mounted);
    EXPECT_TRUE(storage.IsMounted());
    EXPECT_EQ(storage.GetTotalBlocks(), 65536U);

    storage.Unmount();
}

TEST(GRASPComponentsTest, MouseBlankingArbiterAndPS2MouseRoundtrip) {
    Hardware::MouseBlankingArbiter arbiter;
    arbiter.GetMouse().CompleteInit();
    EXPECT_TRUE(arbiter.GetMouse().IsStreamMode());
    EXPECT_FALSE(arbiter.NeedsClock());

    arbiter.UpdateHostMouse(40U, 25U, 0x05U);
    EXPECT_TRUE(arbiter.NeedsClock());

    std::array<Hardware::Byte, 64> extraRam{};
    arbiter.ClockSlow(true, extraRam, 0U, 1U, 2U);
    EXPECT_EQ(arbiter.GetMouse().GetPosX(), 40U);
    EXPECT_EQ(arbiter.GetMouse().GetPosY(), 25U);
    EXPECT_EQ(arbiter.GetMouse().GetButtons(), 0x05U);
    EXPECT_EQ(arbiter.GetBurstStep(), 1U);
    EXPECT_EQ(arbiter.GetFpgaAddr(), 0U);
    EXPECT_EQ(arbiter.GetFpgaData(), 0x05U);
    EXPECT_FALSE(arbiter.GetFpgaRw());

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    ASSERT_TRUE(arbiter.SaveState(ss));

    Hardware::MouseBlankingArbiter restored;
    ASSERT_TRUE(restored.LoadState(ss));
    EXPECT_EQ(restored.GetMouse().GetPosX(), 40U);
    EXPECT_EQ(restored.GetMouse().GetPosY(), 25U);
    EXPECT_EQ(restored.GetMouse().GetButtons(), 0x05U);
    EXPECT_EQ(restored.GetMouse().GetLinkState(), Hardware::PS2LinkState::StreamMode);
    EXPECT_EQ(restored.GetBurstStep(), 1U);
    EXPECT_EQ(restored.GetFpgaAddr(), 0U);
    EXPECT_EQ(restored.GetFpgaData(), 0x05U);
    EXPECT_FALSE(restored.GetFpgaRw());
}

TEST(GRASPComponentsTest, VIAControlLinesEdgesHandshakeMasksAndApplyPCR) {
    Hardware::VIAControlLines lines;
    lines.Reset();

    // CA1 falling edge active when PCR bit 0 == 0; handshake mode 4 restores CA2 high
    constexpr Hardware::Byte kPcrCaHandshake = 0x08U;
    lines.SetCA2Out(false);
    const auto ca1Fall = lines.OnCA1(kPcrCaHandshake, false);
    EXPECT_TRUE(ca1Fall.activeEdge);
    EXPECT_TRUE(ca1Fall.restoreHandshakeOut);
    EXPECT_TRUE(lines.GetCA2(kPcrCaHandshake));

    // CA1 rising edge active when PCR bit 0 == 1
    const auto ca1Rise = lines.OnCA1(0x01U, true);
    EXPECT_TRUE(ca1Rise.activeEdge);
    EXPECT_FALSE(ca1Rise.restoreHandshakeOut);

    // CB1 falling edge in handshake mode 4 restores CB2 high
    constexpr Hardware::Byte kPcrCbHandshake = 0x80U;
    lines.SetCB2Out(false);
    const auto cb1Fall = lines.OnCB1(kPcrCbHandshake, false);
    EXPECT_TRUE(cb1Fall.activeEdge);
    EXPECT_TRUE(cb1Fall.restoreHandshakeOut);
    EXPECT_TRUE(lines.GetCB2(0x00U, kPcrCbHandshake, false));

    // CA2 / CB2 independent edge detection
    EXPECT_TRUE(lines.OnCA2(0x00U, false));
    EXPECT_TRUE(lines.OnCA2(0x04U, true));
    EXPECT_TRUE(lines.OnCB2(0x00U, false));
    EXPECT_TRUE(lines.OnCB2(0x40U, true));

    // Port A handshake mode 4 (hold low) and mode 5 (pulse)
    const auto paMode4 = lines.OnPortARead(0x08U);
    EXPECT_TRUE(paMode4.setHandshakeLow);
    EXPECT_FALSE(paMode4.pulsePending);
    EXPECT_FALSE(lines.GetCA2(0x08U));

    const auto paMode5 = lines.OnPortARead(0x0AU);
    EXPECT_TRUE(paMode5.setHandshakeLow);
    EXPECT_TRUE(paMode5.pulsePending);
    EXPECT_FALSE(lines.GetCA2(0x0AU));

    // Port B read IFR clear mask depends on CB2 independent-interrupt modes 1/3
    EXPECT_EQ(Hardware::VIAControlLines::OnPortBRead(0x00U), 0x18U);
    EXPECT_EQ(Hardware::VIAControlLines::OnPortBRead(0x20U), 0x10U);
    EXPECT_EQ(Hardware::VIAControlLines::OnPortBRead(0x60U), 0x10U);

    // Manual output modes 6 (low) and 7 (high)
    lines.ApplyPCR(static_cast<Hardware::Byte>((6U << 1U) | (6U << 5U)));
    EXPECT_FALSE(lines.GetCA2(6U << 1U));
    EXPECT_FALSE(lines.GetCB2(0x00U, static_cast<Hardware::Byte>(6U << 5U), false));

    lines.ApplyPCR(static_cast<Hardware::Byte>((7U << 1U) | (7U << 5U)));
    EXPECT_TRUE(lines.GetCA2(7U << 1U));
    EXPECT_TRUE(lines.GetCB2(0x00U, static_cast<Hardware::Byte>(7U << 5U), false));
}

TEST(GRASPComponentsTest, ESPRxRingBufferPushPopCallbackAndEmptyClear) {
    Hardware::ESPRxRingBuffer ring;
    std::string observed;
    ring.SetRxByteCallback([&](Hardware::Byte b) { observed.push_back(static_cast<char>(b)); });

    EXPECT_FALSE(ring.HasData());
    ASSERT_TRUE(ring.Push("AB"));
    ASSERT_TRUE(ring.Push("CD", "EF"));
    EXPECT_TRUE(ring.HasData());
    EXPECT_EQ(observed, "ABCDEF");

    std::string popped;
    Hardware::Byte ch = 0U;
    while (ring.TryPop(ch)) {
        popped.push_back(static_cast<char>(ch));
    }
    EXPECT_EQ(popped, "ABCDEF");
    EXPECT_FALSE(ring.HasData());
    EXPECT_EQ(ring.GetStatusReg() & 0x80U, 0U);

    // Popping an empty ring with bit 7 latched must clear bit 7
    ring.SetStatusReg(0x80U);
    EXPECT_FALSE(ring.TryPop(ch));
    EXPECT_EQ(ring.GetStatusReg() & 0x80U, 0U);
}

TEST(GRASPComponentsTest, TerminalSessionIsolationAndRoundtrip) {
    Console::TerminalSession sessionA;
    Console::TerminalSession sessionB;

    SendText(sessionA, "Hello");
    SendText(sessionB, "World!");

    EXPECT_EQ(sessionA.GetCursorX(), 5);
    EXPECT_EQ(sessionA.GetCursorY(), 0);
    EXPECT_EQ(sessionA.GetCell(0, 0).codepoint, 'H');
    EXPECT_NE(sessionA.GetCurrentLine().find("Hello"), std::string::npos);
    EXPECT_EQ(sessionA.GetCurrentLine().find("World!"), std::string::npos);

    EXPECT_EQ(sessionB.GetCursorX(), 6);
    EXPECT_EQ(sessionB.GetCursorY(), 0);
    EXPECT_EQ(sessionB.GetCell(0, 0).codepoint, 'W');
    EXPECT_NE(sessionB.GetCurrentLine().find("World!"), std::string::npos);
    EXPECT_EQ(sessionB.GetCurrentLine().find("Hello"), std::string::npos);

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    ASSERT_TRUE(sessionA.SaveState(ss));

    Console::TerminalSession restored;
    ASSERT_TRUE(restored.LoadState(ss));
    EXPECT_EQ(restored.GetCursorX(), 5);
    EXPECT_EQ(restored.GetCursorY(), 0);
    EXPECT_EQ(restored.GetCell(0, 0).codepoint, 'H');
    EXPECT_NE(restored.GetCurrentLine().find("Hello"), std::string::npos);
}

TEST(GRASPComponentsTest, NSFImageParserAPUAndLoopDetector) {
    const std::array<uint8_t, 16> tooShort{};
    EXPECT_FALSE(Hardware::NSF::NSFImageParser::Parse(tooShort, 0).valid);

    std::vector<uint8_t> badMagic(140U, 0U);
    EXPECT_FALSE(Hardware::NSF::NSFImageParser::Parse(badMagic, 0).valid);

    std::vector<uint8_t> nsf(140U, 0U);
    nsf[0] = 'N';
    nsf[1] = 'E';
    nsf[2] = 'S';
    nsf[3] = 'M';
    nsf[4] = 0x1AU;
    nsf[5] = 1U;
    nsf[6] = 3U;
    nsf[7] = 2U;
    nsf[8] = 0x00U;
    nsf[9] = 0x80U;
    nsf[10] = 0x10U;
    nsf[11] = 0x80U;
    nsf[12] = 0x20U;
    nsf[13] = 0x80U;
    const std::span<uint8_t> nsfSpan(nsf);
    WriteAsciiField(nsfSpan.subspan(0x0EU, 32U), "TestSong");
    WriteAsciiField(nsfSpan.subspan(0x2EU, 32U), "TestArtist");
    WriteAsciiField(nsfSpan.subspan(0x4EU, 32U), "2026");

    const Hardware::NSF::ParsedNSFImage parsed = Hardware::NSF::NSFImageParser::Parse(nsf, 0);
    ASSERT_TRUE(parsed.valid);
    EXPECT_EQ(parsed.version, 1U);
    EXPECT_EQ(parsed.totalSongs, 3U);
    EXPECT_EQ(parsed.startingSong, 2U);
    EXPECT_EQ(parsed.loadAddr, 0x8000U);
    EXPECT_EQ(parsed.initAddr, 0x8010U);
    EXPECT_EQ(parsed.playAddr, 0x8020U);
    EXPECT_EQ(parsed.songName, "TestSong");
    EXPECT_EQ(parsed.artist, "TestArtist");
    EXPECT_EQ(parsed.copyright, "2026");
    EXPECT_EQ(parsed.payload.size(), 12U);

    Hardware::NSF::SimulatedNESAPU apu;
    apu.Reset();
    apu.BeginFrame();
    apu.WriteRegister(0x4015U, 0x01U);
    apu.WriteRegister(0x4000U, 0xBFU);
    apu.WriteRegister(0x4002U, 0x40U);
    apu.WriteRegister(0x4003U, 0x08U);
    EXPECT_TRUE(apu.DidWriteAnyRegisterThisFrame());
    EXPECT_NE(apu.ReadStatus() & 0x01U, 0U);
    const std::array<Hardware::NSFChannelFrameState, 4> prev{};
    const auto frameState = apu.EvaluateFrameState(prev, true);
    EXPECT_GT(frameState[0].volume, 0U);
    apu.WriteRegister(0x4015U, 0x00U);
    EXPECT_EQ(apu.ReadStatus() & 0x01U, 0U);

    Hardware::NSF::NSFLoopDetector detector(60.0, 600U);
    std::array<Hardware::NSFChannelFrameState, 4> active{};
    active[0].volume = 10U;
    active[0].period = 0x0100U;
    EXPECT_FALSE(detector.RecordFrame(0U, active, true).shouldStop);

    const std::array<Hardware::NSFChannelFrameState, 4> silent{};
    Hardware::NSF::LoopStopDecision stopDecision;
    for (uint32_t frame = 1U; frame <= 200U; ++frame) {
        stopDecision = detector.RecordFrame(frame, silent, false);
        if (stopDecision.shouldStop) {
            break;
        }
    }
    EXPECT_TRUE(stopDecision.shouldStop);
    EXPECT_EQ(stopDecision.stopReason, "silence");
}

TEST(GRASPComponentsTest, SavestateFormatRoundtripMetadataAndPayloadTamper) {
    const TempPathGuard tempFile(std::filesystem::temp_directory_path() / "65c02_grasp_savestate_test.bin");
    const std::string filePath = tempFile.Path().string();

    auto rigOut = std::make_unique<Core::HardwareRig>();
    rigOut->ram.Write(0x0010, 0xAB);
    rigOut->currentBinPath = "grasp_test.bin";
    rigOut->totalCycles.store(1234U, std::memory_order_relaxed);
    rigOut->totalInstructions.store(567U, std::memory_order_relaxed);
    rigOut->gpuEnabled = true;
    rigOut->espEnabled = true;
    rigOut->sdEnabled = true;

    std::array<Hardware::ISerializable*, 1> outComponents{&rigOut->ram};
    ASSERT_TRUE(Core::SavestateFormat::SaveFile(filePath, outComponents, *rigOut, 1000000, true));

    const std::string validBytes = ReadBinaryFile(tempFile.Path());
    ASSERT_FALSE(validBytes.empty());

    auto rigIn = std::make_unique<Core::HardwareRig>();
    std::array<Hardware::ISerializable*, 1> inComponents{&rigIn->ram};
    int targetIps = 0;
    bool autoReload = false;
    Core::SavestateLoadResult loadResult = Core::SavestateLoadResult::GenericError;
    std::string loadVersion;
    bool resetCalled = false;

    ASSERT_TRUE(Core::SavestateFormat::LoadFile(
        filePath, false, inComponents, *rigIn, targetIps, autoReload, loadResult, loadVersion,
        [&]() { resetCalled = true; }));
    EXPECT_TRUE(resetCalled);
    EXPECT_EQ(loadResult, Core::SavestateLoadResult::Success);
    EXPECT_EQ(targetIps, 1000000);
    EXPECT_TRUE(autoReload);
    EXPECT_EQ(rigIn->ram.Read(0x0010), 0xAB);
    EXPECT_EQ(rigIn->currentBinPath, "grasp_test.bin");
    EXPECT_EQ(rigIn->totalCycles.load(std::memory_order_relaxed), 1234U);
    EXPECT_EQ(rigIn->totalInstructions.load(std::memory_order_relaxed), 567U);
    EXPECT_TRUE(rigIn->gpuEnabled);
    EXPECT_TRUE(rigIn->espEnabled);
    EXPECT_TRUE(rigIn->sdEnabled);

    std::string tamperedMeta = validBytes;
    tamperedMeta.back() = (tamperedMeta.back() == '0') ? '1' : '0';
    WriteBinaryFile(tempFile.Path(), tamperedMeta);
    loadResult = Core::SavestateLoadResult::Success;
    EXPECT_FALSE(Core::SavestateFormat::LoadFile(
        filePath, false, inComponents, *rigIn, targetIps, autoReload, loadResult, loadVersion, {}));
    EXPECT_EQ(loadResult, Core::SavestateLoadResult::GenericError);

    // Flipping a byte inside currentBinPath invalidates the payload hash without breaking structure
    std::string tamperedPayload = validBytes;
    const size_t namePos = tamperedPayload.find("grasp_test.bin");
    ASSERT_NE(namePos, std::string::npos);
    tamperedPayload.at(namePos) = 'X';
    WriteBinaryFile(tempFile.Path(), tamperedPayload);
    loadResult = Core::SavestateLoadResult::Success;
    EXPECT_TRUE(Core::SavestateFormat::LoadFile(
        filePath, true, inComponents, *rigIn, targetIps, autoReload, loadResult, loadVersion, {}));
    EXPECT_EQ(loadResult, Core::SavestateLoadResult::HashMismatch);
    EXPECT_EQ(rigIn->currentBinPath, "Xrasp_test.bin");
}
