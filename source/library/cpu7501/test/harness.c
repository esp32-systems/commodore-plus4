// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Tests the 7501 core : Klaus Dormann's functional test, and Tom Harte's
//                  single step tests (converted by harte.py)
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      harness klaus <6502_functional_test.bin> <success address>
//          Loads the 64K image, starts at $0400, and runs until the program jumps to
//          itself : passed if that is at the success address.
//
//      harness irq
//          Interrupts : the I flag's delay after CLI and SEI, and the interrupt itself.
//
//      harness disassembler
//          The disassembler's lengths, against the core, and some of its text.
//
//      harness harte <file.bin> ...
//          Runs every test in each file (harte.py's format) : one instruction from the
//          state given, then compares the registers, memory and the cycles taken.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

// The whole 64K is RAM here : no ROM, no I/O.
static uint8_t memory[0x10000];

#define CPU_READ(a)         (memory[a])
#define CPU_WRITE(a,d)      { memory[a] = (d); }
#include "cpu7501_execute.h"

/**
 * @brief      Klaus Dormann's functional test : runs until a jump to itself.
 */
static int _Klaus(const char *file,unsigned success) {
    FILE *f = fopen(file,"rb");
    if (f == NULL || fread(memory,1,sizeof(memory),f) != sizeof(memory)) {
        fprintf(stderr,"Can't read %s\n",file);return 2;
    }
    fclose(f);
    // The program starts at $0400, not from the reset vector.
    cpu.pc = 0x0400;cpu.s = 0xFF;cpu.p = CPU_FLAG_I | CPU_FLAG_U;cpu.irqMask = 1;
    uint16_t last = 0xFFFF;
    long instructions = 0;
    while (cpu.pc != last && !cpu.jammed) {                                         // One instruction at a time, until
        last = cpu.pc;                                                              // one leaves it where it was.
        CPUExecute(1);
        instructions++;
    }
    bool passed = (cpu.pc == success);
    printf("Klaus Dormann's test : %s at $%04X, %ld instructions, %llu cycles\n",
                passed ? "passed" : "FAILED",cpu.pc,instructions,(unsigned long long)cpu.cycles);
    return passed ? 0 : 1;
}

typedef struct {                                                                    // A state, as harte.py writes it.
    uint16_t pc;
    uint8_t s,a,x,y,p;
    int count;
    uint16_t address[64];
    uint8_t value[64];
} STATE;

/**
 * @brief      Read one state from a file.
 *
 * @param[in]  f   The file
 * @param      st  Filled in
 *
 * @return     1, or 0 at the end of the file or if it's damaged
 */
static int _ReadState(FILE *f,STATE *st) {
    uint8_t b[9];
    if (fread(b,1,9,f) != 9) return 0;
    st->pc = b[0] | (b[1] << 8);st->s = b[2];st->a = b[3];st->x = b[4];st->y = b[5];st->p = b[6];
    st->count = b[7] | (b[8] << 8);
    if (st->count > 64) return 0;
    for (int i = 0;i < st->count;i++) {
        uint8_t r[3];
        if (fread(r,1,3,f) != 3) return 0;
        st->address[i] = r[0] | (r[1] << 8);st->value[i] = r[2];
    }
    return 1;
}

/**
 * @brief      Tom Harte's tests, in harte.py's form : name, initial state, final state,
 *             cycles.
 */
