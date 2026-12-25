#pragma once

#include <cstdint>

namespace Hardware {

using Byte = uint8_t;
using Word = uint16_t;

constexpr Word ROM_SIZE = 0x8000;

constexpr Word ACIA_DATA = 0x5000;
constexpr Word ACIA_STATUS = 0x5001;
constexpr Word ACIA_CMD = 0x5002;
constexpr Word ACIA_CTRL = 0x5003;

constexpr Word PORTB = 0x6000;
constexpr Word PORTA = 0x6001;
constexpr Word DDRB = 0x6002;
constexpr Word DDRA = 0x6003;
constexpr Word T1C_L = 0x6004;
constexpr Word T1C_H = 0x6005;
constexpr Word T1L_L = 0x6006;
constexpr Word T1L_H = 0x6007;
constexpr Word T2C_L = 0x6008;
constexpr Word T2C_H = 0x6009;
constexpr Word VIA_SR = 0x600A;
constexpr Word ACR = 0x600B;
constexpr Word PCR = 0x600C;
constexpr Word IFR = 0x600D;
constexpr Word IER = 0x600E;
constexpr Word ORA_NH = 0x600F;

namespace DefaultMap {

constexpr Word RAM_START = 0x0000;
constexpr Word RAM_END = 0x7FFF;
constexpr Word ROM_START = 0x8000;
constexpr Word ROM_END = 0xFFFF;
constexpr Word ACIA_START = 0x5000;
constexpr Word ACIA_END = 0x5003;
constexpr Word VIA_START = 0x6000;
constexpr Word VIA_END = 0x600F;
constexpr Word ESP_START = 0x5004;
constexpr Word ESP_END = 0x5007;
constexpr Word SD_START = 0x5008;
constexpr Word SD_END = 0x500B;
constexpr Word SID_START = 0x4800;
constexpr Word SID_END = 0x481F;
constexpr Word GPU_START = 0x2000;
constexpr Word GPU_END = 0x3FFF;

}  // namespace DefaultMap

}  // namespace Hardware
