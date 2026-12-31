#include "Hardware/Storage/SDCard.h"
#include "Hardware/Storage/SDCardCrc.h"
#include "Hardware/Core/ByteUtils.h"
#include "Hardware/Core/ISerializable.h"

#include <algorithm>
#include <iostream>
#include <span>
#include <string_view>

#ifndef PROJECT_VERSION
#define PROJECT_VERSION "unknown"
#endif

namespace Hardware {

namespace {

inline constexpr uint8_t kCmd0 = 0U;
inline constexpr uint8_t kCmd8 = 8U;
inline constexpr uint8_t kCmd12 = 12U;
inline constexpr uint8_t kCmd13 = 13U;
inline constexpr uint8_t kCmd16 = 16U;
inline constexpr uint8_t kCmd17 = 17U;
inline constexpr uint8_t kCmd18 = 18U;
inline constexpr uint8_t kCmd24 = 24U;
inline constexpr uint8_t kCmd25 = 25U;
inline constexpr uint8_t kAcmd41 = 41U;
inline constexpr uint8_t kCmd55 = 55U;
inline constexpr uint8_t kCmd58 = 58U;
inline constexpr uint8_t kCmd59 = 59U;
inline constexpr uint8_t kCmd12WireByte = 0x4CU;

inline constexpr uint8_t kTokenStartBlock = 0xFEU;
inline constexpr uint8_t kTokenStartMultiWrite = 0xFCU;
inline constexpr uint8_t kTokenStopTran = 0xFDU;
inline constexpr uint8_t kDataRespAccepted = 0x05U;
inline constexpr uint8_t kDataRespCrcError = 0x0BU;

inline constexpr uint8_t kR1Ready = 0x00U;
inline constexpr uint8_t kR1Idle = 0x01U;
inline constexpr uint8_t kR1IllegalCmd = 0x04U;
inline constexpr uint8_t kR1IdleIllegal = 0x05U;
inline constexpr uint8_t kR1IdleCrcError = 0x09U;
inline constexpr uint8_t kR1ParamError = 0x40U;

inline constexpr uint32_t kOcrSdsc = 0x80FF8000U;
inline constexpr uint32_t kOcrSdhc = 0xC0FF8000U;

}  // namespace

SDCard::SDCard() { ResetSpiState(); }

SDCard::~SDCard() = default;

void SDCard::ResetSpiState() noexcept {
    state = State::IDLE;
    cmd_bytes_received = 0;
    response_index = 0;
    response_size = 0;
    is_acmd = false;
    is_initialized = false;
    is_sdhc = true;  // SDHC block addressing default
    cs_active = false;
    crc_enabled = false;
    is_read_multiblock = false;
    is_write_multiblock = false;
    sd_status_byte = 0x00;
    last_miso = 0xFFU;
    last_mosi = 0xFFU;
}

void SDCard::Reset() {
    ResetSpiState();

    if (storage.IsFolderMount() && !storage.GetMountedPath().empty()) {
        storage.SyncFromHost();
    }
}

bool SDCard::Mount(const std::string& imagePath) {
    if (!storage.Mount(imagePath)) {
        return false;
    }
    ResetSpiState();
    return true;
}

void SDCard::Unmount() {
    storage.Unmount();
}

bool SDCard::MountFolder(const std::string& folderPath, bool allowDeletion) {
    if (!storage.MountFolder(folderPath, allowDeletion)) {
        return false;
    }
    ResetSpiState();
    return true;
}

bool SDCard::SyncFromHost() {
    return storage.SyncFromHost();
}

bool SDCard::SyncToHost() {
    return storage.SyncToHost();
}

void SDCard::SetCS(bool csVal) {
    cs_active = !csVal;

    if (!cs_active) {
        if (state != State::WRITE_BUSY && state != State::CMD12_BUSY) {
            state = State::IDLE;
            cmd_bytes_received = 0;
            response_size = 0;
        }
    }
}

void SDCard::Write(Word address, Byte data) {
    switch (address & 0x03U) {
        case 0:
            SetCS((data & 0x01U) == 0);
            break;
        case 1:
            last_mosi = data;
            last_miso = TransferByte(data);
            break;
        default:
            break;
    }
}

uint8_t SDCard::TransferByte(uint8_t mosi) {
    if (!storage.IsMounted()) [[unlikely]] {
        return 0xFFU;
    }
    if (!cs_active) [[unlikely]] {
        if (!is_initialized && warmup_bytes < 10) {
            warmup_bytes++;
        }
        return 0xFFU;
    }

    uint8_t miso = 0xFFU;
    switch (state) {
        case State::IDLE:
            HandleIdleState(mosi);
            break;
        case State::COMMAND_RECEIVE:
            HandleCommandReceiveState(mosi);
            break;
        case State::WAIT_RESPONSE:
            HandleWaitResponseState(miso);
            break;
        case State::SEND_RESPONSE:
            HandleSendResponseState(miso);
            break;
        case State::READ_PENDING:
            HandleReadPendingState(mosi, miso);
            break;
        case State::READ_DATA_DELAY:
            HandleReadDataDelayState(mosi, miso);
            break;
        case State::READ_DATA_TOKEN:
            HandleReadDataTokenState(mosi, miso);
            break;
        case State::READ_DATA_BLOCK:
            HandleReadDataBlockState(mosi, miso);
            break;
        case State::READ_DATA_CRC:
            HandleReadDataCrcState(mosi, miso);
            break;
        case State::WRITE_DATA_TOKEN:
            HandleWriteDataTokenState(mosi);
            break;
        case State::WRITE_DATA_BLOCK:
            HandleWriteDataBlockState(mosi);
            break;
        case State::WRITE_DATA_CRC:
            HandleWriteDataCrcState(mosi, miso);
            break;
        case State::WRITE_BUSY:
            HandleWriteBusyState(miso);
            break;
        case State::CMD12_BUSY:
            HandleCmd12BusyState(miso);
            break;
        default:
            state = State::IDLE;
            break;
    }
    return miso;
}

void SDCard::HandleIdleState(uint8_t mosi) {
    if ((mosi & 0xC0U) == 0x40U) {
        if (!is_initialized && warmup_bytes < 10) {
            return;
        }
        cmd_buffer[0] = mosi;
        cmd_bytes_received = 1;
        state = State::COMMAND_RECEIVE;
    }
}

void SDCard::HandleCommandReceiveState(uint8_t mosi) {
    if (static_cast<unsigned>(cmd_bytes_received) < cmd_buffer.size()) [[likely]] {
        cmd_buffer[static_cast<size_t>(cmd_bytes_received++)] = mosi;
        if (cmd_bytes_received == 6) [[unlikely]] {
            ProcessCommand();
        }
    } else {
        cmd_bytes_received = 0;
        state = State::IDLE;
    }
}

void SDCard::HandleWaitResponseState(uint8_t& miso) {
    // 1-byte SPI response turnaround gap (NCR delay)
    miso = 0xFFU;
    state = State::SEND_RESPONSE;
}

void SDCard::HandleSendResponseState(uint8_t& miso) {
    if (response_index >= 0 && static_cast<size_t>(response_index) < response_size) [[likely]] {
        miso = response_buffer[static_cast<size_t>(response_index++)];
        if (static_cast<size_t>(response_index) == response_size) [[likely]] {
            response_size = 0;
            uint8_t last_cmd = cmd_buffer[0] & 0x3FU;
            if ((last_cmd == kCmd24 || last_cmd == kCmd25) && !is_acmd) {
                state = State::WRITE_DATA_TOKEN;
            } else if ((last_cmd == kCmd17 || last_cmd == kCmd18) && !is_acmd) {
                state = State::READ_PENDING;
            } else if (last_cmd == kCmd12 && !is_acmd) {
                state = State::CMD12_BUSY;
            } else {
                state = State::IDLE;
                sd_status_byte = 0x00;
            }
        }
    } else {
        state = State::IDLE;
        sd_status_byte = 0x00;
    }
}

bool SDCard::CheckForStopCommand(uint8_t mosi) {
    if (is_read_multiblock && mosi == kCmd12WireByte) [[unlikely]] {
        is_read_multiblock = false;
        cmd_buffer[0] = mosi;
        cmd_bytes_received = 1;
        state = State::COMMAND_RECEIVE;
        return true;
    }
    return false;
}

void SDCard::HandleReadPendingState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) [[unlikely]] {
        miso = 0xFFU;
        return;
    }
    miso = 0xFFU;
    current_crc = crc_enabled ? SDCardCrc::ComputeCrc16(data_buffer) : 0xFFFFU;
    if (read_latency_enabled) {
        read_delay_bytes = static_cast<uint8_t>((NextRandom() % 20U) + 5U);
    } else {
        read_delay_bytes = 0;
    }
    state = State::READ_DATA_DELAY;
}

