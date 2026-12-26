// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted_sound.c
//      Purpose :   The TED's sound : two square waves, or one and noise
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As VICE's ted-sound.c (after Yape) has it :
//
//      -   Each voice's oscillator is clocked at an eighth of the fast clock. It counts
//          from its 10 bit value + 1 up to $400, then its output flips and it starts
//          again : voice 1 is $FF0E and $FF12 bits 0-1, voice 2 $FF0F and $FF10 bits 0-1.
//          A value of $3FE holds the output high.
//      -   $FF11 : bits 0-3 the volume (8 and over are all 8), bit 4 voice 1 on, bit 5
//          voice 2 on, bit 6 voice 2 is noise (if bit 5 is clear), bit 7 both outputs held
//          high, so the volume is a 4 bit D/A for samples.
//      -   The noise is an 8 bit shift register clocked each time voice 2 flips.
//      -   The output level for the volume with one voice high, and with both, is Yape's
//          measured table.
//
//      The emulation makes the sound as it runs : at the end of each line, and at a write
//      to a sound register part way through one. Each output sample is the average of the
//      oscillators' ticks in it (about 4.7 at 48kHz), with the DC taken out, into a ring
//      that TEDSoundSource() empties for the platform.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include <string.h>
#include "sound_module.h"
#include "ted.h"
#include "ted_private.h"

#define RING_SIZE       (4096)                                                      // Samples : a power of 2
#define RING_FULL       (3072)                                                      // Drop samples past this
#define RING_TARGET     (1600)                                                      // Where the player catches up to

static const int16_t oneVoice[9] = {                                                // Yape's levels, volume 0-8
    0x0000,0x024A,0x064A,0x0A4A,0x0E4A,0x124A,0x164A,0x1A4A,0x1E4A
};
static const int16_t twoVoices[9] = {
    0x0000,0x0494,0x0CD4,0x1596,0x1F30,0x29A2,0x34EC,0x410E,0x4E08
};

static struct {
    int count[2];                                                                   // Ticks to the next flip
    int period[2];                                                                  // Ticks between flips
    bool high[2];                                                                   // The outputs
    bool hold[2];                                                                   // Value $3FE : held high
    uint8_t noise;                                                                  // The shift register
    uint8_t control;                                                                // $FF11
    int done;                                                                       // Fast cycles done in this line
    int spare;                                                                      // Fast cycles to the next tick (0-7)
    uint32_t oscillatorHz,sampleHz,fraction;                                        // Ticks to samples
    int32_t sum,ticks;                                                              // This sample so far
    int32_t lastIn,lastOut;                                                         // The DC filter
} snd;

// The ring, from the emulation to the sound's own task. Each end changes only its own count, and the
// counts just go up : so no lock is needed.
static int16_t ring[RING_SIZE];
static volatile uint32_t ringIn = 0,ringOut = 0;
static int16_t lastPlayed = 0;

/**
 * @brief      A voice's 10 bit value.
 */
static int _Value(int voice) {
    return voice == 0 ? (ted.reg[0x0E] | ((ted.reg[0x12] & 3) << 8))
                      : (ted.reg[0x0F] | ((ted.reg[0x10] & 3) << 8));
}

/**
 * @brief      A voice's value has been written.
 */
static void _SetPeriod(int voice) {
    // The counter is 10 bits, so it goes round if the value is $3FF.
    int value = _Value(voice);
    int period = 0x400 - ((value + 1) & 0x3FF);
    snd.period[voice] = period;
    snd.hold[voice] = (value == 0x3FE);
    // ($3FE never flips, so it is a level.)
    if (snd.hold[voice]) snd.high[voice] = true;
}

/**
 * @brief      Power on.
 */
void _TEDSoundReset(void) {
    memset(&snd,0,sizeof(snd));
    snd.noise = 0xFF;
    // The oscillators' clock, and how many of its ticks there are to a sample : both as a fraction,
    // so nothing is lost.
    snd.oscillatorHz = (ted.pal ? TED_HZ_PAL : TED_HZ_NTSC) / 8;
    snd.sampleHz = SNDGetSampleFrequency() > 0 ? SNDGetSampleFrequency() : 48000;
    for (int v = 0;v < 2;v++) {
        _SetPeriod(v);
        snd.count[v] = snd.period[v];
    }
}

/**
 * @brief      Put a sample in the ring, the DC taken out.
 */
