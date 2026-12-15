// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu7501_disassemble.c
//      Purpose :   The 7501's instructions as text
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 6502's opcodes are laid out in rows and columns, and how an instruction is addressed
//      goes by its column, with a few that are different : so that is worked out, and only the
//      names need a table. The undocumented ones have the names the core uses.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "cpu7501.h"

typedef enum { IMPLIED,IMMEDIATE,ZERO,ZEROX,ZEROY,ABSOLUTE,ABSOLUTEX,ABSOLUTEY,INDIRECT,INDIRECTX,INDIRECTY,RELATIVE } MODE;

static const uint8_t lengths[] = { 1,2,2,2,2,3,3,3,3,2,2,2 };                       // Of each mode, with the opcode
static const char *formats[] = {                                                    // and how its operand is written
    "","#$%02x","$%02x","$%02x,x","$%02x,y","$%04x","$%04x,x","$%04x,y","($%04x)","($%02x,x)","($%02x),y","$%04x" };

static const char names[16][16 * 4 + 1] = {                                         // A row for each top digit
    "brk ora jam slo nop ora asl slo php ora asl anc nop ora asl slo ",
    "bpl ora jam slo nop ora asl slo clc ora nop slo nop ora asl slo ",
    "jsr and jam rla bit and rol rla plp and rol anc bit and rol rla ",
    "bmi and jam rla nop and rol rla sec and nop rla nop and rol rla ",
    "rti eor jam sre nop eor lsr sre pha eor lsr alr jmp eor lsr sre ",
    "bvc eor jam sre nop eor lsr sre cli eor nop sre nop eor lsr sre ",
    "rts adc jam rra nop adc ror rra pla adc ror arr jmp adc ror rra ",
    "bvs adc jam rra nop adc ror rra sei adc nop rra nop adc ror rra ",
    "nop sta nop sax sty sta stx sax dey nop txa ane sty sta stx sax ",
    "bcc sta jam sha sty sta stx sax tya sta txs tas shy sta shx sha ",
    "ldy lda ldx lax ldy lda ldx lax tay lda tax lxa ldy lda ldx lax ",
    "bcs lda jam lax ldy lda ldx lax clv lda tsx las ldy lda ldx lax ",
    "cpy cmp nop dcp cpy cmp dec dcp iny cmp dex sbx cpy cmp dec dcp ",
    "bne cmp jam dcp nop cmp dec dcp cld cmp nop dcp nop cmp dec dcp ",
    "cpx sbc nop isc cpx sbc inc isc inx sbc nop sbc cpx sbc inc isc ",
    "beq sbc jam isc nop sbc inc isc sed sbc nop isc nop sbc inc isc " };

/**
 * @brief      How an instruction is addressed.
 *
 * @param[in]  opcode  Its opcode
 *
 * @return     The mode
 */
static MODE _Mode(uint8_t opcode) {
    int row = opcode >> 4,column = opcode & 15;
    // STX, LDX and those like them have Y where the rest have X.
    bool usesY = (row == 9 || row == 11) && (column & 2) != 0;
    if (opcode == 0x20) return ABSOLUTE;                                            // JSR
    if (opcode == 0x6C) return INDIRECT;                                            // JMP ()
    if ((row & 1) == 0) {                                                           // Even rows
        switch (column) {
            case 0x0:  case 0x2:    return row >= 8 ? IMMEDIATE : IMPLIED;
            case 0x1:  case 0x3:    return INDIRECTX;
            case 0x8:  case 0xA:    return IMPLIED;
            case 0x9:  case 0xB:    return IMMEDIATE;
        }
        return column < 8 ? ZERO : ABSOLUTE;
    }
    switch (column) {                                                               // Odd rows
        case 0x0:                   return RELATIVE;
        case 0x1:  case 0x3:        return INDIRECTY;
        case 0x2:  case 0x8: case 0xA: return IMPLIED;
        case 0x9:  case 0xB:        return ABSOLUTEY;
    }
    if (column < 8) return usesY ? ZEROY : ZEROX;
    return usesY ? ABSOLUTEY : ABSOLUTEX;
}

/**
 * @brief      An instruction as text.
 *
 * @param[in]  address  Where it is, as a branch is written as where it goes
 * @param[in]  bytes    It : 3 bytes, whatever its length
 * @param      text     "lda ($12),y" : CPU_DISASSEMBLY bytes. NULL if only the length is wanted
 *
 * @return     Its length, 1 to 3
 */
int CPUDisassemble(uint16_t address,const uint8_t *bytes,char *text) {
    MODE mode = _Mode(bytes[0]);
    if (text != NULL) {
        char operand[12] = "";
        unsigned value = (lengths[mode] == 3) ? bytes[1] | (bytes[2] << 8) : bytes[1];
        if (mode == RELATIVE) value = (uint16_t)(address + 2 + (int8_t)bytes[1]);
        if (mode != IMPLIED) snprintf(operand,sizeof(operand),formats[mode],value);
        snprintf(text,CPU_DISASSEMBLY,"%.3s%s%s",&names[bytes[0] >> 4][(bytes[0] & 15) * 4],mode != IMPLIED ? " " : "",operand);
    }
    return lengths[mode];
}
