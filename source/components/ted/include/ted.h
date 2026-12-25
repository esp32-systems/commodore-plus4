// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted.h
//      Purpose :   The TED (7360) : video, sound, timers, interrupts, the keyboard latch
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine keeps the CPU's count of cycles in the raster line, and TEDTo() brings the
//      TED up to one of them : it fetches the row's attributes or characters if it is a bad
//      line, counts the timers, and gives the place in the line, as the TED takes some of
//      the line's cycles for itself. When the line has no more for the CPU, TEDEndLine()
//      draws it and starts the next. Writes to the registers that change the picture are kept
//      with when in the line they happened, so a change part way along shows from there.
//
//      Both standards have 114 cycles of the fast clock in a line : NTSC 262 lines at
//      1.790MHz, PAL 312 at 1.773MHz. The timers count at half that rate, the sound's
//      oscillators at an eighth.
//
//      The machine provides what the TED needs from it (below) : its memory, the
//      keyboard and joysticks, and the CPU's IRQ line.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define TED_CYCLES_LINE     (114)                                                   // Fast clock cycles a line
#define TED_LINES_PAL       (312)
#define TED_LINES_NTSC      (262)
#define TED_HZ_PAL          (1773447)                                               // The fast clock
#define TED_HZ_NTSC         (1789772)
#define TED_LAST_DMA_LINE   (203)                                                   // The last line with a fetch

#define TED_IRQ_RASTER      (0x02)                                                  // $FF09 / $FF0A's bits
#define TED_IRQ_TIMER1      (0x08)
#define TED_IRQ_TIMER2      (0x10)
#define TED_IRQ_TIMER3      (0x40)

#define TED_MAX_CHANGES     (24)                                                    // Picture changes kept in a line

typedef struct _tedchange {                                                         // A register written in the line
    uint8_t tick,reg,value;
} TEDCHANGE;

typedef struct _ted {
    bool pal;                                                                       // The standard
    int lines;                                                                      // Lines in a frame
    uint8_t reg[0x20];                                                              // $FF00-$FF1F as written
    int raster;                                                                     // The line now (0 .. 511)
    int tvLine;                                                                     // Lines since vertical sync
    int vsyncLine;                                                                  // The raster line of vertical sync
    uint8_t irqStatus;                                                              // $FF09's flags
    int timer[3];                                                                   // Fast cycles left (2 a count)
    int timerTick;                                                                  // They are counted to here in the line
    int flagTick;                                                                   // When in the line the last flag was set
    bool timerRunning[3];
    uint16_t timer1Reload;
    uint8_t keyboard;                                                               // $FF08, as latched
    uint8_t cursorPhase;                                                            // Frames, for flashing (0-31)
    bool romSelected;                                                               // $FF3E / $FF3F : for $FF13's bit 0
    //
    //      The CPU's cycles in this line.
    //
    int slots;                                                                      // The kind of line (SLOT_xxx)
    int slotOffset;                                                                 // Added to the CPU's count for its table
    int lineCycles;                                                                 // How many the CPU has
    int fetchCycle;                                                                 // The one the fetches come at
    bool fetched;                                                                   // They have been
    int cycle;                                                                      // The CPU's, as TEDTo() was last told
    bool frameDone;                                                                 // The display's last line is drawn
    //
    //      Fetching.
    //
    bool window;                                                                    // Lines 0-203 of a frame with the display on
    bool fetching;                                                                  // Bad lines this frame ($FF06 bit 4 in line 0)
    bool blank;                                                                     // The upper or lower border
    int rowBase;                                                                    // Where rows are fetched (0-1023)
    int counter;                                                                    // $FF1A/B : it, moving on 40 a line
    int displayRow;                                                                 // The row being shown's position
    int ycounter;                                                                   // Its line (0-7)
    bool idle;                                                                      // No row being shown
    uint8_t attributes[40],characters[40];                                          // The row's, as fetched
    uint8_t attributesNext[40];                                                     // Fetched, for the next line
    //
    //      The picture's registers as the line started, and what changed in it.
    //
    uint8_t lineReg[0x20];
    TEDCHANGE change[TED_MAX_CHANGES];
    int changes;
} TED;

extern TED ted;
extern uint32_t tedPalette[128];                                                    // 0xRRGGBB : luminance << 4 | hue
void TEDMakePalette(void);

// The machine calls these.
void TEDReset(bool pal);
uint8_t TEDRead(uint8_t reg,int tick);                                              // $FF00-$FF1F (reg 0-31) ; tick :
void TEDWrite(uint8_t reg,uint8_t value,int tick);                                  // fast cycles into the line (0-113)
void TEDSetROM(bool selected);                                                      // $FF3E (true) / $FF3F (false)
int TEDTo(int cycle);                                                               // Up to a CPU cycle of the line : the fast
                                                                                    // cycle that is, or -1 if it has ended
int TEDNextEvent(int cycle);                                                        // The CPU cycle to run to from this one
int TEDEndLine(void);                                                               // Draw it, start the next ; the CPU cycles
                                                                                    // the line had
bool TEDIRQ(void);                                                                  // The TED's IRQ output
void TEDRedraw(void);                                                               // Send every line from the next frame
void TEDDrawTo(uint8_t *picture);                                                   // Draw in memory, not on the display
void TEDSoundSource(int16_t *stereo,int frames);                                    // The sound, for SNDSetSource()

#define TED_DISPLAY_LINES   (240)                                                   // Lines shown (each 3 high), from
#define TED_DISPLAY_TOP     (16)                                                    // 16 above raster line 0
#define TED_VSYNC_PAL       (257)                                                   // The raster lines of vertical sync
#define TED_VSYNC_NTSC      (229)

//
//      From the machine.
//
const uint8_t *MCHVideoMemory(uint16_t address,bool rom);                           // What the TED fetches at an address :
                                                                                    // RAM (at least 8K from there), or the
                                                                                    // ROM banked in if rom and >= $8000
uint8_t MCHKeyboard(uint8_t written);                                               // $FF08 written : the keys and joysticks
void MCHUpdateIRQ(void);                                                            // The TED's IRQ output has changed