static void _Output(int32_t level) {
    // The output follows the changes in the level, and drifts back to 0.
    int32_t out = level - snd.lastIn + (snd.lastOut * 1021) / 1024;                 // (A high pass at about 22Hz.)
    snd.lastIn = level;snd.lastOut = out;
    // Leave some room at the top.
    out = out * 3 / 4;
    // Keep it in 16 bits.
    if (out > 32767) out = 32767;
    if (out < -32768) out = -32768;
    uint32_t in = __atomic_load_n(&ringIn,__ATOMIC_RELAXED);
    if (in - __atomic_load_n(&ringOut,__ATOMIC_ACQUIRE) >= RING_FULL) return;       // (Too far ahead : drop it.)
    ring[in & (RING_SIZE - 1)] = (int16_t)out;
    __atomic_store_n(&ringIn,in + 1,__ATOMIC_RELEASE);
}

/**
 * @brief      One tick of the oscillators.
 */
static inline void _Tick(void) {
    // Both voices count, whether they are on or not.
    for (int v = 0;v < 2;v++) {
        if (--snd.count[v] <= 0) {
            snd.count[v] = snd.period[v];
            if (!snd.hold[v]) snd.high[v] = !snd.high[v];
            if (v == 1) {
                uint8_t n = snd.noise;
                // The new bit is from four of the old ones.
                snd.noise = (n << 1) | (((n >> 7) ^ (n >> 5) ^ (n >> 4) ^ (n >> 1)) & 1);
            }
        }
    }
    uint8_t c = snd.control;
    bool one,two;
    if (c & 0x80) {                                                                 // D/A : held high
        // The switches still work, so a sample can use one voice or both.
        one = (c & 0x10) != 0;two = (c & 0x20) != 0;
    } else {
        one = (c & 0x10) && snd.high[0];
        // Voice 2 is a square wave, or noise if only bit 6 is set.
        two = ((c & 0x20) && snd.high[1]) || ((c & 0x60) == 0x40 && (snd.noise & 1));
    }
    int volume = c & 0x0F;
    if (volume > 8) volume = 8;
    // Add up the level for this tick. Two voices together are a bit louder than twice one.
    snd.sum += (one && two) ? twoVoices[volume] : ((one || two) ? oneVoice[volume] : 0);
    snd.ticks++;
    snd.fraction += snd.sampleHz;
    // Enough ticks for a sample : it is their average.
    if (snd.fraction >= snd.oscillatorHz) {
        snd.fraction -= snd.oscillatorHz;
        _Output(snd.sum / snd.ticks);
        snd.sum = snd.ticks = 0;
    }
}

/**
 * @brief      Run the sound to this point in the line.
 *
 * @param[in]  tick  Fast cycles into the line
 */
void _TEDSoundTo(int tick) {
    // It has been done that far already.
    if (tick <= snd.done) return;
    snd.spare += tick - snd.done;
    snd.done = tick;
    while (snd.spare >= 8) {
        snd.spare -= 8;
        _Tick();
    }
}

/**
 * @brief      The line is done.
 */
void _TEDSoundEndLine(void) {
    // The rest of the line, then start from the left again.
    _TEDSoundTo(TED_CYCLES_LINE);
    snd.done = 0;
}

/**
 // What came before the write is made with the old values.
 * @brief      $FF0E-$FF12 written (the register is already stored).
 */
void _TEDSoundWrite(uint8_t reg,uint8_t value,int tick) {
    _TEDSoundTo(tick);
    switch (reg) {
        case 0x0E:  case 0x12:
            _SetPeriod(0);
            break;
        case 0x0F:  case 0x10:
            _SetPeriod(1);
            break;
        case 0x11:
            // Holding the outputs resets the noise.
            if ((value & 0x80) && !(snd.control & 0x80)) snd.noise = 0xFF;
            snd.control = value;
            break;
    }
}

/**
 * @brief      The sound for the platform : called from its own task.
 *
 * @param      stereo  Pairs of samples to fill
 * @param[in]  frames  How many pairs
 */
void TEDSoundSource(int16_t *stereo,int frames) {
    // If it runs out, the last sample is held, which is quieter than a drop to 0.
    uint32_t out = __atomic_load_n(&ringOut,__ATOMIC_RELAXED);
    uint32_t in = __atomic_load_n(&ringIn,__ATOMIC_ACQUIRE);
    if (in - out > RING_TARGET + (uint32_t)frames * 2) out = in - RING_TARGET;      // (Too far behind : catch up.)
    for (int i = 0;i < frames;i++) {
        if (out != in) lastPlayed = ring[out++ & (RING_SIZE - 1)];
        stereo[i * 2] = stereo[i * 2 + 1] = lastPlayed;
    }
    __atomic_store_n(&ringOut,out,__ATOMIC_RELEASE);
}
