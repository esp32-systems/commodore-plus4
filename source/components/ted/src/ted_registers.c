// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted_registers.c
//      Purpose :   The TED's registers, timers, raster and interrupts
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Checked against VICE's ted-mem.c, ted-timer.c, ted-fetch.c and ted.c : the unused
//      bits that read as 1, the IRQ flags (raster 1, timers 3, 4 and 6 ; bit 7 any), timer
//      1 reloading and timers 2 and 3 running on from $FFFF, a write to a timer's low byte
//      stopping it and to its high byte starting it.
//
//      The CPU's cycles : of the line's 114 fast ones the TED takes
//
//          with the display on, lines 0-203    each even one from 4 to 100 (65 are left)
//          other lines                         92 94 96 98 100, for refresh (109)
//          single clock ($FF13 bit 1)          each even one (57)
//          a bad line                          all of 4 to 89 too (22, or 14)
//
//      The fetches are at cycle 4. On lines 0-203, one whose low 3 bits are the vertical
//      scroll then fetches the next row's attributes, shown from the next line ; and one
//      whose low 3 bits are 1 more fetches its characters. What the registers were at that
//      moment is what matters, so a program can force a fetch on any line (FLI).
//
//      There are three counters : the line in the row (ycounter), where rows are fetched from
//      (rowBase, moved on 40 at the end of the row's 7th line) and where the bitmap is shown
//      from (displayRow, moved on at the end of its 8th). None of them depends on a fetch.
//
//      Interrupts are raised at their own cycle : the raster's as its line starts, and a
//      timer's as it gets to 0.
//
//      A frame ends at vertical sync (raster 257 PAL, 229 NTSC), or if that doesn't come,
//      40 lines after it should have, as a TV would. The raster can be written, and if set
//      past the frame's end counts on to 511.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "cpu7501.h"
#include "ted.h"
#include "ted_private.h"

TED ted;

#define SLOT_WINDOW     (1)                                                         // Kinds of line, added together
#define SLOT_BAD        (2)
#define SLOT_SINGLE     (4)
#define FETCH_TICK      (4)                                                         // When in the line the fetches are

//
//      The CPU doesn't get every cycle : the TED takes some, and which ones depends on the kind of
//      line. These tables, made once, go between the CPU's count in a line and the place in it, so
//      neither has to be stepped through a cycle at a time.
//
static uint8_t slotTick[8][TED_CYCLES_LINE + 2];                                    // Where the CPU's nth cycle is
static uint8_t slotCount[8][TED_CYCLES_LINE + 1];                                   // How many there are before a place

/**
 * @brief      Work out the CPU's cycles in each kind of line.
 */
static void _MakeSlots(void) {
    // There are 8 kinds, as the three things a line can be go together in any way.
    for (int kind = 0;kind < 8;kind++) {
        int n = 0;
        for (int t = 0;t < TED_CYCLES_LINE;t++) {
            slotCount[kind][t] = n;
            bool even = (t & 1) == 0;
            // With the screen on, the even cycles up to 100 are the TED's, for the characters'
            // shapes. Without, only the 5 at 92-100 are, to refresh the memory.
            bool taken = even && t <= 100 && t >= ((kind & SLOT_WINDOW) ? FETCH_TICK : 92);
            // Single speed : the CPU has no even cycles at all.
            if ((kind & SLOT_SINGLE) && even) taken = true;
            // A bad line : the TED takes 86 in a row to fetch the attributes or characters.
            if ((kind & SLOT_BAD) && t >= FETCH_TICK && t < FETCH_TICK + 86) taken = true;
            if (!taken) slotTick[kind][n++] = t;
        }
        slotCount[kind][TED_CYCLES_LINE] = n;
        // Past the end, they are all at the end.
        while (n < TED_CYCLES_LINE + 2) slotTick[kind][n++] = TED_CYCLES_LINE;
    }
}

/**
 * @brief      The line is of another kind from here on.
 *
 * @param[in]  kind   SLOT_xxx
 * @param[in]  cycle  The CPU's cycle here
 * @param[in]  tick   and the place in the line
 */