static int _Harte(const char *file,long *passed,long *failed) {
    FILE *f = fopen(file,"rb");
    if (f == NULL) { fprintf(stderr,"Can't read %s\n",file);return 2; }
    char name[64];
    int shown = 0;
    long fileFailed = 0;
    // A record for each test, until the file ends.
    while (1) {
        int len = fgetc(f);
        if (len == EOF) break;
        if (len >= (int)sizeof(name) || fread(name,1,len,f) != (size_t)len) break;
        name[len] = '\0';
        STATE in,out;
        uint8_t cyc[2];
        if (!_ReadState(f,&in) || !_ReadState(f,&out) || fread(cyc,1,2,f) != 2) {
            fprintf(stderr,"%s : bad record\n",file);return 2;
        }
        int cycles = cyc[0] | (cyc[1] << 8);

        // Set up the memory and the registers, then run one instruction.
        for (int i = 0;i < in.count;i++) memory[in.address[i]] = in.value[i];
        cpu.pc = in.pc;cpu.s = in.s;cpu.a = in.a;cpu.x = in.x;cpu.y = in.y;cpu.p = in.p;
        cpu.irq = false;cpu.jammed = false;cpu.irqMask = (in.p >> 2) & 1;
        int ran = CPUExecute(1);

        // Look for the first thing that is different.
        char why[160] = "";
        if (cpu.pc != out.pc) snprintf(why,sizeof(why),"PC %04X not %04X",cpu.pc,out.pc);
        else if (cpu.a != out.a || cpu.x != out.x || cpu.y != out.y || cpu.s != out.s)
            snprintf(why,sizeof(why),"A X Y S %02X %02X %02X %02X not %02X %02X %02X %02X",
                            cpu.a,cpu.x,cpu.y,cpu.s,out.a,out.x,out.y,out.s);
        // (B and the unused bit aren't in the register, so don't count.)
        else if ((cpu.p | 0x30) != (out.p | 0x30))
            snprintf(why,sizeof(why),"P %02X not %02X",cpu.p,out.p);
        else if (ran != cycles) snprintf(why,sizeof(why),"%d cycles not %d",ran,cycles);
        else {
            for (int i = 0;i < out.count && why[0] == '\0';i++) {
                if (memory[out.address[i]] != out.value[i])
                    snprintf(why,sizeof(why),"[%04X] = %02X not %02X",out.address[i],memory[out.address[i]],out.value[i]);
            }
        }
        if (why[0] != '\0') {
            fileFailed++;
            // Only the first few are shown.
            if (shown++ < 3) printf("    %s : %s\n",name,why);
        } else {
            (*passed)++;
        }
        for (int i = 0;i < in.count;i++) memory[in.address[i]] = 0;                 // Clean, for the next.
        for (int i = 0;i < out.count;i++) memory[out.address[i]] = 0;
    }
    fclose(f);
    *failed += fileFailed;
    if (fileFailed != 0) printf("%s : %ld failed\n",file,fileFailed);
    return 0;
}

/**
 * @brief      Interrupts, which neither of the others tests : CLI and SEI change I one
 *             instruction late (even across calls to CPUExecute()), the interrupt's 7
 *             cycles, what it pushes, and RTI.
 */
static int _Irq(void) {
    static const uint8_t program[] = { 0x58,0xE8,0xE8,0x4C,0x02,0x10 };           // 1000 cli ; 1001 inx ; 1002 inx ; jmp 1002
    static const uint8_t handler[] = { 0xC8,0x40 };                                 // 2000 iny ; rti
    static const uint8_t program2[] = { 0x78,0xE8 };                                // 3000 sei ; inx
    int failed = 0;
    #define CHECK(c,what)  if (!(c)) { printf("    interrupts : %s\n",what);failed++; }
    memset(memory,0,sizeof(memory));
    memcpy(memory + 0x1000,program,sizeof(program));
    memcpy(memory + 0x2000,handler,sizeof(handler));
    memcpy(memory + 0x3000,program2,sizeof(program2));
    // Reset at $1000, and the interrupt at $2000.
    memory[0xFFFC] = 0x00;memory[0xFFFD] = 0x10;memory[0xFFFE] = 0x00;memory[0xFFFF] = 0x20;
    CPUReset();
    CPUSetIRQ(true);
    // CLI itself, then the instruction after it, run first.
    CPUExecute(1);CHECK(cpu.pc == 0x1001,"not taken during CLI");
    CPUExecute(1);CHECK(cpu.pc == 0x1002 && cpu.x == 1,"not taken straight after CLI");
    // Then the interrupt : 7 cycles and 3 bytes on the stack.
    int c = CPUExecute(1);
    CHECK(cpu.pc == 0x2000 && c == 7,"taken, in 7 cycles");
    CHECK(cpu.s == 0xFA && memory[0x1FD] == 0x10 && memory[0x1FC] == 0x02,"return address pushed");
    CHECK((memory[0x1FB] & (CPU_FLAG_B | CPU_FLAG_I)) == 0,"status pushed with B and I clear");
    CHECK(cpu.p & CPU_FLAG_I,"I set");
    CPUSetIRQ(false);
    // The handler's INY and RTI, and back to where it was.
    CPUExecute(1);CPUExecute(1);
    CHECK(cpu.pc == 0x1002 && cpu.y == 1 && !(cpu.p & CPU_FLAG_I),"RTI");
    cpu.pc = 0x3000;cpu.p &= ~CPU_FLAG_I;cpu.irqMask = 0;                           // One arriving during SEI : still
    CPUExecute(1);                                                                  // taken after it.
    CPUSetIRQ(true);
    CPUExecute(1);CHECK(cpu.pc == 0x2000,"taken straight after SEI");
    printf("Interrupts : %s\n",failed == 0 ? "passed" : "FAILED");
    return failed == 0 ? 0 : 1;
}

