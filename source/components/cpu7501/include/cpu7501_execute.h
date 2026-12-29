// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu7501_execute.h
//      Purpose :   The 7501 / 8501 core : an NMOS 6502, all the undocumented opcodes too
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Included by ONE C file, after it says how memory is reached :
//
//          #define CPU_READ(address)           ...     a byte (address is uint16_t)
//          #define CPU_WRITE(address,data)     ...
//          #include "cpu7501_execute.h"
//
//      The address may be used more than once, so no side effects in what is passed :
//      the core never passes any.
//
//      Optional, each defaulting to CPU_READ / CPU_WRITE :
//
//          CPU_FETCH(address)              The instructions' own bytes (opcodes, operands).
//          CPU_READ_ZP(address)            Zero page ($0000-$00FF) : the 7501's port is at
//          CPU_WRITE_ZP(address,data)      $00/$01, but the rest is plain RAM.
//          CPU_READ_STACK(address)         The stack ($0100-$01FF), always RAM.
//          CPU_WRITE_STACK(address,data)
//          CPU_WRITE_RMW(address,old,new)  The write of a read-modify-write instruction,
//                                          which writes the old value back first. Only I/O
//                                          can tell : the default writes the new one once.
//          CPU_CLV(address)                A CLV ($B8) at this address has run : the
//                                          debugger's breakpoints are CLVs.
//          CPU_SEI(address)                An SEI ($78) at this address has run : the
//                                          machine's traps on the kernal's serial
//                                          routines. It may use the locals a, pc, flagN,
//                                          flagZ, flagC.
//
//          CPU_BIT_PORT(address)           A BIT $01 at this address has run : the machine's
//                                          trap on a tape loader waiting for its signal. It
//                                          may use the locals a, x, y, s, pc and the flags.
//
//          CPU_IRQ_READY()                 Asked when an interrupt could be taken : false
//                                          if the line was pulled too late for this one.
//
//          CPU_LOCALS                      Declarations at the start of each function that
//                                          uses the macros, for what they keep in locals.
//
//      The macros mustn't use the registers in cpu : while CPUExecute() runs they are in
//      locals. They may call CPUSetIRQ() and CPUStopExecution(), and use CPU_CYCLES, the
//      cycle count (cpu.cycles) as it will be at the end of the instruction running.
//
//      Instructions are run whole, each with its count of cycles, including the extra
//      ones for crossing a page and for branches taken. Interrupts are taken between
//      instructions, and CLI, SEI and PLP change whether they are allowed one instruction
//      late, as the real CPU does. The undocumented opcodes behave as the NMOS 6502's do,
//      as Tom Harte's single step tests record them : the unstable ones (ANE, LXA, SHA,
//      SHX, SHY, TAS) with the usual "magic" constant $EE.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "cpu7501.h"

#ifndef CPU_READ
#error "Define CPU_READ(address) before including cpu7501_execute.h"
#endif
#ifndef CPU_WRITE
#error "Define CPU_WRITE(address,data) before including cpu7501_execute.h"
#endif
// Those that weren't given are made from CPU_READ and CPU_WRITE.
#ifndef CPU_FETCH
#define CPU_FETCH(address)                  CPU_READ(address)
#endif
#ifndef CPU_READ_ZP
#define CPU_READ_ZP(address)                CPU_READ(address)
#endif
#ifndef CPU_WRITE_ZP
#define CPU_WRITE_ZP(address,data)          CPU_WRITE(address,data)
#endif
#ifndef CPU_READ_STACK
#define CPU_READ_STACK(address)             CPU_READ(address)
#endif
#ifndef CPU_WRITE_STACK
#define CPU_WRITE_STACK(address,data)       CPU_WRITE(address,data)
#endif
#ifndef CPU_WRITE_RMW
#define CPU_WRITE_RMW(address,old,new)      CPU_WRITE(address,new)
#endif
#ifndef CPU_CLV
#define CPU_CLV(address)                    {}
#endif
// (Without it, an interrupt is always seen at once.)
#ifndef CPU_IRQ_READY
#define CPU_IRQ_READY()                     (true)
#endif
#ifndef CPU_SEI
#define CPU_SEI(address)                    {}
#endif
#ifndef CPU_BIT_PORT
#define CPU_BIT_PORT(address)               {}
#endif