static void _SetSlots(int kind,int cycle,int tick) {
    ted.slots = kind;
    // The CPU has had some cycles of the old kind, so its count isn't the new kind's : this is the
    // difference, added when a table is used.
    ted.slotOffset = slotCount[kind][tick] - cycle;
    ted.lineCycles = slotCount[kind][TED_CYCLES_LINE] - ted.slotOffset;
    ted.fetchCycle = slotCount[kind][FETCH_TICK] - ted.slotOffset;
}

static void _StartLine(void);

/**
 * @brief      Power on.
 *
 * @param[in]  pal   PAL (or NTSC)
 */
void TEDReset(bool pal) {
    memset(&ted,0,sizeof(ted));
    ted.pal = pal;
    ted.lines = pal ? TED_LINES_PAL : TED_LINES_NTSC;
    // $FF07 bit 6 says NTSC, until the kernal sets it.
    ted.reg[0x07] = pal ? 0x00 : 0x40;
    ted.keyboard = 0xFF;
    ted.romSelected = true;
    // The timers count from 65536, in fast cycles : so twice as many.
    for (int i = 0;i < 3;i++) ted.timer[i] = 65536 * 2;
    ted.raster = 0;
    ted.vsyncLine = pal ? TED_VSYNC_PAL : TED_VSYNC_NTSC;
    ted.tvLine = ted.lines - ted.vsyncLine;                                         // (Raster 0's.)
    // Nothing is shown until a program turns the screen on.
    ted.idle = ted.blank = true;
    _MakeSlots();
    _TEDSoundReset();
    _StartLine();
}

/**
 * @brief      The IRQ output : a flag set whose interrupt is enabled.
 */
bool TEDIRQ(void) {
    // The bits that are enabled in $FF0A are in the same places as their flags : raster 1, timers 3,
    // 4 and 6.
    return (ted.irqStatus & ted.reg[0x0A] & 0x5A) != 0;
}

/**
 * @brief      Set IRQ flags, and tell the machine.
 */
void _TEDFlag(uint8_t flags) {
    bool was = TEDIRQ();
    ted.irqStatus |= flags;
    // Only a change matters to the CPU.
    if (TEDIRQ() != was) MCHUpdateIRQ();
}

/**
 * @brief      Count the timers on to a place in the line, flagging those that run out.
 */
static void _TimersTo(int tick) {
    static const uint8_t flag[3] = { TED_IRQ_TIMER1,TED_IRQ_TIMER2,TED_IRQ_TIMER3 };
    int ticks = tick - ted.timerTick;
    if (ticks <= 0) return;
    // They are only counted when someone looks, or one could run out.
    ted.timerTick = tick;
    for (int n = 0;n < 3;n++) {
        if (!ted.timerRunning[n]) continue;
        ted.timer[n] -= ticks;
        while (ted.timer[n] <= 0) {
            // When it got to 0, so the CPU's interrupt is at the right cycle.
            ted.flagTick = tick + ted.timer[n];                                     // (It may have been a little before.)
            _TEDFlag(flag[n]);
            // Timer 1 starts again from what was written to it, and the others from 65536. Adding
            // keeps the cycles past 0.
            ted.timer[n] += ((n == 0 && ted.timer1Reload != 0) ? ted.timer1Reload : 65536) * 2;
        }
    }
}

/**
 * @brief      Read a register.
 *
 * @param[in]  reg   0-31 ($FF00-$FF1F)
 * @param[in]  tick  Fast cycles into the line
 *
 * @return     Its value
 */