/**
 * @brief      The disassembler : each instruction's length is how far the core goes to run
 *             it, and a few are right as text.
 */
static int _Disassembler(void) {
    static const struct { uint8_t bytes[3];const char *text; } some[] = {
        { { 0x00 },"brk" },{ { 0xA9,0x41 },"lda #$41" },{ { 0xB1,0x22 },"lda ($22),y" },{ { 0xA1,0x22 },"lda ($22,x)" },
        { { 0x9D,0x00,0x0C },"sta $0c00,x" },{ { 0xB6,0x10 },"ldx $10,y" },{ { 0xBE,0x34,0x12 },"ldx $1234,y" },
        { { 0x6C,0xFE,0xFF },"jmp ($fffe)" },{ { 0x20,0xD2,0xFF },"jsr $ffd2" },{ { 0x0A },"asl" },
        { { 0xD0,0xFE },"bne $1000" },{ { 0x10,0x10 },"bpl $1012" },{ { 0x94,0x10 },"sty $10,x" },{ { 0x97,0x10 },"sax $10,y" },
        { { 0x2C,0x19,0xFF },"bit $ff19" },{ { 0xE0,0x05 },"cpx #$05" },{ { 0x99,0x00,0x0C },"sta $0c00,y" } };
    int failed = 0;
    char text[CPU_DISASSEMBLY];
    for (int op = 0;op < 256;op++) {
        if ((op & 0x1F) == 0x10 || cpu7501Cycles[op] == 0) continue;                // Branches, and JAMs
        if (op == 0x00 || op == 0x20 || op == 0x40 || op == 0x60 || op == 0x4C || op == 0x6C) continue; // Jumps
        uint8_t bytes[3] = { op,0x10,0x20 };
        memset(memory,0,sizeof(memory));
        memcpy(memory + 0x1000,bytes,3);
        cpu.pc = 0x1000;cpu.a = cpu.x = cpu.y = 0;cpu.s = 0xFF;cpu.p = CPU_FLAG_I | CPU_FLAG_U;
        cpu.irq = cpu.jammed = false;cpu.irqMask = 1;
        CPUExecute(1);
        if (cpu.pc - 0x1000 != CPUDisassemble(0x1000,bytes,text)) { printf("  %02X : %s isn't %d long\n",op,text,cpu.pc - 0x1000);failed++; }
    }
    for (unsigned i = 0;i < sizeof(some) / sizeof(some[0]);i++) {
        CPUDisassemble(0x1000,some[i].bytes,text);
        if (strcmp(text,some[i].text) != 0) { printf("  '%s' should be '%s'\n",text,some[i].text);failed++; }
    }
    printf("Disassembler : %s\n",failed == 0 ? "passed" : "FAILED");
    return failed == 0 ? 0 : 1;
}

/**
 * @brief      The program : which test to run is on the command line.
 *
 * @param[in]  argc  How many words
 * @param[in]  argv  The words
 *
 * @return     0 if it passed, 1 if not, 2 if it couldn't be run
 */
int main(int argc,char *argv[]) {
    CPUMakeCycles();
    if (argc >= 4 && strcmp(argv[1],"klaus") == 0) {
        return _Klaus(argv[2],(unsigned)strtoul(argv[3],NULL,16));
    }
    if (argc >= 2 && strcmp(argv[1],"irq") == 0) return _Irq();
    if (argc >= 2 && strcmp(argv[1],"disassembler") == 0) return _Disassembler();
    if (argc >= 3 && strcmp(argv[1],"harte") == 0) {
        long passed = 0,failed = 0;
        for (int i = 2;i < argc;i++) {
            if (_Harte(argv[i],&passed,&failed) != 0) return 2;
        }
        printf("Tom Harte's tests : %ld passed, %ld failed\n",passed,failed);
        return failed == 0 ? 0 : 1;
    }
    fprintf(stderr,"harness klaus <file> <success address> | harness irq | harness disassembler | harness harte <file.bin> ...\n");
    return 2;
}
