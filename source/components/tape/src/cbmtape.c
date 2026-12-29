// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cbmtape.c
//      Purpose :   Reading the blocks that a Commodore's KERNAL puts on tape, straight from the waves in a .tap file, so that
//                  LOAD needn't wait for them.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      There are three lengths of wave : short, medium and long. How long depends on the machine and on the recorder, so they
//      are compared with the short ones of the leader before each block.
//
//          A byte      Long and medium, then its bits, the lowest first, then odd parity.
//          A bit       Short and medium is 0, medium and short is 1.
//          A block     At least 40 short, nine bytes that count down from $89, the data, and all the data's bytes exclusive or'd
//                      together. Then it is all there again, but counting down from $09.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stddef.h>
#include <stdbool.h>
#include "cbmtape.h"

#define LEADER          (40)                                                        // The fewest waves that are one
#define COUNTDOWN       (9)
#define FIRST_COPY      (0x89)
#define SECOND_COPY     (0x09)

enum { SHORT,MEDIUM,LONG,OTHER,ENDED };

static int32_t shortWave;                                                           // In this block

int32_t CBTShortWave(void) { return shortWave; }

static int _Wave(const CBMTAPE *t) {
    const int32_t n = t->next();
    if (n == 0) return ENDED;
    const int64_t percent = (int64_t)n * 100 / shortWave;
    return (percent < t->medium) ? SHORT : (percent < t->longer) ? MEDIUM : (percent < t->longest) ? LONG : OTHER;
}

/**
 * @return     A byte, or -1 if there isn't one next
 */
static int _Byte(const CBMTAPE *t,int first) {
    int value = 0,ones = 0;
    if (first != LONG || _Wave(t) != MEDIUM) return -1;
    for (int i = 0;i < 9;i++) {
        const int a = _Wave(t),b = _Wave(t);
        if (!((a == SHORT && b == MEDIUM) || (a == MEDIUM && b == SHORT))) return -1;
        const int bit = (a == MEDIUM);
        ones += bit;
        if (i < 8) value |= bit << i;
    }
    return (ones & 1) ? value : -1;
}

/**
 * @brief      Read one copy of the next block.
 *
 * @param[out] to    Where to, or NULL to pass over it
 * @param[out] copy  Which : FIRST_COPY or SECOND_COPY, 0 if it isn't one, or -1 at the end of the tape
 *
 * @return     How many bytes, without the check at the end. -1 if they are wrong
 */
static int _Copy(const CBMTAPE *t,uint8_t *to,int most,int *copy) {
    int64_t total = 0;
    int run = 0,kind;
    int32_t n;
    *copy = -1;
    while (true) {                                                                  // The leader, to the first that isn't short
        n = t->next();
        if (n == 0) return -1;
        if (run != 0 && (int64_t)n * run * 5 > total * 4 && (int64_t)n * run * 5 < total * 6) { run++;total += n;continue; }
        if (run >= LEADER) break;
        run = 1;total = n;
    }
    shortWave = (int32_t)(total / run);
    const int64_t percent = (int64_t)n * 100 / shortWave;
    kind = (percent >= t->longer && percent < t->longest) ? LONG : OTHER;
    *copy = 0;
    for (int i = 0;i < COUNTDOWN;i++) {
        const int d = _Byte(t,kind);
        if (i == 0 && (d == FIRST_COPY || d == SECOND_COPY)) *copy = d;
        if (d < 0 || d != *copy - i) { *copy = 0;return -1; }
        kind = _Wave(t);
    }
    int count = 0,check = 0,last = 0;
    for (int d;(d = _Byte(t,kind)) >= 0;kind = _Wave(t)) {                          // (The last is the check, so each is kept back.)
        if (count > 0 && to != NULL) { if (count > most) return -1; to[count - 1] = last; }
        last = d;check ^= d;count++;
    }
    return (count > 1 && check == 0) ? count - 1 : -1;
}

/**
 * @brief      Read the next block, and leave the tape after it. What isn't a block is passed over.
 *
 * @return     How many bytes, 0 at the end of the tape, or -1 if neither copy is right
 */
int CBTReadBlock(const CBMTAPE *t,uint8_t *to,int most) {
    int copy,ignored;
    int count;
    do {
        count = _Copy(t,to,most,&copy);
        if (copy < 0) return 0;
    } while (copy == 0);
    if (copy == SECOND_COPY) return count;
    const long after = t->tell();
    if (count > 0) {                                                                // Pass over the other copy, if it is there
        _Copy(t,NULL,0,&ignored);
        if (ignored != SECOND_COPY) t->seek(after);
        return count;
    }
    count = _Copy(t,to,most,&copy);
    if (copy != SECOND_COPY) { t->seek(after);return -1; }
    return count;
}
