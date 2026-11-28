#include "Disassembler.h"

#include <array>
#include <cstddef>
#include <utility>

#include "Hardware/CPU/Instructions/InstructionSet.h"

namespace Hardware {

namespace {

constexpr char kHex[] = "0123456789ABCDEF";

inline void FormatHex2(char* dst, uint8_t val) noexcept {
    dst[0] = kHex[(val >> 4) & 0x0FU];
    dst[1] = kHex[val & 0x0FU];
}

inline void FormatHex4(char* dst, uint16_t val) noexcept {
    dst[0] = kHex[(val >> 12) & 0x0FU];
    dst[1] = kHex[(val >> 8) & 0x0FU];
    dst[2] = kHex[(val >> 4) & 0x0FU];
    dst[3] = kHex[val & 0x0FU];
}

}  // namespace

DecodedInstruction Disassembler::DecodeInstruction(const Bus& bus, uint16_t addr) noexcept {
    DecodedInstruction inst;
    inst.address = addr;
    inst.size = 1;

    uint8_t flags = bus.GetCDL(addr);
    bool isOpcode = (flags & CDL_OPCODE) != 0;
    bool isData = (flags & (CDL_DATA | CDL_ZP_POINTER | CDL_OPERAND)) != 0;

    if (!isOpcode && isData) {
        inst.opcode = bus.ReadDirect(addr);
        inst.isDataByte = true;
        inst.operandValue = inst.opcode;
        inst.mode = AddressingMode::Implied;
        return inst;
    }

    inst.opcode = bus.ReadDirect(addr);
    const InstructionInfo& info = OpcodeTable[inst.opcode];
    inst.mode = info.mode;

    switch (info.mode) {
        case AddressingMode::Implied:
        case AddressingMode::Accumulator:
            inst.size = 1;
            inst.operandValue = 0;
            break;
        case AddressingMode::Immediate:
        case AddressingMode::ZeroPage:
        case AddressingMode::ZeroPageX:
        case AddressingMode::ZeroPageY:
        case AddressingMode::IndirectX:
        case AddressingMode::IndirectY:
        case AddressingMode::ZeroPageIndirect:
            inst.size = 2;
            inst.operandValue = bus.ReadDirect(addr + 1);
            break;
        case AddressingMode::Absolute:
        case AddressingMode::AbsoluteX:
        case AddressingMode::AbsoluteY:
        case AddressingMode::Indirect:
        case AddressingMode::AbsoluteIndexedIndirect: {
            inst.size = 3;
            uint8_t low = bus.ReadDirect(addr + 1);
            uint8_t high = bus.ReadDirect(addr + 2);
            inst.operandValue = static_cast<uint16_t>(low | (high << 8));
            break;
        }
        case AddressingMode::Relative: {
            inst.size = 2;
            auto offset = static_cast<int8_t>(bus.ReadDirect(addr + 1));
            inst.operandValue = static_cast<uint16_t>(addr + 2 + offset);
            break;
        }
        case AddressingMode::ZeroPageRelative: {
            inst.size = 3;
            auto rel = static_cast<int8_t>(bus.ReadDirect(addr + 2));
            inst.operandValue = static_cast<uint16_t>(addr + 3 + rel);
            break;
        }
        default:
            std::unreachable();
    }
    return inst;
}

DisassembledInstruction Disassembler::Disassemble(const Bus& bus, uint16_t addr) {
    DecodedInstruction decoded = DecodeInstruction(bus, addr);

    DisassembledInstruction inst;
    inst.size = decoded.size;
    inst.operandValue = decoded.operandValue;
    inst.hasOperand = decoded.size > 1;
    inst.mode = decoded.mode;

    std::array<char, 4> addrBuf{};
    FormatHex4(addrBuf.data(), addr);
    inst.address.assign(addrBuf.data(), 4);

    if (decoded.isDataByte) {
        std::array<char, 3> byteBuf{};
        FormatHex2(byteBuf.data(), decoded.opcode);
        byteBuf[2] = ' ';
        inst.bytes.assign(byteBuf.data(), 3);
        inst.mnemonic = ".byte";
        std::array<char, 3> opBuf{};
        opBuf[0] = '$';
        FormatHex2(opBuf.data() + 1, decoded.opcode);
        inst.operands.assign(opBuf.data(), 3);
        return inst;
    }

    const InstructionInfo& info = OpcodeTable[decoded.opcode];
    inst.mnemonic = info.mnemonic;

    std::array<char, 8> byteBuf{};
    FormatHex2(byteBuf.data(), decoded.opcode);
    byteBuf[2] = ' ';
    std::size_t byteLen = 3;

    std::array<char, 12> opBuf{};
    std::size_t opLen = 0;

    switch (decoded.mode) {
        case AddressingMode::Implied:
            break;
        case AddressingMode::Accumulator:
            opBuf[0] = 'A';
            opLen = 1;
            break;
        case AddressingMode::Immediate: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '#';
            opBuf[1] = '$';
            FormatHex2(opBuf.data() + 2, val);
            opLen = 4;
            break;
        }
        case AddressingMode::ZeroPage: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '$';
            FormatHex2(opBuf.data() + 1, val);
            opLen = 3;
            break;
        }
        case AddressingMode::ZeroPageX: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '$';
            FormatHex2(opBuf.data() + 1, val);
            opBuf[3] = ',';
            opBuf[4] = 'X';
            opLen = 5;
            break;
        }
        case AddressingMode::ZeroPageY: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '$';
            FormatHex2(opBuf.data() + 1, val);
            opBuf[3] = ',';
            opBuf[4] = 'Y';
            opLen = 5;
            break;
        }
        case AddressingMode::Absolute: {
            const auto low = static_cast<uint8_t>(decoded.operandValue & 0xFFU);
            const auto high = static_cast<uint8_t>((decoded.operandValue >> 8) & 0xFFU);
            FormatHex2(byteBuf.data() + 3, low);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, high);
            byteLen = 8;
            opBuf[0] = '$';
            FormatHex4(opBuf.data() + 1, decoded.operandValue);
            opLen = 5;
            break;
        }
        case AddressingMode::AbsoluteX: {
            const auto low = static_cast<uint8_t>(decoded.operandValue & 0xFFU);
            const auto high = static_cast<uint8_t>((decoded.operandValue >> 8) & 0xFFU);
            FormatHex2(byteBuf.data() + 3, low);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, high);
            byteLen = 8;
            opBuf[0] = '$';
            FormatHex4(opBuf.data() + 1, decoded.operandValue);
            opBuf[5] = ',';
            opBuf[6] = 'X';
            opLen = 7;
            break;
        }
        case AddressingMode::AbsoluteY: {
            const auto low = static_cast<uint8_t>(decoded.operandValue & 0xFFU);
            const auto high = static_cast<uint8_t>((decoded.operandValue >> 8) & 0xFFU);
            FormatHex2(byteBuf.data() + 3, low);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, high);
            byteLen = 8;
            opBuf[0] = '$';
            FormatHex4(opBuf.data() + 1, decoded.operandValue);
            opBuf[5] = ',';
            opBuf[6] = 'Y';
            opLen = 7;
            break;
        }
        case AddressingMode::Indirect: {
            const auto low = static_cast<uint8_t>(decoded.operandValue & 0xFFU);
            const auto high = static_cast<uint8_t>((decoded.operandValue >> 8) & 0xFFU);
            FormatHex2(byteBuf.data() + 3, low);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, high);
            byteLen = 8;
            opBuf[0] = '(';
            opBuf[1] = '$';
            FormatHex4(opBuf.data() + 2, decoded.operandValue);
            opBuf[6] = ')';
            opLen = 7;
            break;
        }
        case AddressingMode::IndirectX: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '(';
            opBuf[1] = '$';
            FormatHex2(opBuf.data() + 2, val);
            opBuf[4] = ',';
            opBuf[5] = 'X';
            opBuf[6] = ')';
            opLen = 7;
            break;
        }
        case AddressingMode::IndirectY: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '(';
            opBuf[1] = '$';
            FormatHex2(opBuf.data() + 2, val);
            opBuf[4] = ')';
            opBuf[5] = ',';
            opBuf[6] = 'Y';
            opLen = 7;
            break;
        }
        case AddressingMode::Relative: {
            const auto offsetByte = static_cast<uint8_t>(decoded.operandValue - static_cast<uint16_t>(addr + 2));
            FormatHex2(byteBuf.data() + 3, offsetByte);
            byteLen = 5;
            opBuf[0] = '$';
            FormatHex4(opBuf.data() + 1, decoded.operandValue);
            opLen = 5;
            break;
        }
        case AddressingMode::ZeroPageIndirect: {
            const auto val = static_cast<uint8_t>(decoded.operandValue);
            FormatHex2(byteBuf.data() + 3, val);
            byteLen = 5;
            opBuf[0] = '(';
            opBuf[1] = '$';
            FormatHex2(opBuf.data() + 2, val);
            opBuf[4] = ')';
            opLen = 5;
            break;
        }
        case AddressingMode::AbsoluteIndexedIndirect: {
            const auto low = static_cast<uint8_t>(decoded.operandValue & 0xFFU);
            const auto high = static_cast<uint8_t>((decoded.operandValue >> 8) & 0xFFU);
            FormatHex2(byteBuf.data() + 3, low);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, high);
            byteLen = 8;
            opBuf[0] = '(';
            opBuf[1] = '$';
            FormatHex4(opBuf.data() + 2, decoded.operandValue);
            opBuf[6] = ',';
            opBuf[7] = 'X';
            opBuf[8] = ')';
            opLen = 9;
            break;
        }
        case AddressingMode::ZeroPageRelative: {
            const uint8_t zpg = bus.ReadDirect(addr + 1);
            const auto rel = static_cast<uint8_t>(decoded.operandValue - static_cast<uint16_t>(addr + 3));
            FormatHex2(byteBuf.data() + 3, zpg);
            byteBuf[5] = ' ';
            FormatHex2(byteBuf.data() + 6, rel);
            byteLen = 8;
            opBuf[0] = '$';
            FormatHex2(opBuf.data() + 1, zpg);
            opBuf[3] = ',';
            opBuf[4] = ' ';
            opBuf[5] = '$';
            FormatHex4(opBuf.data() + 6, decoded.operandValue);
            opLen = 10;
            break;
        }
        default:
            std::unreachable();
    }

    inst.bytes.assign(byteBuf.data(), byteLen);
    inst.operands.assign(opBuf.data(), opLen);

    return inst;
}

}  // namespace Hardware