uint8_t TEDRead(uint8_t reg,int tick) {
    reg &= 0x1F;
    switch (reg) {
        case 0x00:  case 0x02:  case 0x04:                                          // Timers
            // A timer is kept in fast cycles, and reads at half that : so bits 1-8 are the low byte.
            return (ted.timer[reg >> 1] >> 1) & 0xFF;
        case 0x01:  case 0x03:  case 0x05:
            return (ted.timer[reg >> 1] >> 9) & 0xFF;
        case 0x08:                                                                  // The keyboard latch
            return ted.keyboard;
        case 0x09:
            // Bit 7 is the IRQ line. The bits that aren't there read as 1.
            return ted.irqStatus | (TEDIRQ() ? 0x80 : 0x00) | 0x25;
        case 0x0A:
            return (ted.reg[0x0A] & 0x5F) | 0xA0;
        case 0x0C:
            return ted.reg[0x0C] | 0xFC;
        case 0x10:
            return (ted.reg[0x10] & 0x03) | 0xFC;
        case 0x12:
            return ted.reg[0x12] | 0xC0;
        case 0x13:
            // Bit 0 is whether ROM is seen.
            return (ted.reg[0x13] & 0xFE) | (ted.romSelected ? 1 : 0);
        case 0x15:  case 0x16:  case 0x17:  case 0x18:  case 0x19:                  // Colours
            return ted.reg[reg] | 0x80;
        case 0x1A:                                                                  // The row's position
            return ((ted.counter >> 8) & 3) | 0xFC;
        case 0x1B:
            return ted.counter & 0xFF;
        case 0x1C:
            return ((ted.raster >> 8) & 1) | 0xFE;
        case 0x1D:
            return ted.raster & 0xFF;
        case 0x1E: {                                                                // Where the beam is across
            // The picture's left is at cycle 16, 4 pixels a cycle, and the register counts in twos.
            int x = (tick - 16) * 4;
            if (x < 0) x += TED_CYCLES_LINE * 4;
            return (x >> 1) & 0xFE;
        }
        case 0x1F:
            // The flash counter in bits 3-6, and the line of the row in bits 0-2.
            return 0x80 | ((ted.cursorPhase & 0x0F) << 3) | (ted.ycounter & 7);
    }
    return ted.reg[reg];
}

/**
 * @brief      Which line the raster interrupt is at : $FF0B, with its top bit in $FF0A.
 *
 * @return     0-511
 */
static int _Compare(void) {
    return ((ted.reg[0x0A] & 1) << 8) | ted.reg[0x0B];
}

/**
 * @brief      The raster line to interrupt at has changed : if it is this one, do, if the
 *             interrupt is on.
 */
static void _CompareChanged(int tick) {
    if (ted.raster != _Compare() || !(ted.reg[0x0A] & TED_IRQ_RASTER)) return;
    ted.flagTick = tick;
    _TEDFlag(TED_IRQ_RASTER);
}

/**
 * @brief      A register that changes the picture : kept, with when in the line it was
 *             written, so the line can be drawn as it was before it and after.
 */
static void _Change(uint8_t reg,uint8_t value,int tick) {
    // (With more changes than there is room for in a line, the rest are missed, but the register is
    // still right at the end.)
    if (ted.reg[reg] != value && ted.changes < TED_MAX_CHANGES) {
        TEDCHANGE *c = &ted.change[ted.changes++];
        c->tick = tick;c->reg = reg;c->value = value;
    }
    ted.reg[reg] = value;
}

/**
 * @brief      Fetch from the video matrix (attributes, or characters at +$400) : 40
 *             bytes from a row's position, which wraps in the 1K.
 */
static void _Fetch(uint8_t *to,uint16_t offset,int position) {
    // $FF14 bits 3-7 say which 2K the matrix is in : attributes, then characters $400 on.
    uint16_t matrix = ((ted.reg[0x14] & 0xF8) << 8) + offset;
    const uint8_t *from = MCHVideoMemory(matrix,ted.romSelected);
    for (int i = 0;i < 40;i++) to[i] = from[(position + i) & 0x3FF];
}

/**
 * @brief      Write a register.
 *
 * @param[in]  reg    0-31 ($FF00-$FF1F)
 * @param[in]  value  The value
 * @param[in]  tick   Fast cycles into the line
 */