void SDCard::HandleReadDataDelayState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) {
        miso = 0xFFU;
        return;
    }
    miso = 0xFFU;
    if (read_delay_bytes > 0) {
        read_delay_bytes--;
    } else {
        state = State::READ_DATA_TOKEN;
    }
}

void SDCard::HandleReadDataTokenState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) {
        miso = 0xFFU;
        return;
    }
    miso = kTokenStartBlock;
    data_index = 0;
    state = State::READ_DATA_BLOCK;
}

void SDCard::HandleReadDataBlockState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) [[unlikely]] {
        miso = 0xFFU;
        return;
    }
    miso = data_buffer[static_cast<size_t>(data_index++)];
    if (data_index == static_cast<int>(kSectorSize)) [[unlikely]] {
        state = State::READ_DATA_CRC;
        data_index = 0;
    }
}

void SDCard::HandleReadDataCrcState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) {
        miso = 0xFFU;
        return;
    }
    if (data_index == 0) {
        miso = static_cast<uint8_t>((current_crc >> 8) & 0xFFU);
    } else {
        miso = static_cast<uint8_t>(current_crc & 0xFFU);
    }
    data_index++;
    if (data_index == 2) {
        if (is_read_multiblock) {
            current_lba++;
            if (current_lba >= storage.GetTotalBlocks()) {
                state = State::IDLE;
            } else {
                ReadBlockFromImage();
                state = State::READ_PENDING;
            }
        } else {
            state = State::IDLE;
        }
    }
}

