#pragma once
#include <cstdint>
#include <utility>

#include "Hardware/Core/Bus.h"

namespace Hardware {

class CPU;

namespace CPUDispatch {

template <bool Debug>
[[gnu::noinline]] int Dispatch(CPU& cpu, Bus& bus);

}  // namespace CPUDispatch

}  // namespace Hardware

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/Arithmetic.h"
#include "Hardware/CPU/Instructions/BitManipulation.h"
#include "Hardware/CPU/Instructions/Branch.h"
#include "Hardware/CPU/Instructions/ControlFlow.h"
#include "Hardware/CPU/Instructions/Flags.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/CPU/Instructions/LoadStore.h"
#include "Hardware/CPU/Instructions/Logical.h"
#include "Hardware/CPU/Instructions/Registers.h"
#include "Hardware/CPU/Instructions/Stack.h"

using namespace Hardware::Instructions;

namespace Hardware::CPUDispatch {

template <bool Debug>
[[gnu::noinline]] int Dispatch(CPU& cpu, Bus& bus) {
    Byte opcode = cpu.FetchOpcode<Debug>(bus);

#define HOT_OPCODE_LIST(X)                                                                                             \
    X(INS_LDA_IM, LDA::ExecuteImmediate, CYC_INS_LDA_IM)                                                               \
    X(INS_LDA_ZP, LDA::ExecuteZP, CYC_INS_LDA_ZP)                                                                      \
    X(INS_LDA_ZPX, LDA::ExecuteZPX, CYC_INS_LDA_ZPX)                                                                   \
    X(INS_LDA_ABS, LDA::ExecuteABS, CYC_INS_LDA_ABS)                                                                   \
    X(INS_LDA_ABSX, LDA::ExecuteABSX, CYC_INS_LDA_ABSX)                                                                \
    X(INS_LDA_ABSY, LDA::ExecuteABSY, CYC_INS_LDA_ABSY)                                                                \
    X(INS_LDA_INDX, LDA::ExecuteINDX, CYC_INS_LDA_INDX)                                                                \
    X(INS_LDA_INDY, LDA::ExecuteINDY, CYC_INS_LDA_INDY)                                                                \
    X(INS_LDA_IND_ZP, LDA::ExecuteIND_ZP, CYC_INS_LDA_IND_ZP)                                                          \
    X(INS_LDX_IM, LDX::ExecuteImmediate, CYC_INS_LDX_IM)                                                               \
    X(INS_LDX_ZP, LDX::ExecuteZP, CYC_INS_LDX_ZP)                                                                      \
    X(INS_LDX_ZPY, LDX::ExecuteZPY, CYC_INS_LDX_ZPY)                                                                   \
    X(INS_LDX_ABS, LDX::ExecuteABS, CYC_INS_LDX_ABS)                                                                   \
    X(INS_LDX_ABSY, LDX::ExecuteABSY, CYC_INS_LDX_ABSY)                                                                \
    X(INS_LDY_IM, LDY::ExecuteImmediate, CYC_INS_LDY_IM)                                                               \
    X(INS_LDY_ZP, LDY::ExecuteZP, CYC_INS_LDY_ZP)                                                                      \
    X(INS_LDY_ZPX, LDY::ExecuteZPX, CYC_INS_LDY_ZPX)                                                                   \
    X(INS_LDY_ABS, LDY::ExecuteABS, CYC_INS_LDY_ABS)                                                                   \
    X(INS_LDY_ABSX, LDY::ExecuteABSX, CYC_INS_LDY_ABSX)                                                                \
    X(INS_STA_ZP, STA::ExecuteZP, CYC_INS_STA_ZP)                                                                      \
    X(INS_STA_ZPX, STA::ExecuteZPX, CYC_INS_STA_ZPX)                                                                   \
    X(INS_STA_ABS, STA::ExecuteABS, CYC_INS_STA_ABS)                                                                   \
    X(INS_STA_ABSX, STA::ExecuteABSX, CYC_INS_STA_ABSX)                                                                \
    X(INS_STA_ABSY, STA::ExecuteABSY, CYC_INS_STA_ABSY)                                                                \
    X(INS_STA_INDX, STA::ExecuteINDX, CYC_INS_STA_INDX)                                                                \
    X(INS_STA_INDY, STA::ExecuteINDY, CYC_INS_STA_INDY)                                                                \
    X(INS_STA_IND_ZP, STA::ExecuteIND_ZP, CYC_INS_STA_IND_ZP)                                                          \
    X(INS_STX_ZP, STX::ExecuteZP, CYC_INS_STX_ZP)                                                                      \
    X(INS_STX_ZPY, STX::ExecuteZPY, CYC_INS_STX_ZPY)                                                                   \
    X(INS_STX_ABS, STX::ExecuteABS, CYC_INS_STX_ABS)                                                                   \
    X(INS_STY_ZP, STY::ExecuteZP, CYC_INS_STY_ZP)                                                                      \
    X(INS_STY_ZPX, STY::ExecuteZPX, CYC_INS_STY_ZPX)                                                                   \
    X(INS_STY_ABS, STY::ExecuteABS, CYC_INS_STY_ABS)                                                                   \
    X(INS_STZ_ZP, STZ::ExecuteZP, CYC_INS_STZ_ZP)                                                                      \
    X(INS_STZ_ZPX, STZ::ExecuteZPX, CYC_INS_STZ_ZPX)                                                                   \
    X(INS_STZ_ABS, STZ::ExecuteABS, CYC_INS_STZ_ABS)                                                                   \
    X(INS_STZ_ABSX, STZ::ExecuteABSX, CYC_INS_STZ_ABSX)                                                                \
    X(INS_ADC_IM, ADC::ExecuteImmediate, CYC_INS_ADC_IM)                                                               \
    X(INS_ADC_ZP, ADC::ExecuteZP, CYC_INS_ADC_ZP)                                                                      \
    X(INS_ADC_ZPX, ADC::ExecuteZPX, CYC_INS_ADC_ZPX)                                                                   \
    X(INS_ADC_ABS, ADC::ExecuteABS, CYC_INS_ADC_ABS)                                                                   \
    X(INS_ADC_ABSX, ADC::ExecuteABSX, CYC_INS_ADC_ABSX)                                                                \
    X(INS_ADC_ABSY, ADC::ExecuteABSY, CYC_INS_ADC_ABSY)                                                                \
    X(INS_ADC_INDX, ADC::ExecuteINDX, CYC_INS_ADC_INDX)                                                                \
    X(INS_ADC_INDY, ADC::ExecuteINDY, CYC_INS_ADC_INDY)                                                                \
    X(INS_ADC_IND_ZP, ADC::ExecuteIND_ZP, CYC_INS_ADC_IND_ZP)                                                          \
    X(INS_SBC_IM, SBC::ExecuteImmediate, CYC_INS_SBC_IM)                                                               \
    X(INS_SBC_ZP, SBC::ExecuteZP, CYC_INS_SBC_ZP)                                                                      \
    X(INS_SBC_ZPX, SBC::ExecuteZPX, CYC_INS_SBC_ZPX)                                                                   \
    X(INS_SBC_ABS, SBC::ExecuteABS, CYC_INS_SBC_ABS)                                                                   \
    X(INS_SBC_ABSX, SBC::ExecuteABSX, CYC_INS_SBC_ABSX)                                                                \
    X(INS_SBC_ABSY, SBC::ExecuteABSY, CYC_INS_SBC_ABSY)                                                                \
    X(INS_SBC_INDX, SBC::ExecuteINDX, CYC_INS_SBC_INDX)                                                                \
    X(INS_SBC_INDY, SBC::ExecuteINDY, CYC_INS_SBC_INDY)                                                                \
    X(INS_SBC_IND_ZP, SBC::ExecuteIND_ZP, CYC_INS_SBC_IND_ZP)                                                          \
    X(INS_AND_IM, AND::ExecuteImmediate, CYC_INS_AND_IM)                                                               \
    X(INS_AND_ZP, AND::ExecuteZP, CYC_INS_AND_ZP)                                                                      \
    X(INS_AND_ZPX, AND::ExecuteZPX, CYC_INS_AND_ZPX)                                                                   \
    X(INS_AND_ABS, AND::ExecuteABS, CYC_INS_AND_ABS)                                                                   \
    X(INS_AND_ABSX, AND::ExecuteABSX, CYC_INS_AND_ABSX)                                                                \
    X(INS_AND_ABSY, AND::ExecuteABSY, CYC_INS_AND_ABSY)                                                                \
    X(INS_AND_INDX, AND::ExecuteINDX, CYC_INS_AND_INDX)                                                                \
    X(INS_AND_INDY, AND::ExecuteINDY, CYC_INS_AND_INDY)                                                                \
    X(INS_AND_IND_ZP, AND::ExecuteIND_ZP, CYC_INS_AND_IND_ZP)                                                          \
    X(INS_ORA_IM, ORA::ExecuteImmediate, CYC_INS_ORA_IM)                                                               \
    X(INS_ORA_ZP, ORA::ExecuteZP, CYC_INS_ORA_ZP)                                                                      \
    X(INS_ORA_ZPX, ORA::ExecuteZPX, CYC_INS_ORA_ZPX)                                                                   \
    X(INS_ORA_ABS, ORA::ExecuteABS, CYC_INS_ORA_ABS)                                                                   \
    X(INS_ORA_ABSX, ORA::ExecuteABSX, CYC_INS_ORA_ABSX)                                                                \
    X(INS_ORA_ABSY, ORA::ExecuteABSY, CYC_INS_ORA_ABSY)                                                                \
    X(INS_ORA_INDX, ORA::ExecuteINDX, CYC_INS_ORA_INDX)                                                                \
    X(INS_ORA_INDY, ORA::ExecuteINDY, CYC_INS_ORA_INDY)                                                                \
    X(INS_ORA_IND_ZP, ORA::ExecuteIND_ZP, CYC_INS_ORA_IND_ZP)                                                          \
    X(INS_EOR_IM, EOR::ExecuteImmediate, CYC_INS_EOR_IM)                                                               \
    X(INS_EOR_ZP, EOR::ExecuteZP, CYC_INS_EOR_ZP)                                                                      \
    X(INS_EOR_ZPX, EOR::ExecuteZPX, CYC_INS_EOR_ZPX)                                                                   \
    X(INS_EOR_ABS, EOR::ExecuteABS, CYC_INS_EOR_ABS)                                                                   \
    X(INS_EOR_ABSX, EOR::ExecuteABSX, CYC_INS_EOR_ABSX)                                                                \
    X(INS_EOR_ABSY, EOR::ExecuteABSY, CYC_INS_EOR_ABSY)                                                                \
    X(INS_EOR_INDX, EOR::ExecuteINDX, CYC_INS_EOR_INDX)                                                                \
    X(INS_EOR_INDY, EOR::ExecuteINDY, CYC_INS_EOR_INDY)                                                                \
    X(INS_EOR_IND_ZP, EOR::ExecuteIND_ZP, CYC_INS_EOR_IND_ZP)                                                          \
    X(INS_BIT_IM, BIT::ExecuteImmediate, CYC_INS_BIT_IM)                                                               \
    X(INS_BIT_ZP, BIT::ExecuteZP, CYC_INS_BIT_ZP)                                                                      \
    X(INS_BIT_ZPX, BIT::ExecuteZPX, CYC_INS_BIT_ZPX)                                                                   \
    X(INS_BIT_ABS, BIT::ExecuteABS, CYC_INS_BIT_ABS)                                                                   \
    X(INS_BIT_ABSX, BIT::ExecuteABSX, CYC_INS_BIT_ABSX)                                                                \
    X(INS_CMP_IM, CMP::ExecuteImmediate, CYC_INS_CMP_IM)                                                               \
    X(INS_CMP_ZP, CMP::ExecuteZP, CYC_INS_CMP_ZP)                                                                      \
    X(INS_CMP_ZPX, CMP::ExecuteZPX, CYC_INS_CMP_ZPX)                                                                   \
    X(INS_CMP_ABS, CMP::ExecuteABS, CYC_INS_CMP_ABS)                                                                   \
    X(INS_CMP_ABSX, CMP::ExecuteABSX, CYC_INS_CMP_ABSX)                                                                \
    X(INS_CMP_ABSY, CMP::ExecuteABSY, CYC_INS_CMP_ABSY)                                                                \
    X(INS_CMP_INDX, CMP::ExecuteINDX, CYC_INS_CMP_INDX)                                                                \
    X(INS_CMP_INDY, CMP::ExecuteINDY, CYC_INS_CMP_INDY)                                                                \
    X(INS_CMP_IND_ZP, CMP::ExecuteIND_ZP, CYC_INS_CMP_IND_ZP)                                                          \
    X(INS_CPX_IM, CPX::ExecuteImmediate, CYC_INS_CPX_IM)                                                               \
    X(INS_CPX_ZP, CPX::ExecuteZP, CYC_INS_CPX_ZP)                                                                      \
    X(INS_CPX_ABS, CPX::ExecuteABS, CYC_INS_CPX_ABS)                                                                   \
    X(INS_CPY_IM, CPY::ExecuteImmediate, CYC_INS_CPY_IM)                                                               \
    X(INS_CPY_ZP, CPY::ExecuteZP, CYC_INS_CPY_ZP)                                                                      \
    X(INS_CPY_ABS, CPY::ExecuteABS, CYC_INS_CPY_ABS)                                                                   \
    X(INS_INC_A, INC::ExecuteAccumulator, CYC_INS_INC_A)                                                               \
    X(INS_INC_ZP, INC::ExecuteZP, CYC_INS_INC_ZP)                                                                      \
    X(INS_INC_ZPX, INC::ExecuteZPX, CYC_INS_INC_ZPX)                                                                   \
    X(INS_INC_ABS, INC::ExecuteABS, CYC_INS_INC_ABS)                                                                   \
    X(INS_INC_ABSX, INC::ExecuteABSX, CYC_INS_INC_ABSX)                                                                \
    X(INS_DEC_A, DEC::ExecuteAccumulator, CYC_INS_DEC_A)                                                               \
    X(INS_DEC_ZP, DEC::ExecuteZP, CYC_INS_DEC_ZP)                                                                      \
    X(INS_DEC_ZPX, DEC::ExecuteZPX, CYC_INS_DEC_ZPX)                                                                   \
    X(INS_DEC_ABS, DEC::ExecuteABS, CYC_INS_DEC_ABS)                                                                   \
    X(INS_DEC_ABSX, DEC::ExecuteABSX, CYC_INS_DEC_ABSX)                                                                \
    X(INS_INX, INX::Execute, CYC_INS_INX)                                                                              \
    X(INS_INY, INY::Execute, CYC_INS_INY)                                                                              \
    X(INS_DEX, DEX::Execute, CYC_INS_DEX)                                                                              \
    X(INS_DEY, DEY::Execute, CYC_INS_DEY)                                                                              \
    X(INS_TAX, TAX::Execute, CYC_INS_TAX)                                                                              \
    X(INS_TAY, TAY::Execute, CYC_INS_TAY)                                                                              \
    X(INS_TXA, TXA::Execute, CYC_INS_TXA)                                                                              \
    X(INS_TYA, TYA::Execute, CYC_INS_TYA)                                                                              \
    X(INS_TSX, TSX::Execute, CYC_INS_TSX)                                                                              \
    X(INS_TXS, TXS::Execute, CYC_INS_TXS)                                                                              \
    X(INS_PHA, PHA::Execute, CYC_INS_PHA)                                                                              \
    X(INS_PLA, PLA::Execute, CYC_INS_PLA)                                                                              \
    X(INS_PHX, PHX::Execute, CYC_INS_PHX)                                                                              \
    X(INS_PLX, PLX::Execute, CYC_INS_PLX)                                                                              \
    X(INS_PHY, PHY::Execute, CYC_INS_PHY)                                                                              \
    X(INS_PLY, PLY::Execute, CYC_INS_PLY)                                                                              \
    X(INS_CLC, CLC::Execute, CYC_INS_CLC)                                                                              \
    X(INS_SEC, SEC::Execute, CYC_INS_SEC)                                                                              \
    X(INS_CLD, CLD::Execute, CYC_INS_CLD)                                                                              \
    X(INS_SED, SED::Execute, CYC_INS_SED)                                                                              \
    X(INS_CLI, CLI::Execute, CYC_INS_CLI)                                                                              \
    X(INS_SEI, SEI::Execute, CYC_INS_SEI)                                                                              \
    X(INS_CLV, CLV::Execute, CYC_INS_CLV)                                                                              \
    X(INS_BRA, BRA::Execute, CYC_INS_BRA)                                                                              \
    X(INS_BCC, BCC::Execute, CYC_INS_BCC)                                                                              \
    X(INS_BCS, BCS::Execute, CYC_INS_BCS)                                                                              \
    X(INS_BEQ, BEQ::Execute, CYC_INS_BEQ)                                                                              \
    X(INS_BNE, BNE::Execute, CYC_INS_BNE)                                                                              \
    X(INS_BMI, BMI::Execute, CYC_INS_BMI)                                                                              \
    X(INS_BPL, BPL::Execute, CYC_INS_BPL)                                                                              \
    X(INS_BVC, BVC::Execute, CYC_INS_BVC)                                                                              \
    X(INS_BVS, BVS::Execute, CYC_INS_BVS)                                                                              \
    X(INS_JMP_ABS, JMP::ExecuteABS, CYC_INS_JMP_ABS)                                                                   \
    X(INS_JSR, JSR::Execute, CYC_INS_JSR)                                                                              \
    X(INS_RTS, RTS::Execute, CYC_INS_RTS)                                                                              \
    X(INS_NOP, NOP::Execute, CYC_INS_NOP)                                                                              \
    X(INS_WAI, WAI::Execute, CYC_INS_WAI)                                                                              \
    X(INS_JMP_IND, JMP::ExecuteIND, CYC_INS_JMP_IND)                                                                   \
    X(INS_JMP_ABSX, JMP::ExecuteABSX, CYC_INS_JMP_ABSX)                                                                \
    X(INS_PHP, PHP::Execute, CYC_INS_PHP)                                                                              \
    X(INS_PLP, PLP::Execute, CYC_INS_PLP)                                                                              \
    X(INS_ASL_A, ASL::ExecuteAccumulator, CYC_INS_ASL_A)                                                               \
    X(INS_ASL_ZP, ASL::ExecuteZP, CYC_INS_ASL_ZP)                                                                      \
    X(INS_ASL_ZPX, ASL::ExecuteZPX, CYC_INS_ASL_ZPX)                                                                   \
    X(INS_ASL_ABS, ASL::ExecuteABS, CYC_INS_ASL_ABS)                                                                   \
    X(INS_ASL_ABSX, ASL::ExecuteABSX, CYC_INS_ASL_ABSX)                                                                \
    X(INS_LSR_A, LSR::ExecuteAccumulator, CYC_INS_LSR_A)                                                               \
    X(INS_LSR_ZP, LSR::ExecuteZP, CYC_INS_LSR_ZP)                                                                      \
    X(INS_LSR_ZPX, LSR::ExecuteZPX, CYC_INS_LSR_ZPX)                                                                   \
    X(INS_LSR_ABS, LSR::ExecuteABS, CYC_INS_LSR_ABS)                                                                   \
    X(INS_LSR_ABSX, LSR::ExecuteABSX, CYC_INS_LSR_ABSX)                                                                \
    X(INS_ROL_A, ROL::ExecuteAccumulator, CYC_INS_ROL_A)                                                               \
    X(INS_ROL_ZP, ROL::ExecuteZP, CYC_INS_ROL_ZP)                                                                      \
    X(INS_ROL_ZPX, ROL::ExecuteZPX, CYC_INS_ROL_ZPX)                                                                   \
    X(INS_ROL_ABS, ROL::ExecuteABS, CYC_INS_ROL_ABS)                                                                   \
    X(INS_ROL_ABSX, ROL::ExecuteABSX, CYC_INS_ROL_ABSX)                                                                \
    X(INS_ROR_A, ROR::ExecuteAccumulator, CYC_INS_ROR_A)                                                               \
    X(INS_ROR_ZP, ROR::ExecuteZP, CYC_INS_ROR_ZP)                                                                      \
    X(INS_ROR_ZPX, ROR::ExecuteZPX, CYC_INS_ROR_ZPX)                                                                   \
    X(INS_ROR_ABS, ROR::ExecuteABS, CYC_INS_ROR_ABS)                                                                   \
    X(INS_ROR_ABSX, ROR::ExecuteABSX, CYC_INS_ROR_ABSX)                                                                \
    X(INS_BRK, BRK::Execute, CYC_INS_BRK)                                                                              \
    X(INS_RTI, RTI::Execute, CYC_INS_RTI)                                                                              \
    X(INS_TRB_ZP, TRB::ExecuteZP, CYC_INS_TRB_ZP)                                                                      \
    X(INS_TRB_ABS, TRB::ExecuteABS, CYC_INS_TRB_ABS)                                                                   \
    X(INS_TSB_ZP, TSB::ExecuteZP, CYC_INS_TSB_ZP)                                                                      \
    X(INS_TSB_ABS, TSB::ExecuteABS, CYC_INS_TSB_ABS)

    switch (opcode) {
#define HOT_CASE(opcodeValue, executor, cycles)                                                                        \
    case opcodeValue:                                                                                                  \
        executor<Debug>(cpu, bus);                                                                                     \
        cpu.remainingCycles += cycles - 1;                                                                             \
        return 0;
        HOT_OPCODE_LIST(HOT_CASE)
#undef HOT_CASE
        case INS_STP:
            STP::Execute<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_STP - 1;
            return 1;
        case INS_RMB0:
        case INS_RMB1:
        case INS_RMB2:
        case INS_RMB3:
        case INS_RMB4:
        case INS_RMB5:
        case INS_RMB6:
        case INS_RMB7:
            RMB::Execute<Debug>(cpu, bus, static_cast<Byte>(1U << ((opcode >> 4) & 7)));
            cpu.remainingCycles += CYC_INS_RMB0 - 1;
            return 0;
        case INS_SMB0:
        case INS_SMB1:
        case INS_SMB2:
        case INS_SMB3:
        case INS_SMB4:
        case INS_SMB5:
        case INS_SMB6:
        case INS_SMB7:
            SMB::Execute<Debug>(cpu, bus, static_cast<Byte>(1U << ((opcode >> 4) & 7)));
            cpu.remainingCycles += CYC_INS_SMB0 - 1;
            return 0;
        case INS_BBR0:
        case INS_BBR1:
        case INS_BBR2:
        case INS_BBR3:
        case INS_BBR4:
        case INS_BBR5:
        case INS_BBR6:
        case INS_BBR7:
            BBR::Execute<Debug>(cpu, bus, static_cast<Byte>(1U << ((opcode >> 4) & 7)));
            cpu.remainingCycles += CYC_INS_BBR0 - 1;
            return 0;
        case INS_BBS0:
        case INS_BBS1:
        case INS_BBS2:
        case INS_BBS3:
        case INS_BBS4:
        case INS_BBS5:
        case INS_BBS6:
        case INS_BBS7:
            BBS::Execute<Debug>(cpu, bus, static_cast<Byte>(1U << ((opcode >> 4) & 7)));
            cpu.remainingCycles += CYC_INS_BBS0 - 1;
            return 0;
        case INS_NOP_IM_02:
        case 0x22:
        case 0x42:
        case 0x62:
        case 0x82:
        case 0xC2:
        case 0xE2:
            NOP::ExecuteImmediate<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP_IM - 1;
            return 0;
        case 0x44:
            NOP::ExecuteZP<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP_ZP - 1;
            return 0;
        case 0x54:
        case 0xD4:
        case 0xF4:
            NOP::ExecuteZPX<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP_ZPX - 1;
            return 0;
        case 0x5C:
            NOP::ExecuteABS<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP_ABS - 1;
            return 0;
        case 0xDC:
        case 0xFC:
            NOP::ExecuteABSX<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP_ABSX - 1;
            return 0;
        case 0x03:
        case 0x0B:
        case 0x13:
        case 0x1B:
        case 0x23:
        case 0x2B:
        case 0x33:
        case 0x3B:
        case 0x43:
        case 0x4B:
        case 0x53:
        case 0x5B:
        case 0x63:
        case 0x6B:
        case 0x73:
        case 0x7B:
        case 0x83:
        case 0x8B:
        case 0x93:
        case 0x9B:
        case 0xA3:
        case 0xAB:
        case 0xB3:
        case 0xBB:
        case 0xC3:
        case 0xD3:
        case 0xE3:
        case 0xEB:
        case 0xF3:
        case 0xFB:
            NOP::Execute<Debug>(cpu, bus);
            cpu.remainingCycles += CYC_INS_NOP - 1;
            return 0;
        default:
            std::unreachable();
    }

#undef HOT_OPCODE_LIST
}

}  // namespace Hardware::CPUDispatch