#ifndef CPU_LOCALS
#define CPU_LOCALS
#endif

// _cpuLeft counts down, and what has been run is the difference.
static int _cpuLeft;                                                                // Cycles still to run in this call.
static int _cpuAsked;                                                               // Cycles asked for in this call.

#define CPU_CYCLES      (cpu.cycles + (uint64_t)(int64_t)(_cpuAsked - _cpuLeft))

// ADC, SBC and ARR are functions, but compiled in place.
#define _CPU_INLINE     static inline __attribute__((always_inline))

/**
 * @brief      ADC : in decimal mode as the NMOS 6502 does it, where Z is the binary
 *             sum's, and N and V are from the sum before the high digit is corrected.
 */
_CPU_INLINE void _Adc7501(uint8_t m,uint8_t *a,uint8_t *n,uint8_t *z,uint8_t *v,uint8_t *c,uint8_t d) {
    // The sum, and in binary that is nearly all there is to do.
    unsigned sum = *a + m + *c;
    if (!d) {
        // V : both numbers had the same sign, and the answer has the other.
        *v = ((~(*a ^ m) & (*a ^ sum)) >> 7) & 1;
        *c = sum > 0xFF;
        *a = (uint8_t)sum;*n = *z = *a;
        return;
    }
    *z = (uint8_t)sum;
    // Decimal : the low digit, corrected if it's over 9,
    unsigned lo = (*a & 0x0F) + (m & 0x0F) + *c;
    if (lo > 9) lo += 6;
    // then the high one with its carry.
    unsigned t = (lo > 0x0F ? 0x10 : 0) + (lo & 0x0F) + (*a & 0xF0) + (m & 0xF0);
    *n = (uint8_t)t;
    *v = ((~(*a ^ m) & (*a ^ t)) >> 7) & 1;
    // And that corrected, after N and V have been set from it.
    if ((t & 0x1F0) > 0x90) t += 0x60;
    *c = (t & 0xFF0) > 0xF0;
    *a = (uint8_t)t;
}

/**
 * @brief      SBC : the flags are always the binary subtraction's ; in decimal mode the
 *             result is corrected as the NMOS 6502 does.
 */
_CPU_INLINE void _Sbc7501(uint8_t m,uint8_t *a,uint8_t *n,uint8_t *z,uint8_t *v,uint8_t *c,uint8_t d) {
    // C is the other way up : clear is a borrow.
    unsigned borrow = 1 - *c;
    unsigned diff = (unsigned)(*a - m - borrow);
    *v = (((*a ^ m) & (*a ^ diff)) >> 7) & 1;
    *c = diff < 0x100;
    *n = *z = (uint8_t)diff;
    if (!d) {
        *a = (uint8_t)diff;
        return;
    }
    // Decimal : each digit by itself, less 6 if it borrowed.
    unsigned lo = (unsigned)((*a & 0x0F) - (m & 0x0F) - borrow);
    unsigned t;
    if (lo & 0x10) t = ((lo - 6) & 0x0F) | ((*a & 0xF0) - (m & 0xF0) - 0x10);
    else t = (lo & 0x0F) | ((*a & 0xF0) - (m & 0xF0));
    if (t & 0x100) t -= 0x60;
    *a = (uint8_t)t;
}

/**
 * @brief      ARR (undocumented) : AND, then ROR, with its own flags, and in decimal mode
 *             a correction of each digit.
 */