void SDCard::HandleWriteDataTokenState(uint8_t mosi) {
    if (mosi == kTokenStartBlock || (is_write_multiblock && mosi == kTokenStartMultiWrite)) {
        data_index = 0;
        state = State::WRITE_DATA_BLOCK;
    } else if (is_write_multiblock && mosi == kTokenStopTran) {
        is_write_multiblock = false;
        write_busy_bytes = 5;
        state = State::WRITE_BUSY;
    } else if ((mosi & 0xF0U) == 0xF0U) {
    } else {
        state = State::IDLE;
    }
}

void SDCard::HandleWriteDataBlockState(uint8_t mosi) {
    data_buffer[static_cast<size_t>(data_index++)] = mosi;
    if (data_index == static_cast<int>(kSectorSize)) [[unlikely]] {
        state = State::WRITE_DATA_CRC;
        data_index = 0;
    }
}

void SDCard::HandleWriteDataCrcState(uint8_t mosi, uint8_t& miso) {
    if (data_index == 0) {
        received_crc = static_cast<uint16_t>(mosi) << 8;
    } else if (data_index == 1) {
        received_crc |= static_cast<uint16_t>(mosi);
    }

    data_index++;
    if (data_index == 3) {
        if (crc_enabled && received_crc != SDCardCrc::ComputeCrc16(data_buffer)) {
            miso = kDataRespCrcError;
            state = State::IDLE;
        } else {
            WriteBlockToImage();
            if (is_write_multiblock) {
                current_lba++;
            }
            miso = kDataRespAccepted;
            write_busy_bytes = 5;
            state = State::WRITE_BUSY;
        }
    }
}

void SDCard::HandleWriteBusyState(uint8_t& miso) {
    miso = 0x00U;
    if (write_busy_bytes > 0) {
        write_busy_bytes--;
    } else {
        miso = 0xFFU;
        if (is_write_multiblock) {
            state = State::WRITE_DATA_TOKEN;
        } else {
            state = State::IDLE;
        }
    }
}