void TEDWrite(uint8_t reg,uint8_t value,int tick) {
    reg &= 0x1F;
    switch (reg) {
        case 0x00:  case 0x02:  case 0x04: {                                        // Timer low : stops it
            int n = reg >> 1;
            // The byte that isn't written stays as it is in the count.
            int count = ((ted.timer[n] >> 1) & 0xFF00) | value;
            // Timer 1 remembers what was written, to start again from.
            if (n == 0) count = ted.timer1Reload = (ted.timer1Reload & 0xFF00) | value;
            // 0 is 65536.
            ted.timer[n] = (count == 0 ? 65536 : count) * 2;
            ted.timerRunning[n] = false;
            break;
        }
        case 0x01:  case 0x03:  case 0x05: {                                        // Timer high : starts it
            int n = reg >> 1;
            int count = ((ted.timer[n] >> 1) & 0xFF) | (value << 8);
            if (n == 0) count = ted.timer1Reload = (ted.timer1Reload & 0x00FF) | (value << 8);
            ted.timer[n] = (count == 0 ? 65536 : count) * 2;
            ted.timerRunning[n] = true;
            // The CPU is running to an event worked out before this, so stop it to have that done
            // again.
            CPUStopExecution();                                                     // (It may be the next event.)
            break;
        }
        case 0x08:                                                                  // Latch the keyboard
            ted.keyboard = MCHKeyboard(value);
            // Writing it reads the keys : the value picks the joysticks.
            break;
        case 0x09: {                                                                // Acknowledge
            bool was = TEDIRQ();
            // A 1 clears that flag.
            ted.irqStatus &= ~(value & 0x5E);
            if (TEDIRQ() != was) MCHUpdateIRQ();
            break;
        }
        case 0x0A: {                                                                // Enable, raster bit 8
            bool was = TEDIRQ();
            int compare = _Compare();
            ted.reg[0x0A] = value;
            ted.flagTick = tick;
            if (TEDIRQ() != was) MCHUpdateIRQ();
            // If that moved the raster's line to this one, interrupt now.
            if (_Compare() != compare) _CompareChanged(tick);
            break;
        }
        case 0x0B: {                                                                // Raster bits 0-7
            bool same = (ted.reg[0x0B] == value);
            ted.reg[0x0B] = value;
            if (!same) _CompareChanged(tick);
            break;
        }
        case 0x0E:  case 0x0F:  case 0x10:  case 0x11:                              // Sound
            // The sound up to now is made with the old value.
            _TEDSoundTo(tick);
            ted.reg[reg] = value;
            _TEDSoundWrite(reg,value,tick);
            break;
        case 0x12:                                                                  // Sound, and the bitmap
            _TEDSoundTo(tick);
            _Change(reg,value,tick);
            _TEDSoundWrite(reg,value,tick);
            break;
        case 0x06:
            _Change(reg,value,tick);
            // Turning the screen on in line 0 starts the rows, as it is looked at all through that
            // line.
            if (ted.raster == 0 && (value & 0x10)) { ted.fetching = true;ted.ycounter = 0; }
            if (value & 0x08) {                                                     // 24 or 25 rows : the border
                if (ted.raster == 200 && tick > 0) ted.blank = true;                // as it was already turned on or off
                // The border opens, or closes, as the beam gets to its line : a program that changes
                // the number of rows at the right time keeps it open.
                else if (ted.raster == 8 && (value & 0x10)) ted.blank = false;
            } else {
                if (ted.raster == 4 && (value & 0x10)) ted.blank = false;
                else if (ted.raster == 203) ted.blank = true;
            }
            break;
        case 0x13: {
            bool speed = ((ted.reg[0x13] ^ value) & 0x02) != 0;
            _Change(reg,value,tick);
            if (speed) {                                                            // The rest of the line changes speed
                _SetSlots((ted.slots & ~SLOT_SINGLE) | ((value & 0x02) ? SLOT_SINGLE : 0),ted.cycle,tick);
                CPUStopExecution();
            }
            break;
        }
        case 0x07:  case 0x0C:  case 0x0D:  case 0x14:                              // The picture
        case 0x15:  case 0x16:  case 0x17:  case 0x18:  case 0x19:
            _Change(reg,value,tick);
            break;
        case 0x1A:                                                                  // The row's position, as it counts
            // Bit 8 of the position. The low byte stays.
            ted.counter = ((value & 1) << 8) | (ted.counter & 0xFF);
            break;
        case 0x1B:
            ted.counter = (ted.counter & 0x100) | value;
            break;
        case 0x1C:                                                                  // The raster can be set : past
            ted.raster = ((value & 1) << 8) | (ted.raster & 0xFF);                  // the frame's end it counts on
            ted.fetched = true;                                                     // to 511. (No fetch until a line
            break;                                                                  // starts.)
        case 0x1D:
            ted.raster = (ted.raster & 0x100) | value;
            ted.fetched = true;
            break;
        case 0x1F: {                                                                // The row's line, and the flash counter
            int count = (value >> 3) & 0x0F,phase = ted.cursorPhase & 0x10;
            // Writing the counter while it was 15 can look like it going round, which turns the
            // cursor's phase over.
            if ((ted.cursorPhase & 0x0F) == 0x0F && count != 0x0F) phase ^= 0x10;
            ted.cursorPhase = phase | count;
            ted.ycounter = value & 7;
            break;
        }
        default:
            ted.reg[reg] = value;
            break;
    }
}