_CPU_INLINE void _Arr7501(uint8_t m,uint8_t *a,uint8_t *n,uint8_t *z,uint8_t *v,uint8_t *c,uint8_t d) {
    uint8_t t = *a & m;
    // C goes in at the top, as ROR does.
    uint8_t r = (t >> 1) | (*c << 7);
    *n = *z = r;
    // C and V come from bits 6 and 5 of the answer, which is like nothing else.
    if (!d) {
        *c = (r >> 6) & 1;
        *v = ((r >> 6) ^ (r >> 5)) & 1;
        *a = r;
        return;
    }
    *v = ((t ^ r) >> 6) & 1;
    // Decimal : each digit is corrected if it was 5 or more.
    if ((t & 0x0F) + (t & 0x01) > 5) r = (r & 0xF0) | ((r + 6) & 0x0F);
    *c = ((t + (t & 0x10)) & 0x1F0) > 0x50;
    if (*c) r += 0x60;
    *a = r;
}

/**
 * @brief      The IRQ line : taken between instructions while it is asserted and
 *             interrupts are allowed.
 */
void CPUSetIRQ(bool asserted) {
    cpu.irq = asserted;
}

/**
 * @brief      Stop CPUExecute() after the instruction running.
 */
void CPUStopExecution(void) {
    _cpuAsked -= _cpuLeft;                                                          // (So CPU_CYCLES is unchanged.)
    _cpuLeft = 0;
}

/**
 * @brief      Reset : interrupts off, the stack pointer at $FD, and the program counter
 *             from the vector at $FFFC.
 */
void CPUReset(void) {
    CPUMakeCycles();
    CPU_LOCALS
    cpu.s = 0xFD;
    cpu.p = CPU_FLAG_I | CPU_FLAG_U;
    cpu.irqMask = 1;
    cpu.a = cpu.x = cpu.y = 0;
    cpu.jammed = false;
    cpu.pc = CPU_READ(0xFFFC) | (CPU_READ(0xFFFD) << 8);
    cpu.cycles += 7;
}

/**
 * @brief      Run instructions until at least this many cycles have gone.
 *
 * @param[in]  cycles  The cycles
 *
 * @return     The cycles run : as many or more (the last instruction is finished).
 */
