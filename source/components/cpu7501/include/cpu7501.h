// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu7501.h
//      Purpose :   The 7501 / 8501 CPU : its state, and what the machine calls
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 7501 is an NMOS 6502 with an I/O port at $00 / $01 (the 6510's, less a line).
//      The port belongs to the machine : to the core, $00 and $01 are memory like any
//      other. The 7501 has no NMI.
//
//      The core is cpu7501_execute.h, included by one C file of the machine, which says
//      how memory is read and written first, so every access is compiled in place.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct _cpu7501 {
    uint16_t pc;                                                                    // The registers, while the CPU isn't
    uint8_t a,x,y,s,p;                                                              // running (CPUExecute() holds them
                                                                                    // in locals).
    uint64_t cycles;                                                                // Cycles run since power on.
    volatile bool irq;                                                              // The IRQ line, low (asserted) if true.
    uint8_t irqMask;                                                                // I, as the next check for an interrupt
                                                                                    // sees it (one instruction late, after
                                                                                    // CLI, SEI and PLP) : set it with p.
    bool jammed;                                                                    // A JAM opcode has stopped it.
} CPU7501;

extern CPU7501 cpu;

#define CPU_FLAG_C      (0x01)                                                      // The status register's bits.
#define CPU_FLAG_Z      (0x02)
#define CPU_FLAG_I      (0x04)
#define CPU_FLAG_D      (0x08)
#define CPU_FLAG_B      (0x10)
#define CPU_FLAG_U      (0x20)
#define CPU_FLAG_V      (0x40)
#define CPU_FLAG_N      (0x80)

void CPUReset(void);                                                                // Reset : through the vector at $FFFC.
int CPUExecute(int cycles);                                                         // Run for at least this many cycles.
void CPUSetIRQ(bool asserted);                                                      // The IRQ line, from the machine.
void CPUStopExecution(void);                                                        // From a memory access : CPUExecute()
                                                                                    // returns after this instruction.
#define CPU_DISASSEMBLY (16)                                                        // Room for an instruction's text
int CPUDisassemble(uint16_t address,const uint8_t *bytes,char *text);               // An instruction as text, and its length

extern uint8_t cpu7501Cycles[256];                                                  // Each opcode's cycles, without extras.
void CPUMakeCycles(void);                                                           // Works them out