/**
 * @brief      $FF3E (ROM) or $FF3F (RAM) has been written.
 */
void TEDSetROM(bool selected) {
    ted.romSelected = selected;
}

/**
 * @brief      Start a line : its kind, the border, and the raster interrupt.
 */
static void _StartLine(void) {
    // Keep the registers as the line started, to draw it with.
    memcpy(ted.lineReg,ted.reg,sizeof(ted.lineReg));
    ted.changes = 0;
    ted.timerTick = 0;ted.fetched = false;ted.cycle = 0;
    bool display = (ted.reg[0x06] & 0x10) != 0,rows25 = (ted.reg[0x06] & 0x08) != 0;
    if (ted.raster == 0) {
        // The fetches only go on in a frame if the screen was on in line 0.
        ted.fetching = display;
        if (display) ted.window = true;
    }
    if (ted.raster == TED_LAST_DMA_LINE + 1) ted.window = false;
    // The border opens at the first line of 24 or 25 rows, and closes after the last.
    if (ted.raster == (rows25 ? 4 : 8) && display) ted.blank = false;
    if (ted.raster == (rows25 ? 204 : 200)) ted.blank = true;
    // The attributes are fetched a line before the characters, so they wait in attributesNext for
    // the row to start.
    if (ted.fetching && (ted.raster & 7) == ((ted.reg[0x06] + 1) & 7)) {            // The attributes fetched before
        memcpy(ted.attributes,ted.attributesNext,40);
    }
    _SetSlots((ted.window ? SLOT_WINDOW : 0) | ((ted.reg[0x13] & 0x02) ? SLOT_SINGLE : 0),0,0);
    if (ted.raster == _Compare()) {
        // (Line 0's interrupt is a cycle late.)
        ted.flagTick = (ted.raster == 0) ? 1 : 0;
        _TEDFlag(TED_IRQ_RASTER);
    }
}

/**
 * @brief      Cycle 4 : fetch, if this is a bad line.
 */
static void _FetchRow(void) {
    ted.fetched = true;
    if (ted.raster > TED_LAST_DMA_LINE) return;
    // Every line starts from its row's position.
    ted.counter = ted.rowBase;
    if (!ted.fetching) return;
    int scroll = ted.reg[0x06] & 7;
    bool bad = false;
    // The second bad line of a row : the characters.
    if ((ted.raster & 7) == ((scroll + 1) & 7) && ted.raster > 0) {                 // Characters
        _Fetch(ted.characters,0x400,ted.rowBase);
        ted.idle = false;
        bad = true;
    }
    // The first, the line before : the attributes.
    if ((ted.raster & 7) == scroll && ted.raster < TED_LAST_DMA_LINE) {              // Attributes
        _Fetch(ted.attributesNext,0x000,ted.rowBase);
        bad = true;
    }
    // The TED has taken the bus, so there are fewer cycles for the CPU.
    if (bad) _SetSlots(ted.slots | SLOT_BAD,ted.fetchCycle,FETCH_TICK);
}