void SDCard::HandleCmd12BusyState(uint8_t& miso) {
    if (cmd12_busy_bytes > 0) {
        cmd12_busy_bytes--;
        miso = 0x00U;
    } else {
        miso = 0xFFU;
        state = State::IDLE;
        sd_status_byte = 0x00;
    }
}

void SDCard::ProcessCommand() {
    uint8_t cmd = cmd_buffer[0] & 0x3FU;
    uint32_t arg = ByteUtils::ReadBE32(cmd_buffer, 1U);

    response_index = 0;
    response_size = 0;

    if (cmd == kCmd0 || cmd == kCmd8) {
        if (cmd_buffer[5] != SDCardCrc::ComputeCrc7(cmd_buffer)) {
            QueueResponse1(kR1IdleCrcError);
            return;
        }
    }

    if (is_acmd) {
        HandleAcmd(cmd, arg);
    } else {
        HandleStandardCmd(cmd, arg);
    }
}

void SDCard::HandleAcmd(uint8_t cmd, uint32_t arg) {
    is_acmd = false;
    switch (cmd) {
        case kAcmd41:
            HandleAcmd41(arg);
            break;
        default:
            QueueResponse1(kR1IllegalCmd);
            break;
    }
}

void SDCard::HandleAcmd41(uint32_t arg) {
    if (acmd41_attempts < acmd41_target_attempts) {
        acmd41_attempts++;
        QueueResponse1(kR1Idle);
    } else {
        is_sdhc = ((arg >> 30) & 1U) != 0;  // ACMD41 HCS bit
        QueueResponse1(kR1Ready);
        is_initialized = true;
    }
}

void SDCard::HandleStandardCmd(uint8_t cmd, uint32_t arg) {
    switch (cmd) {
        case kCmd0:
            HandleCmd0();
            break;
        case kCmd8:
            HandleCmd8(arg);
            break;
        case kCmd12:
            HandleCmd12();
            break;
        case kCmd13:
            HandleCmd13();
            break;
        case kCmd16:
            HandleCmd16();
            break;
        case kCmd17:
            HandleCmd17(arg);
            break;
        case kCmd18:
            HandleCmd18(arg);
            break;
        case kCmd24:
            HandleCmd24(arg);
            break;
        case kCmd25:
            HandleCmd25(arg);
            break;
        case kCmd55:
            HandleCmd55();
            break;
        case kCmd58:
            HandleCmd58();
            break;
        case kCmd59:
            HandleCmd59(arg);
            break;
        default:
            QueueResponse1(is_initialized ? kR1IllegalCmd : kR1IdleIllegal);
            break;
    }
}

void SDCard::HandleCmd0() {
    QueueResponse1(kR1Idle);
    is_initialized = false;
    acmd41_attempts = 0;
    acmd41_target_attempts = static_cast<uint8_t>((NextRandom() % 6U) + 1U);
}

void SDCard::HandleCmd8(uint32_t arg) {
    QueueResponse3(kR1Idle, arg & 0xFFFU);
}

void SDCard::HandleCmd12() {
    is_read_multiblock = false;
    cmd12_busy_bytes = 2;
    QueueResponse1(kR1Ready);
}

void SDCard::HandleCmd13() {
    QueueResponse2(is_initialized ? kR1Ready : kR1Idle, sd_status_byte);
}

void SDCard::HandleCmd16() {
    // Fixed 512-byte sector size
    QueueResponse1(is_initialized ? kR1Ready : kR1Idle);
}

bool SDCard::PrepareBlockTransfer(uint32_t arg, bool isMultiblock, bool isWrite) {
    if (!is_initialized) {
        QueueResponse1(kR1IdleIllegal);
        return false;
    }
    if (arg >= storage.GetTotalBlocks() && is_sdhc) {
        sd_status_byte |= kR1ParamError;
        QueueResponse1(kR1ParamError);
        return false;
    }
    current_lba = arg;
    if (!is_sdhc) {
        current_lba /= static_cast<uint32_t>(kSectorSize);
        if (current_lba >= storage.GetTotalBlocks()) {
            sd_status_byte |= kR1ParamError;
            QueueResponse1(kR1ParamError);
            return false;
        }
    }
    if (isWrite) {
        is_write_multiblock = isMultiblock;
    } else {
        is_read_multiblock = isMultiblock;
        ReadBlockFromImage();
    }
    QueueResponse1(kR1Ready);
    return true;
}