int CPUExecute(int cycles) {
    if (cpu.jammed) {                                                               // Stopped : the time passes.
        cpu.cycles += cycles;
        return cycles;
    }
    _cpuAsked = _cpuLeft = cycles;
    CPU_LOCALS

    uint16_t pc = cpu.pc;                                                           // The registers, in locals.
    uint8_t a = cpu.a,x = cpu.x,y = cpu.y,s = cpu.s;
    uint8_t flagN = cpu.p,flagZ = (cpu.p & CPU_FLAG_Z) ? 0 : 1;                     // N is bit 7 of flagN ; Z is set if
    uint8_t flagV = (cpu.p >> 6) & 1,flagD = (cpu.p >> 3) & 1;                      // flagZ is zero. The rest are 0 or 1.
    uint8_t flagI = (cpu.p >> 2) & 1,flagC = cpu.p & 1;
    uint8_t pollI = cpu.irqMask & 1;                                                // I, as the next interrupt check sees it.
    uint16_t ea;                                                                    // The effective address
    uint8_t m;                                                                      // The operand

    #define _P()            ((flagN & 0x80) | (flagV << 6) | CPU_FLAG_U | (flagD << 3) | \
                                    (flagI << 2) | ((flagZ == 0) << 1) | flagC)
    #define _SETP(v)        { uint8_t _p = (v);flagN = _p;flagV = (_p >> 6) & 1;flagD = (_p >> 3) & 1; \
                                    flagI = (_p >> 2) & 1;flagZ = (_p & 2) ? 0 : 1;flagC = _p & 1; }
    // N is bit 7 of flagN, and Z is set if flagZ is 0 : so one store does both, and neither is
    // worked out until it is asked for.
    #define _NZ(v)          flagN = flagZ = (v)
    // The stack is page 1, and goes down. s is 8 bits, so it goes round.
    #define _PUSH(v)        { CPU_WRITE_STACK(0x100 | s,(v));s--; }
    #define _PULL(v)        { s++;v = CPU_READ_STACK(0x100 | s); }
    #define _CROSSED(b,e)   if (((b) ^ (e)) & 0xFF00) _cpuLeft--;                   // A page crossed : a cycle more.
    //
    //      Addressing : each sets ea (or m, for immediate).
    //
    // The byte after the opcode is the operand.
    #define _IMM()          { m = CPU_FETCH(pc);pc++; }
    // Zero page, whose address is a byte. The index is added in 8 bits, so it stays in page 0.
    #define _ZP()           { ea = CPU_FETCH(pc);pc++; }
    #define _ZPX()          { ea = (uint8_t)(CPU_FETCH(pc) + x);pc++; }
    #define _ZPY()          { ea = (uint8_t)(CPU_FETCH(pc) + y);pc++; }
    // A two byte address, low byte first.
    #define _ABS()          { ea = CPU_FETCH(pc);pc++;ea |= CPU_FETCH(pc) << 8;pc++; }
    #define _ABSX()         { _ABS();ea = (uint16_t)(ea + x); }
    #define _ABSY()         { _ABS();ea = (uint16_t)(ea + y); }
    // As above, for instructions that only read : those take a cycle more if the index goes into
    // another page. The others always take it, so it is in their count.
    #define _ABSX_R()       { _ABS();uint16_t _e = (uint16_t)(ea + x);_CROSSED(ea,_e);ea = _e; }
    #define _ABSY_R()       { _ABS();uint16_t _e = (uint16_t)(ea + y);_CROSSED(ea,_e);ea = _e; }
    // (zp,X) : X is added to find the pointer.
    #define _IZX()          { uint8_t _z = CPU_FETCH(pc) + x;pc++; \
                              ea = CPU_READ_ZP(_z) | (CPU_READ_ZP((uint8_t)(_z + 1)) << 8); }
    // (zp),Y : the pointer is found, then Y is added to what it points to.
    #define _IZYBASE()      { uint8_t _z = CPU_FETCH(pc);pc++; \
                              ea = CPU_READ_ZP(_z) | (CPU_READ_ZP((uint8_t)(_z + 1)) << 8); }
    #define _IZY()          { _IZYBASE();ea = (uint16_t)(ea + y); }
    #define _IZY_R()        { _IZYBASE();uint16_t _e = (uint16_t)(ea + y);_CROSSED(ea,_e);ea = _e; }
    //
    //      Operations : on a and m, or on m alone (read-modify-write).
    //
    #define _ORA            { a |= m;_NZ(a); }
    #define _AND            { a &= m;_NZ(a); }
    #define _EOR            { a ^= m;_NZ(a); }
    #define _LDA            { a = m;_NZ(a); }
    // CMP, CPX and CPY : C is set if there was no borrow.
    #define _CMPR(r)        { flagC = (r) >= m;_NZ((uint8_t)((r) - m)); }
    #define _CMP            _CMPR(a)
    // These have decimal mode, so are functions.
    #define _ADC            { _Adc7501(m,&a,&flagN,&flagZ,&flagV,&flagC,flagD); }
    #define _SBC            { _Sbc7501(m,&a,&flagN,&flagZ,&flagV,&flagC,flagD); }
    // The shifts work on m, and the bit that falls off goes to C.
    #define _ASL            { flagC = m >> 7;m <<= 1;_NZ(m); }
    #define _LSR            { flagC = m & 1;m >>= 1;_NZ(m); }
    #define _ROL            { uint8_t _r = (m << 1) | flagC;flagC = m >> 7;m = _r;_NZ(m); }
    #define _ROR            { uint8_t _r = (m >> 1) | (flagC << 7);flagC = m & 1;m = _r;_NZ(m); }
    #define _INC            { m++;_NZ(m); }
    #define _DEC            { m--;_NZ(m); }
    //
    //      Reading the operand, and writing back for read-modify-write.
    //
    #define _RD()           m = CPU_READ(ea)
    #define _RDZ()          m = CPU_READ_ZP(ea)
    // A 7501 writes the old value back before the new one, and the TED's registers see both.
    #define _RMW(op)        { uint8_t _old = CPU_READ(ea);m = _old;op;CPU_WRITE_RMW(ea,_old,m); }
    #define _RMWZ(op)       { m = CPU_READ_ZP(ea);op;CPU_WRITE_ZP(ea,m); }
    //
    //      The groups of opcodes that share addressing modes.
    //
    // ORA, AND and the rest have the same eight addressing modes, in the same order.
    #define _ALU(b,op)                                                                                  \
        case b+0x01:    _IZX();_RD();op;break;          case b+0x05:    _ZP();_RDZ();op;break;          \
        case b+0x09:    _IMM();op;break;                case b+0x0D:    _ABS();_RD();op;break;          \
        case b+0x11:    _IZY_R();_RD();op;break;        case b+0x15:    _ZPX();_RDZ();op;break;         \
        case b+0x19:    _ABSY_R();_RD();op;break;       case b+0x1D:    _ABSX_R();_RD();op;break;
    // ASL, ROL, LSR and ROR : zero page, A, absolute, and those with X.
    #define _SHIFT(b,op)                                                                                \
        case b+0x06:    _ZP();_RMWZ(op);break;          case b+0x0A:    m = a;op;a = m;break;           \
        case b+0x0E:    _ABS();_RMW(op);break;          case b+0x16:    _ZPX();_RMWZ(op);break;         \
        case b+0x1E:    _ABSX();_RMW(op);break;
    // The undocumented ones that do a shift (or INC, DEC) and then an ALU operation on the result.
    #define _COMBO(b,op1,op2)                                                                           \
        case b+0x03:    _IZX();_RMW(op1);op2;break;     case b+0x07:    _ZP();_RMWZ(op1);op2;break;     \
        case b+0x0F:    _ABS();_RMW(op1);op2;break;     case b+0x13:    _IZY();_RMW(op1);op2;break;     \
        case b+0x17:    _ZPX();_RMWZ(op1);op2;break;    case b+0x1B:    _ABSY();_RMW(op1);op2;break;    \
        case b+0x1F:    _ABSX();_RMW(op1);op2;break;
    // Taken is a cycle more, and one more again if it goes to another page.
    #define _BRANCH(cond)   { int8_t _d = (int8_t)CPU_FETCH(pc);pc++;                                   \
                              if (cond) { uint16_t _t = (uint16_t)(pc + _d);_cpuLeft--;_CROSSED(pc,_t);pc = _t; } }
    //
    //      SHA, SHX, SHY and TAS : the value stored is ANDed with the base address's high
    //      byte plus one ; if the index crosses a page, that value is the high byte stored to.
    //
    #define _SHSTORE(base,index,val)  { uint16_t _e = (uint16_t)((base) + (index));                   \
                                        uint8_t _v = (val) & (((base) >> 8) + 1);                       \
                                        if ((_e ^ (base)) & 0xFF00) _e = (_e & 0xFF) | (_v << 8);       \
                                        CPU_WRITE(_e,_v); }

    while (_cpuLeft > 0) {
        if (cpu.irq && !pollI && CPU_IRQ_READY()) {                                                    // An interrupt.
            // An IRQ pushes where it was and the flags, with B clear to tell it from BRK.
            _PUSH(pc >> 8);_PUSH(pc & 0xFF);_PUSH(_P() & ~CPU_FLAG_B);
            // No more until this one is done.
            flagI = pollI = 1;
            // The vector, which can be in ROM or RAM.
            pc = CPU_READ(0xFFFE) | (CPU_READ(0xFFFF) << 8);
            _cpuLeft -= 7;
            continue;
        }
        pollI = flagI;                                                              // (CLI, SEI, PLP : the next check sees
        uint8_t opcode = CPU_FETCH(pc);pc++;                                        // I as it was before them.)
        // The time is taken first, so a read or write in the instruction is at its end.
        _cpuLeft -= cpu7501Cycles[opcode];

        switch (opcode) {
            _ALU(0x00,_ORA)
            _ALU(0x20,_AND)
            _ALU(0x40,_EOR)
            _ALU(0x60,_ADC)
            _ALU(0xA0,_LDA)
            _ALU(0xC0,_CMP)
            _ALU(0xE0,_SBC)

            _SHIFT(0x00,_ASL)
            _SHIFT(0x20,_ROL)
            _SHIFT(0x40,_LSR)
            _SHIFT(0x60,_ROR)

            _COMBO(0x00,_ASL,_ORA)                                                  // SLO
            _COMBO(0x20,_ROL,_AND)                                                  // RLA
            _COMBO(0x40,_LSR,_EOR)                                                  // SRE
            _COMBO(0x60,_ROR,_ADC)                                                  // RRA
            _COMBO(0xC0,_DEC,_CMP)                                                  // DCP
            _COMBO(0xE0,_INC,_SBC)                                                  // ISC

            case 0xC6:  _ZP();_RMWZ(_DEC);break;                                    // DEC, INC
            case 0xCE:  _ABS();_RMW(_DEC);break;
            case 0xD6:  _ZPX();_RMWZ(_DEC);break;
            case 0xDE:  _ABSX();_RMW(_DEC);break;
            case 0xE6:  _ZP();_RMWZ(_INC);break;
            case 0xEE:  _ABS();_RMW(_INC);break;
            case 0xF6:  _ZPX();_RMWZ(_INC);break;
            case 0xFE:  _ABSX();_RMW(_INC);break;

            case 0x81:  _IZX();CPU_WRITE(ea,a);break;                               // STA
            case 0x85:  _ZP();CPU_WRITE_ZP(ea,a);break;
            case 0x8D:  _ABS();CPU_WRITE(ea,a);break;
            case 0x91:  _IZY();CPU_WRITE(ea,a);break;
            case 0x95:  _ZPX();CPU_WRITE_ZP(ea,a);break;
            case 0x99:  _ABSY();CPU_WRITE(ea,a);break;
            case 0x9D:  _ABSX();CPU_WRITE(ea,a);break;
            case 0x86:  _ZP();CPU_WRITE_ZP(ea,x);break;                             // STX
            case 0x8E:  _ABS();CPU_WRITE(ea,x);break;
            case 0x96:  _ZPY();CPU_WRITE_ZP(ea,x);break;
            case 0x84:  _ZP();CPU_WRITE_ZP(ea,y);break;                             // STY
            case 0x8C:  _ABS();CPU_WRITE(ea,y);break;
            case 0x94:  _ZPX();CPU_WRITE_ZP(ea,y);break;
            case 0x83:  _IZX();CPU_WRITE(ea,a & x);break;                           // SAX
            case 0x87:  _ZP();CPU_WRITE_ZP(ea,a & x);break;
            case 0x8F:  _ABS();CPU_WRITE(ea,a & x);break;
            case 0x97:  _ZPY();CPU_WRITE_ZP(ea,a & x);break;

            case 0xA2:  _IMM();x = m;_NZ(x);break;                                  // LDX
            case 0xA6:  _ZP();_RDZ();x = m;_NZ(x);break;
            case 0xAE:  _ABS();_RD();x = m;_NZ(x);break;
            case 0xB6:  _ZPY();_RDZ();x = m;_NZ(x);break;
            case 0xBE:  _ABSY_R();_RD();x = m;_NZ(x);break;
            case 0xA0:  _IMM();y = m;_NZ(y);break;                                  // LDY
            case 0xA4:  _ZP();_RDZ();y = m;_NZ(y);break;
            case 0xAC:  _ABS();_RD();y = m;_NZ(y);break;
            case 0xB4:  _ZPX();_RDZ();y = m;_NZ(y);break;
            case 0xBC:  _ABSX_R();_RD();y = m;_NZ(y);break;
            case 0xA3:  _IZX();_RD();a = x = m;_NZ(a);break;                        // LAX
            case 0xA7:  _ZP();_RDZ();a = x = m;_NZ(a);break;
            case 0xAF:  _ABS();_RD();a = x = m;_NZ(a);break;
            case 0xB3:  _IZY_R();_RD();a = x = m;_NZ(a);break;
            case 0xB7:  _ZPY();_RDZ();a = x = m;_NZ(a);break;
            case 0xBF:  _ABSY_R();_RD();a = x = m;_NZ(a);break;

            case 0xE0:  _IMM();_CMPR(x);break;                                      // CPX, CPY
            case 0xE4:  _ZP();_RDZ();_CMPR(x);break;
            case 0xEC:  _ABS();_RD();_CMPR(x);break;
            case 0xC0:  _IMM();_CMPR(y);break;
            case 0xC4:  _ZP();_RDZ();_CMPR(y);break;
            case 0xCC:  _ABS();_RD();_CMPR(y);break;

            case 0x24:  _ZP();_RDZ();flagN = m;flagZ = a & m;flagV = (m >> 6) & 1;                   // BIT
                        if (ea == 1) CPU_BIT_PORT((uint16_t)(pc - 2));break;
            case 0x2C:  _ABS();_RD();flagN = m;flagZ = a & m;flagV = (m >> 6) & 1;break;

            case 0x10:  _BRANCH(!(flagN & 0x80));break;                             // Branches
            case 0x30:  _BRANCH(flagN & 0x80);break;
            case 0x50:  _BRANCH(!flagV);break;
            case 0x70:  _BRANCH(flagV);break;
            case 0x90:  _BRANCH(!flagC);break;
            case 0xB0:  _BRANCH(flagC);break;
            case 0xD0:  _BRANCH(flagZ);break;
            case 0xF0:  _BRANCH(!flagZ);break;

            case 0x18:  flagC = 0;break;                                            // Flags
            case 0x38:  flagC = 1;break;
            case 0x58:  flagI = 0;break;
            case 0x78:  flagI = 1;CPU_SEI((uint16_t)(pc - 1));break;
            case 0xB8:  flagV = 0;CPU_CLV((uint16_t)(pc - 1));break;
            case 0xD8:  flagD = 0;break;
            case 0xF8:  flagD = 1;break;

            case 0xAA:  x = a;_NZ(x);break;                                         // Transfers, and the
            case 0x8A:  a = x;_NZ(a);break;                                         // index registers
            case 0xA8:  y = a;_NZ(y);break;
            case 0x98:  a = y;_NZ(a);break;
            case 0xBA:  x = s;_NZ(x);break;
            case 0x9A:  s = x;break;
            case 0xE8:  x++;_NZ(x);break;
            case 0xCA:  x--;_NZ(x);break;
            case 0xC8:  y++;_NZ(y);break;
            case 0x88:  y--;_NZ(y);break;

            case 0x48:  _PUSH(a);break;                                             // The stack
            case 0x68:  _PULL(a);_NZ(a);break;
            case 0x08:  _PUSH(_P() | CPU_FLAG_B);break;
            case 0x28:  _PULL(m);_SETP(m);break;

            case 0x4C:  _ABS();pc = ea;break;                                       // Jumps and subroutines
            case 0x6C: {
                _ABS();                                                             // (The pointer's high byte is read
                uint16_t hi = (ea & 0xFF00) | ((ea + 1) & 0xFF);                    // from the same page.)
                pc = CPU_READ(ea) | (CPU_READ(hi) << 8);
                break;
            }
            case 0x20: {
                uint8_t lo = CPU_FETCH(pc);pc++;                                    // (The high byte is fetched after
                _PUSH(pc >> 8);_PUSH(pc & 0xFF);                                    // the return address is pushed.)
                pc = lo | (CPU_FETCH(pc) << 8);
                break;
            }
            case 0x60: {
                uint8_t lo,hi;
                _PULL(lo);_PULL(hi);
                pc = (uint16_t)((lo | (hi << 8)) + 1);
                break;
            }
            case 0x40: {
                uint8_t lo,hi;
                _PULL(m);_SETP(m);
                _PULL(lo);_PULL(hi);
                pc = lo | (hi << 8);
                pollI = flagI;                                                      // (RTI's I counts at once.)
                break;
            }
            case 0x00:                                                              // BRK
                pc++;
                _PUSH(pc >> 8);_PUSH(pc & 0xFF);_PUSH(_P() | CPU_FLAG_B);
                flagI = pollI = 1;
                pc = CPU_READ(0xFFFE) | (CPU_READ(0xFFFF) << 8);
                break;

            case 0xEA:  case 0x1A:  case 0x3A:  case 0x5A:                          // NOPs : implied,
            case 0x7A:  case 0xDA:  case 0xFA:
                break;
            case 0x80:  case 0x82:  case 0x89:  case 0xC2:  case 0xE2:              // immediate,
                pc++;break;
            case 0x04:  case 0x44:  case 0x64:                                      // zero page,
                _ZP();_RDZ();break;
            case 0x14:  case 0x34:  case 0x54:  case 0x74:  case 0xD4:  case 0xF4:  // zero page,X,
                _ZPX();_RDZ();break;
            case 0x0C:                                                              // absolute,
                _ABS();_RD();break;
            case 0x1C:  case 0x3C:  case 0x5C:  case 0x7C:  case 0xDC:  case 0xFC:  // absolute,X.
                _ABSX_R();_RD();break;

            case 0xEB:  _IMM();_SBC;break;                                          // SBC #, again
            case 0x0B:  case 0x2B:                                                  // ANC
                _IMM();a &= m;_NZ(a);flagC = a >> 7;break;
            case 0x4B:                                                              // ALR
                _IMM();a &= m;flagC = a & 1;a >>= 1;_NZ(a);break;
            case 0x6B:                                                              // ARR
                _IMM();_Arr7501(m,&a,&flagN,&flagZ,&flagV,&flagC,flagD);break;
            case 0xCB: {                                                            // SBX
                _IMM();
                uint8_t ax = a & x;
                flagC = ax >= m;x = ax - m;_NZ(x);
                break;
            }
            case 0x8B:  _IMM();a = (a | 0xEE) & x & m;_NZ(a);break;                 // ANE (unstable)
            case 0xAB:  _IMM();a = x = (a | 0xEE) & m;_NZ(a);break;                 // LXA (unstable)
            case 0xBB:  _ABSY_R();_RD();a = x = s = m & s;_NZ(a);break;             // LAS
            case 0x93:  _IZYBASE();_SHSTORE(ea,y,a & x);break;                      // SHA (zp),Y
            case 0x9F:  _ABS();_SHSTORE(ea,y,a & x);break;                          // SHA abs,Y
            case 0x9E:  _ABS();_SHSTORE(ea,y,x);break;                              // SHX abs,Y
            case 0x9C:  _ABS();_SHSTORE(ea,x,y);break;                              // SHY abs,X
            case 0x9B:  _ABS();s = a & x;_SHSTORE(ea,y,s);break;                    // TAS abs,Y

            default:                                                                // JAM : stopped, with the
                pc--;                                                               // program counter on it.
                cpu.jammed = true;
                _cpuAsked -= _cpuLeft;_cpuLeft = 0;
                break;
        }
    }

    // Put the registers back where they can be seen.
    cpu.pc = pc;cpu.a = a;cpu.x = x;cpu.y = y;cpu.s = s;
    cpu.p = _P();
    cpu.irqMask = pollI;
    // How far it went : past what was asked by the end of the last instruction.
    int run = _cpuAsked - _cpuLeft;
    cpu.cycles += run;
    return run;
}