/**
 * @brief      Bring the TED up to one of the CPU's cycles in the line.
 *
 * @param[in]  cycle  How many the CPU has had since the line started
 *
 * @return     The fast cycle in the line that is (0-113), or -1 if the line has ended :
 *             then call TEDEndLine().
 */
int TEDTo(int cycle) {
    // The fetch is done as the CPU passes it, so it sees what has been written by then.
    if (!ted.fetched && cycle >= ted.fetchCycle) _FetchRow();
    if (cycle >= ted.lineCycles) { _TimersTo(TED_CYCLES_LINE);return -1; }
    ted.cycle = cycle;
    // From the CPU's count to the place in the line.
    int tick = slotTick[ted.slots][cycle + ted.slotOffset];
    _TimersTo(tick);
    return tick;
}

/**
 * @brief      How far the CPU can run before the TED has something to do : the fetches, a
 *             timer running out, or the end of the line.
 *
 * @param[in]  cycle  Where it is (TEDTo() has been called for it)
 *
 * @return     The CPU cycle in the line : more than cycle
 */
int TEDNextEvent(int cycle) {
    int next = ted.lineCycles;
    // The fetch changes the line's length, so stop there.
    if (!ted.fetched && ted.fetchCycle < next) next = ted.fetchCycle;
    static const uint8_t flag[3] = { TED_IRQ_TIMER1,TED_IRQ_TIMER2,TED_IRQ_TIMER3 };
    for (int n = 0;n < 3;n++) {
        // A timer whose interrupt is off can wait, as nobody will notice.
        if (!ted.timerRunning[n] || !(ted.reg[0x0A] & flag[n])) continue;
        int at = ted.timerTick + ted.timer[n];
        // Not in this line.
        if (at >= TED_CYCLES_LINE) continue;
        at = slotCount[ted.slots][at] - ted.slotOffset;
        if (at < next) next = at;
    }
    // (Always some way on, or the CPU would never move.)
    return next > cycle ? next : cycle + 1;
}

/**
 * @brief      End a line : draw it, move to the next, and start that.
 *
 * @return     How many cycles the CPU had in it
 */
int TEDEndLine(void) {
    int had = ted.lineCycles;
    // The sound and the picture for the line that has gone.
    _TEDSoundEndLine();
    _TEDDrawLine();
    if (!ted.idle) {                                                                // The row's counters
        ted.counter = (ted.counter + 40) & 0x3FF;
        // The next row's position is fixed at the end of line 6, and the bitmap's at the end of line
        // 7.
        if (ted.ycounter == 6) ted.rowBase = ted.counter;
        if (ted.ycounter == 7) ted.displayRow = (ted.displayRow + 40) & 0x3FF;
        if (ted.fetching) ted.ycounter = (ted.ycounter + 1) & 7;
    } else if (ted.ycounter == 6) {
        ted.rowBase = ted.counter;
    }
    if (ted.raster == TED_LAST_DMA_LINE) ted.idle = true;
    ted.raster++;
    if (ted.raster == ted.lines) {                                                  // A new frame
        // The raster starts again, and the rows with it.
        ted.raster = 0;
        ted.rowBase = ted.counter = ted.displayRow = ted.ycounter = 0;
    }
    // Only if it was written to be past the end.
    if (ted.raster == 512) ted.raster = 0;
    // The TV's own line, which goes on whatever the raster does.
    ted.tvLine++;
    if (ted.raster == ted.vsyncLine || ted.tvLine - ted.lines > 40) {               // Vertical sync (or the TV gives
        ted.tvLine = 0;                                                             // up waiting for it)
        // The cursor flashes every 16 frames.
        ted.cursorPhase = (ted.cursorPhase + 1) & 0x1F;
        ted.frameDone = true;
    }
    _StartLine();
    return had;
}
