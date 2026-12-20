#include "Hardware/Storage/SDCard.h"
#include "Hardware/Storage/SDCardCrc.h"
#include "Hardware/Core/ISerializable.h"

#include <algorithm>
#include <iostream>
#include <span>
#include <string_view>

#ifndef PROJECT_VERSION
#define PROJECT_VERSION "unknown"
#endif

namespace Hardware {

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
            if ((last_cmd == 24U || last_cmd == 25U) && !is_acmd) {
                state = State::WRITE_DATA_TOKEN;
            } else if ((last_cmd == 17U || last_cmd == 18U) && !is_acmd) {
                state = State::READ_PENDING;
            } else if (last_cmd == 12U && !is_acmd) {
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
    if (is_read_multiblock && mosi == 0x4CU) [[unlikely]] {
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
    miso = 0xFEU;
    data_index = 0;
    state = State::READ_DATA_BLOCK;
}

void SDCard::HandleReadDataBlockState(uint8_t mosi, uint8_t& miso) {
    if (CheckForStopCommand(mosi)) [[unlikely]] {
        miso = 0xFFU;
        return;
    }
    miso = data_buffer[static_cast<size_t>(data_index++)];
    if (data_index == 512) [[unlikely]] {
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
    if (mosi == 0xFEU || (is_write_multiblock && mosi == 0xFCU)) {
        data_index = 0;
        state = State::WRITE_DATA_BLOCK;
    } else if (is_write_multiblock && mosi == 0xFDU) {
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
    if (data_index == 512) [[unlikely]] {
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
            miso = 0x0BU;
            state = State::IDLE;
        } else {
            WriteBlockToImage();
            if (is_write_multiblock) {
                current_lba++;
            }
            miso = 0x05U;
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
    uint32_t arg = (static_cast<uint32_t>(cmd_buffer[1]) << 24) | (static_cast<uint32_t>(cmd_buffer[2]) << 16) |
                   (static_cast<uint32_t>(cmd_buffer[3]) << 8) | static_cast<uint32_t>(cmd_buffer[4]);

    response_index = 0;
    response_size = 0;

    if (cmd == 0 || cmd == 8) {
        if (cmd_buffer[5] != SDCardCrc::ComputeCrc7(cmd_buffer)) {
            QueueResponse1(0x09U);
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
        case 41:
            HandleAcmd41(arg);
            break;
        default:
            QueueResponse1(0x04U);
            break;
    }
}

void SDCard::HandleAcmd41(uint32_t arg) {
    if (acmd41_attempts < acmd41_target_attempts) {
        acmd41_attempts++;
        QueueResponse1(0x01U);
    } else {
        is_sdhc = ((arg >> 30) & 1U) != 0;  // ACMD41 HCS bit
        QueueResponse1(0x00U);
        is_initialized = true;
    }
}

void SDCard::HandleStandardCmd(uint8_t cmd, uint32_t arg) {
    switch (cmd) {
        case 0:
            HandleCmd0();
            break;
        case 8:
            HandleCmd8(arg);
            break;
        case 12:
            HandleCmd12();
            break;
        case 13:
            HandleCmd13();
            break;
        case 16:
            HandleCmd16();
            break;
        case 17:
            HandleCmd17(arg);
            break;
        case 18:
            HandleCmd18(arg);
            break;
        case 24:
            HandleCmd24(arg);
            break;
        case 25:
            HandleCmd25(arg);
            break;
        case 55:
            HandleCmd55();
            break;
        case 58:
            HandleCmd58();
            break;
        case 59:
            HandleCmd59(arg);
            break;
        default:
            QueueResponse1(is_initialized ? 0x04U : 0x05U);
            break;
    }
}

void SDCard::HandleCmd0() {
    QueueResponse1(0x01U);
    is_initialized = false;
    acmd41_attempts = 0;
    acmd41_target_attempts = static_cast<uint8_t>((NextRandom() % 6U) + 1U);
}

void SDCard::HandleCmd8(uint32_t arg) {
    QueueResponse7(0x01U, arg & 0xFFFU);
}

void SDCard::HandleCmd12() {
    is_read_multiblock = false;
    cmd12_busy_bytes = 2;
    QueueResponse1(0x00U);
}

void SDCard::HandleCmd13() {
    QueueResponse2(is_initialized ? 0x00U : 0x01U, sd_status_byte);
}

void SDCard::HandleCmd16() {
    // Fixed 512-byte sector size
    QueueResponse1(is_initialized ? 0x00U : 0x01U);
}

bool SDCard::PrepareBlockTransfer(uint32_t arg, State nextState, bool isMultiblock, bool isWrite) {
    (void)nextState;
    if (!is_initialized) {
        QueueResponse1(0x05U);
        return false;
    }
    if (arg >= storage.GetTotalBlocks() && is_sdhc) {
        sd_status_byte |= 0x40U;
        QueueResponse1(0x40U);
        return false;
    }
    current_lba = arg;
    if (!is_sdhc) {
        current_lba /= 512U;
        if (current_lba >= storage.GetTotalBlocks()) {
            sd_status_byte |= 0x40U;
            QueueResponse1(0x40U);
            return false;
        }
    }
    if (isWrite) {
        is_write_multiblock = isMultiblock;
    } else {
        is_read_multiblock = isMultiblock;
        ReadBlockFromImage();
    }
    QueueResponse1(0x00U);
    return true;
}

void SDCard::HandleCmd17(uint32_t arg) {
    PrepareBlockTransfer(arg, State::READ_PENDING, false, false);
}

void SDCard::HandleCmd18(uint32_t arg) {
    PrepareBlockTransfer(arg, State::READ_PENDING, true, false);
}

void SDCard::HandleCmd24(uint32_t arg) {
    PrepareBlockTransfer(arg, State::WRITE_DATA_TOKEN, false, true);
}

void SDCard::HandleCmd25(uint32_t arg) {
    PrepareBlockTransfer(arg, State::WRITE_DATA_TOKEN, true, true);
}

void SDCard::HandleCmd55() {
    QueueResponse1(is_initialized ? 0x00U : 0x01U);
    is_acmd = true;
}

void SDCard::HandleCmd58() {
    // OCR bit 30: Card Capacity Status
    uint32_t ocr = is_sdhc ? 0xC0FF8000U : 0x80FF8000U;
    QueueResponse3(is_initialized ? 0x00U : 0x01U, ocr);
}

void SDCard::HandleCmd59(uint32_t arg) {
    crc_enabled = (arg & 1U) != 0;
    QueueResponse1(is_initialized ? 0x00U : 0x01U);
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
    response_buffer[1] = static_cast<uint8_t>((response3 >> 24) & 0xFFU);
    response_buffer[2] = static_cast<uint8_t>((response3 >> 16) & 0xFFU);
    response_buffer[3] = static_cast<uint8_t>((response3 >> 8) & 0xFFU);
    response_buffer[4] = static_cast<uint8_t>(response3 & 0xFFU);
    response_size = 5;
    response_index = 0;
    state = State::WAIT_RESPONSE;
}

void SDCard::QueueResponse7(uint8_t response1, uint32_t response7) {
    QueueResponse3(response1, response7);
}

void SDCard::ReadBlockFromImage() {
    storage.ReadBlock(current_lba, data_buffer);
}

void SDCard::WriteBlockToImage() {
    storage.WriteBlock(current_lba, data_buffer);
}

bool SDCard::SaveState(std::ostream& out) const {
    storage.FlushIfDirty();

    std::string verStr = "SD_VER:" + std::string(PROJECT_VERSION);
    ISerializable::Serialize(out, verStr);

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
