#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

class SDCard final : public IBusDevice {
   public:
    SDCard();
    void Reset() override;
    ~SDCard() override;

    SDCard(const SDCard&) = delete;
    SDCard& operator=(const SDCard&) = delete;
    SDCard(SDCard&&) = delete;
    SDCard& operator=(SDCard&&) = delete;

    bool Mount(const std::string& imagePath);
    void Unmount();
    [[nodiscard]] bool IsMounted() const { return mounted; }
    [[nodiscard]] const std::string& GetMountedPath() const noexcept { return currentPath; }
    bool MountFolder(const std::string& folderPath, bool allowDeletion = false);
    [[nodiscard]] bool IsFolderMount() const { return is_folder_mount; }
    [[nodiscard]] bool IsDeletionAllowed() const { return allow_host_deletion; }
    void SetDeletionAllowed(bool allow) { allow_host_deletion = allow; }
    bool SyncFromHost();
    bool SyncToHost();
    [[nodiscard]] const std::vector<uint8_t>& GetVirtualDisk() const { return virtual_disk; }

    [[nodiscard]] inline Byte Read(Word address) override {
        switch (address & 0x03U) {
            case 0:
                return mounted ? 0x01U : 0x00U;
            case 1:
                return last_miso;
            default:
                return 0xFFU;
        }
    }
    [[nodiscard]] Byte ReadDirect(Word address) override {
        switch (address & 0x03U) {
            case 0: return mounted ? 0x01U : 0x00U;
            case 1: return last_miso;
            default: return 0xFFU;
        }
    }
    void Write(Word address, Byte data) override;
    [[nodiscard]] std::string GetName() const override { return "SD Card"; }
    [[nodiscard]] bool IsReadOnly() const override { return is_read_only; }
    Byte* GetRawMemory() override { return nullptr; }

    void SetCS(bool csVal);

    uint8_t TransferByte(uint8_t mosi);

    void SetReadLatencyEnabled(bool enabled) { read_latency_enabled = enabled; }
    [[nodiscard]] bool IsReadLatencyEnabled() const { return read_latency_enabled; }
    [[nodiscard]] bool IsModified() const { return is_modified; }
    void SetModified(bool modified) { is_modified = modified; }

    [[nodiscard]] inline bool IsCSActive() const { return cs_active; }
    [[nodiscard]] inline Byte GetLastMISO() const { return last_miso; }
    [[nodiscard]] inline Byte GetLastMOSI() const { return last_mosi; }

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

   private:
    enum class State : std::uint8_t {
        IDLE,
        COMMAND_RECEIVE,
        WAIT_RESPONSE,
        SEND_RESPONSE,
        READ_PENDING,
        READ_DATA_DELAY,
        READ_DATA_TOKEN,
        READ_DATA_BLOCK,
        READ_DATA_CRC,
        WRITE_DATA_TOKEN,
        WRITE_DATA_BLOCK,
        WRITE_DATA_CRC,
        WRITE_BUSY,
        CMD12_BUSY
    };

    // Hot SPI state packed into CL 0 (bytes 0..63), followed by 64B-aligned sector buffer
    int cmd_bytes_received = 0;
    int response_index = 0;
    int data_index = 0;
    uint32_t current_lba = 0;

    std::array<std::uint8_t, 6> cmd_buffer{};
    std::array<uint8_t, 5> response_buffer{};
    uint8_t response_size = 0;
    State state = State::IDLE;
    uint8_t last_miso = 0xFFU;
    uint8_t last_mosi = 0xFFU;

    bool mounted = false;
    bool cs_active = false;
    bool is_initialized = false;
    bool is_read_multiblock = false;
    bool is_write_multiblock = false;
    bool crc_enabled = false;
    bool read_latency_enabled = false;

    uint8_t warmup_bytes = 0;
    uint8_t write_busy_bytes = 0;
    uint8_t read_delay_bytes = 0;
    uint8_t cmd12_busy_bytes = 0;
    uint8_t sd_status_byte = 0x00;
    bool is_acmd = false;

    uint16_t current_crc = 0;
    uint16_t received_crc = 0;

    alignas(64) std::array<std::uint8_t, 512> data_buffer{};

    mutable std::fstream imageFile;
    std::unordered_map<std::string, std::filesystem::path> sfnToHostMap;
    std::string currentPath;
    std::vector<uint8_t> virtual_disk;
    std::streamoff lastFileOffset = -1;
    uint32_t total_blocks = 0;
    uint32_t rngState = 0x12345678U;
    uint8_t acmd41_attempts = 0;
    uint8_t acmd41_target_attempts = 0;
    mutable bool lastWasWrite = false;
    bool is_folder_mount = false;
    bool allow_host_deletion = false;
    bool is_modified = false;
    bool is_read_only = false;
    bool is_sdhc = false;

    void ResetSpiState() noexcept;
    uint32_t NextRandom() noexcept;
    uint8_t CalculateCrc7(const std::array<std::uint8_t, 6>& buffer) const noexcept;
    uint16_t CalculateCrc16(const std::array<std::uint8_t, 512>& buffer) const noexcept;
    bool CheckForStopCommand(uint8_t mosi);
    void ProcessCommand();
    bool PrepareBlockTransfer(uint32_t arg, State nextState, bool isMultiblock, bool isWrite);
    void HandleAcmd(uint8_t cmd, uint32_t arg);
    void HandleStandardCmd(uint8_t cmd, uint32_t arg);
    void HandleAcmd41(uint32_t arg);
    void HandleCmd0();
    void HandleCmd8(uint32_t arg);
    void HandleCmd12();
    void HandleCmd13();
    void HandleCmd16();
    void HandleCmd17(uint32_t arg);
    void HandleCmd18(uint32_t arg);
    void HandleCmd24(uint32_t arg);
    void HandleCmd25(uint32_t arg);
    void HandleCmd55();
    void HandleCmd58();
    void HandleCmd59(uint32_t arg);

    void QueueResponse1(uint8_t response1);
    void QueueResponse2(uint8_t response1, uint8_t response2);
    void QueueResponse3(uint8_t response1, uint32_t response3);
    void QueueResponse7(uint8_t response1, uint32_t response7);
    void ReadBlockFromImage();
    void WriteBlockToImage();

    void HandleIdleState(uint8_t mosi);
    void HandleCommandReceiveState(uint8_t mosi);
    void HandleWaitResponseState(uint8_t& miso);
    void HandleSendResponseState(uint8_t& miso);
    void HandleReadPendingState(uint8_t mosi, uint8_t& miso);
    void HandleReadDataDelayState(uint8_t mosi, uint8_t& miso);
    void HandleReadDataTokenState(uint8_t mosi, uint8_t& miso);
    void HandleReadDataBlockState(uint8_t mosi, uint8_t& miso);
    void HandleReadDataCrcState(uint8_t mosi, uint8_t& miso);
    void HandleWriteDataTokenState(uint8_t mosi);
    void HandleWriteDataBlockState(uint8_t mosi);
    void HandleWriteDataCrcState(uint8_t mosi, uint8_t& miso);
    void HandleWriteBusyState(uint8_t& miso);
    void HandleCmd12BusyState(uint8_t& miso);
};

}  // namespace Hardware