void SDCard::HandleCmd17(uint32_t arg) {
    PrepareBlockTransfer(arg, false, false);
}

void SDCard::HandleCmd18(uint32_t arg) {
    PrepareBlockTransfer(arg, true, false);
}

void SDCard::HandleCmd24(uint32_t arg) {
    PrepareBlockTransfer(arg, false, true);
}

void SDCard::HandleCmd25(uint32_t arg) {
    PrepareBlockTransfer(arg, true, true);
}

void SDCard::HandleCmd55() {
    QueueResponse1(is_initialized ? kR1Ready : kR1Idle);
    is_acmd = true;
}

void SDCard::HandleCmd58() {
    // OCR bit 30: Card Capacity Status
    uint32_t ocr = is_sdhc ? kOcrSdhc : kOcrSdsc;
    QueueResponse3(is_initialized ? kR1Ready : kR1Idle, ocr);
}

void SDCard::HandleCmd59(uint32_t arg) {
    crc_enabled = (arg & 1U) != 0;
    QueueResponse1(is_initialized ? kR1Ready : kR1Idle);
}

void SDCard::QueueResponse1(uint8_t response1) {
    response_buffer[0] = response1;
    response_size = 1;
    response_index = 0;
    state = State::WAIT_RESPONSE;
}

void SDCard::QueueResponse2(uint8_t response1, uint8_t response2) {
    response_buffer[0] = response1;
    response_buffer[1] = response2;
    response_size = 2;
    response_index = 0;
    state = State::WAIT_RESPONSE;
}

void SDCard::QueueResponse3(uint8_t response1, uint32_t response3) {
    response_buffer[0] = response1;
    ByteUtils::WriteBE32(response_buffer, 1U, response3);
    response_size = 5;
    response_index = 0;
    state = State::WAIT_RESPONSE;
}

void SDCard::ReadBlockFromImage() {
    storage.ReadBlock(current_lba, data_buffer);
}

void SDCard::WriteBlockToImage() {
    storage.WriteBlock(current_lba, data_buffer);
}

bool SDCard::SaveState(std::ostream& out) const {
    constexpr std::string_view kSdVer = "SD_VER:" PROJECT_VERSION;
    BinarySerializer::Serialize(out, kSdVer);

    ISerializable::Serialize(out, storage.GetMountedPath());

    ISerializable::Serialize(out, storage.IsMounted());
    ISerializable::Serialize(out, cs_active);
    ISerializable::Serialize(out, state);
    ISerializable::Serialize(out, last_miso);
    ISerializable::Serialize(out, cmd_buffer);
    ISerializable::Serialize(out, cmd_bytes_received);

    if (state == State::WAIT_RESPONSE || state == State::SEND_RESPONSE) {
        const uint8_t clampedSize = std::min<uint8_t>(response_size, static_cast<uint8_t>(response_buffer.size()));
        ISerializable::Serialize(out, clampedSize);
        if (clampedSize > 0) {
            BinarySerializer::Serialize(out, std::span<const uint8_t>(response_buffer.data(), clampedSize));
        }
    }

    ISerializable::Serialize(out, response_index);
    ISerializable::Serialize(out, data_buffer);
    ISerializable::Serialize(out, data_index);
    ISerializable::Serialize(out, current_lba);
    ISerializable::Serialize(out, is_acmd);
    ISerializable::Serialize(out, is_initialized);
    ISerializable::Serialize(out, is_sdhc);
    ISerializable::Serialize(out, is_read_multiblock);
    ISerializable::Serialize(out, is_write_multiblock);
    ISerializable::Serialize(out, sd_status_byte);

    ISerializable::Serialize(out, storage.IsReadOnly());
    ISerializable::Serialize(out, warmup_bytes);
    ISerializable::Serialize(out, acmd41_attempts);
    ISerializable::Serialize(out, acmd41_target_attempts);
    ISerializable::Serialize(out, write_busy_bytes);
    ISerializable::Serialize(out, cmd12_busy_bytes);
    
    ISerializable::Serialize(out, read_delay_bytes);
    ISerializable::Serialize(out, crc_enabled);
    ISerializable::Serialize(out, read_latency_enabled);
    ISerializable::Serialize(out, current_crc);
    ISerializable::Serialize(out, received_crc);
    ISerializable::Serialize(out, storage.GetTotalBlocks());

    return out.good();
}

