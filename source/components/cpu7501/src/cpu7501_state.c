// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu7501_state.c
//      Purpose :   The 7501's state, and the cycles each opcode takes
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu7501.h"

// The one CPU there is. The core keeps the registers here while it isn't running.
CPU7501 cpu;

uint8_t cpu7501Cycles[256];

/**
 * @brief      Work out an opcode's cycles, before the extras : a page crossed by a read with
 *             an index, and branches taken, are added when they happen.
 *
 *             Each is the bytes fetched, the address worked out, and the data read or written.
 *
 * @param[in]  opcode  The opcode
 *
 * @return     Its cycles, or 0 for a JAM, which stops the CPU
 */
static uint8_t _Cycles(uint8_t opcode) {
    int row = opcode >> 4,column = opcode & 15;
    bool odd = (row & 1) != 0;
    // These are like no others.
    switch (opcode) {
        case 0x00:                              return 7;                           // BRK
        case 0x20:  case 0x40:  case 0x60:      return 6;                           // JSR RTI RTS
        case 0x4C:                              return 3;                           // JMP
        case 0x6C:                              return 5;                           // JMP ()
        case 0x08:  case 0x48:                  return 3;                           // PHP PHA
        case 0x28:  case 0x68:                  return 4;                           // PLP PLA
    }
    if (column == 2 && (row < 8 || odd)) return 0;                                  // JAM
    // Rows 8 and 9 store, A and B load. In the rest, columns with bit 1 set read, change and write.
    bool store = (row == 8 || row == 9),load = (row == 10 || row == 11);
    bool modify = !store && !load && (column & 2) != 0;
    int cycles;
    switch (column) {
        case 0x0:   case 0x2:   case 0x8:   case 0xA:
            return 2;                                                               // Implied, immediate, branches
        case 0x1:   case 0x3:
            cycles = odd ? 5 : 6;                                                   // (zp),Y and (zp,X)
            break;
        case 0x9:   case 0xB:
            if (!odd) return 2;                                                     // Immediate
            cycles = 4;                                                             // abs,Y
            break;
        default:
            cycles = (column < 8 ? 3 : 4) + ((odd && column < 8) ? 1 : 0);          // zp, zp,X, abs and abs,X
            break;
    }
    if (modify) cycles += 2;
    // An index is always given time to carry by what writes : a read only takes it if it must.
    bool indexed = odd && (column < 4 || column > 8);
    if (indexed && (store || modify)) cycles++;
    return cycles;
}

/**
 * @brief      Fill in the table. CPUReset() does it.
 */
void CPUMakeCycles(void) {
    for (int i = 0;i < 256;i++) cpu7501Cycles[i] = _Cycles(i);
}