bool SDCard::LoadState(std::istream& inStream) {
    std::string firstStr;
    ISerializable::Deserialize(inStream, firstStr);
    
    bool is_old_format = false;
    std::string savedPath;
    if (firstStr.find("SD_VER:") == 0) {
        ISerializable::Deserialize(inStream, savedPath);
    } else {
        is_old_format = true;
        savedPath = firstStr;
    }

    bool savedMounted = false;
    ISerializable::Deserialize(inStream, savedMounted);
    ISerializable::Deserialize(inStream, cs_active);
    ISerializable::Deserialize(inStream, state);
    ISerializable::Deserialize(inStream, last_miso);
    ISerializable::Deserialize(inStream, cmd_buffer);
    ISerializable::Deserialize(inStream, cmd_bytes_received);

    response_buffer.fill(0);
    response_size = 0;
    if (state == State::WAIT_RESPONSE || state == State::SEND_RESPONSE) {
        uint8_t savedSize = 0;
        ISerializable::Deserialize(inStream, savedSize);
        if (!inStream.good() || savedSize > response_buffer.size()) {
            inStream.setstate(std::ios::failbit);
            return false;
        }
        response_size = savedSize;
        if (savedSize > 0) {
            BinarySerializer::Deserialize(inStream, std::span<uint8_t>(response_buffer.data(), savedSize));
        }
    }

    ISerializable::Deserialize(inStream, response_index);
    ISerializable::Deserialize(inStream, data_buffer);
    ISerializable::Deserialize(inStream, data_index);
    ISerializable::Deserialize(inStream, current_lba);
    ISerializable::Deserialize(inStream, is_acmd);
    ISerializable::Deserialize(inStream, is_initialized);
    ISerializable::Deserialize(inStream, is_sdhc);

    bool savedReadOnly = false;
    uint32_t savedTotalBlocks = 0;
    if (is_old_format) {
        savedReadOnly = false;
        warmup_bytes = 10;
        acmd41_attempts = 0;
        acmd41_target_attempts = 1;
        write_busy_bytes = 0;
        cmd12_busy_bytes = 0;
        read_delay_bytes = 0;
        crc_enabled = false;
        read_latency_enabled = false;
        current_crc = 0;
        received_crc = 0;
        is_read_multiblock = false;
        is_write_multiblock = false;
        savedTotalBlocks = 0;
        sd_status_byte = 0x00;
    } else {
        ISerializable::Deserialize(inStream, is_read_multiblock);
        ISerializable::Deserialize(inStream, is_write_multiblock);
        ISerializable::Deserialize(inStream, sd_status_byte);
        ISerializable::Deserialize(inStream, savedReadOnly);
        ISerializable::Deserialize(inStream, warmup_bytes);
        ISerializable::Deserialize(inStream, acmd41_attempts);
        ISerializable::Deserialize(inStream, acmd41_target_attempts);
        ISerializable::Deserialize(inStream, write_busy_bytes);
        ISerializable::Deserialize(inStream, cmd12_busy_bytes);
        ISerializable::Deserialize(inStream, read_delay_bytes);
        ISerializable::Deserialize(inStream, crc_enabled);
        ISerializable::Deserialize(inStream, read_latency_enabled);
        ISerializable::Deserialize(inStream, current_crc);
        ISerializable::Deserialize(inStream, received_crc);
        ISerializable::Deserialize(inStream, savedTotalBlocks);
    }

    storage.RemountFromState(savedPath, savedMounted, savedReadOnly, savedTotalBlocks);

    return inStream.good();
}

uint32_t SDCard::NextRandom() noexcept {
    uint32_t x = rngState;
    if (x == 0U) {
        x = 0x6D2B79F5U;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState = x;
    return x;
}

}  // namespace Hardware
