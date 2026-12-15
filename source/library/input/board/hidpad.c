// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hidpad.c
//      Purpose :   USB HID gamepads : reading the report descriptor, and decoding reports
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A report descriptor is a list of items : a prefix byte (its size, type and tag) and
//      0, 1, 2 or 4 bytes of data ("Device Class Definition for HID", 6.2.2). Global items
//      (the usage page, logical range, report size and count, report ID) last until they
//      are changed ; local items (usages) apply to the next main item ; main items are the
//      inputs and outputs, and the collections.
//
//      Only inputs inside an application collection that is a joystick, gamepad or multi
//      axis controller are kept, and of those only the ones a D-pad and four buttons need :
//      X and Y (many pads send the D-pad as these), the hat switch, the D-pad usages and
//      buttons 1-16.
//
//      Which buttons are A, B, X and Y depends on the pad : most cheap ones number them
//      1 top, 2 right, 3 bottom, 4 left. Pads that differ are in a table.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "hidpad.h"

#define PAGE_DESKTOP        (0x01)
#define PAGE_BUTTON         (0x09)

static void _OlimexSNES(const uint8_t *report,int length,INPGAMEPAD *pad);

static const struct {                                                               // Pads that need help
    uint16_t vid,pid;
    uint8_t a,b,x,y;                                                                // 0 : the usual
    HIDPADDRIVER driver;
} known[] = {
    { 0x081F,0xE401, 0,0,0,0, _OlimexSNES },                                        // SNES style pad (Olimex)
    { 0x054C,0x05C4, 3,2,4,1, NULL },                                               // DualShock 4
    { 0x054C,0x09CC, 3,2,4,1, NULL },                                               // DualShock 4, second version
    { 0x054C,0x0CE6, 3,2,4,1, NULL },                                               // DualSense
};

// The global items, which can be saved and brought back (push and pop).
typedef struct _globals {
    uint16_t page;
    int32_t minimum,maximum;
    uint32_t maximumUnsigned;                                                       // (Some write 255 as $FF, for 0-255.)
    uint32_t bits,count;
    uint8_t report;
} GLOBALS;

/**
 * @brief      What a usage is, to a gamepad.
 *
 * @param[in]  usage   Page in the top 16 bits, usage in the bottom
 * @param      button  The button's number, for a button
 *
 * @return     HIDPAD_xxx, or -1 if it isn't wanted.
 */
static int _Kind(uint32_t usage,uint8_t *button) {
    uint16_t page = usage >> 16,id = usage & 0xFFFF;
    // From the HID usage tables.
    if (page == PAGE_DESKTOP) {
        if (id == 0x30) return HIDPAD_X;
        if (id == 0x31) return HIDPAD_Y;
        if (id == 0x39) return HIDPAD_HAT;
        if (id == 0x90) return HIDPAD_UP;
        if (id == 0x91) return HIDPAD_DOWN;
        if (id == 0x92) return HIDPAD_RIGHT;
        if (id == 0x93) return HIDPAD_LEFT;
    }
    if (page == PAGE_BUTTON && id >= 1 && id <= 16) {
        *button = id;
        return HIDPAD_BUTTON;
    }
    return -1;
}

/**
 * @brief      Find a gamepad's layout from its report descriptor (and the table).
 *
 * @param[in]  vid         Its vendor
 * @param[in]  pid         and product
 * @param[in]  descriptor  The report descriptor
 * @param[in]  length      Its length
 * @param      pad         The layout found
 *
 * @return     true if it is a gamepad.
 */
bool HIDPadLayout(uint16_t vid,uint16_t pid,const uint8_t *descriptor,int length,HIDPAD *pad) {
    // The place in each report that has been reached.
    static uint16_t bitsSoFar[256];                                                 // In each report
    GLOBALS g = { 0 },pushed[4];
    int depth = 0,padDepth = -1,stack = 0;
    uint32_t usages[16],usageMinimum = 0,usageMaximum = 0;
    int usageCount = 0;
    bool usageRange = false,isPad = false;

    memset(pad,0,sizeof(HIDPAD));
    memset(bitsSoFar,0,sizeof(bitsSoFar));
    // The usual numbers, unless the pad is in the table.
    pad->buttonA = 2;pad->buttonB = 3;pad->buttonX = 1;pad->buttonY = 4;
    for (unsigned i = 0;i < sizeof(known) / sizeof(known[0]);i++) {
        if (known[i].vid == vid && known[i].pid == pid) {
            if (known[i].a != 0) {
                pad->buttonA = known[i].a;pad->buttonB = known[i].b;
                pad->buttonX = known[i].x;pad->buttonY = known[i].y;
            }
            pad->driver = known[i].driver;
        }
    }

    // Go through the items.
    int p = 0;
    while (p < length) {
        uint8_t prefix = descriptor[p++];
        if (prefix == 0xFE) {                                                       // A long item : skipped.
            if (p + 1 >= length) break;
            p += 2 + descriptor[p];
            continue;
        }
        // The size is in the bottom two bits : 0, 1, 2 or 4 bytes.
        int size = (prefix & 3) == 3 ? 4 : (prefix & 3);
        if (p + size > length) break;
        // The data is low byte first. Some items are signed, so have it both ways.
        uint32_t data = 0;
        for (int b = 0;b < size;b++) data |= (uint32_t)descriptor[p + b] << (8 * b);
        int32_t value = (size == 1) ? (int8_t)data : (size == 2) ? (int16_t)data : (int32_t)data;
        p += size;
        int type = (prefix >> 2) & 3,tag = prefix >> 4;
        uint32_t usage = (size == 4) ? data : ((uint32_t)g.page << 16) | data;      // With its page, unless it has one.

        if (type == 1) {                                                            // Global
            if (tag == 0) g.page = data;
            if (tag == 1) g.minimum = value;
            if (tag == 2) { g.maximum = value;g.maximumUnsigned = data; }
            if (tag == 7) g.bits = data;
            if (tag == 8) { g.report = data;pad->hasIds = true; }
            if (tag == 9) g.count = data;
            if (tag == 10 && stack < 4) pushed[stack++] = g;
            if (tag == 11 && stack > 0) g = pushed[--stack];
        } else if (type == 2) {                                                     // Local
            if (tag == 0 && usageCount < 16) usages[usageCount++] = usage;
            if (tag == 1) { usageMinimum = usage;usageRange = true; }
            if (tag == 2) { usageMaximum = usage;usageRange = true; }
        } else if (type == 0) {                                                     // Main
            if (tag == 10) {                                                        // Collection
                depth++;
                // What the collection is for : a joystick ($10004), a gamepad ($10005) or a multi
                // axis controller ($10008).
                uint32_t what = (usageCount > 0) ? usages[0] : 0;
                if (data == 1 && padDepth < 0 && (what == 0x10004 || what == 0x10005 || what == 0x10008)) {
                    padDepth = depth;isPad = true;
                }
            } else if (tag == 12) {                                                 // End collection
                if (depth == padDepth) padDepth = -1;
                if (depth > 0) depth--;
            } else if (tag == 8) {                                                  // Input
                int32_t maximum = (g.minimum >= 0 && g.maximum < g.minimum) ? (int32_t)g.maximumUnsigned : g.maximum;
                bool variable = (data & 3) == 2;                                    // Data, and a variable
                // Each of the values this input has.
                for (uint32_t n = 0;n < g.count;n++) {
                    // Its usage is from the list (the last one goes on for the rest), or the range.
                    uint32_t u = 0;
                    if (usageCount > 0) u = usages[(n < (uint32_t)usageCount) ? n : (uint32_t)usageCount - 1];
                    else if (usageRange) u = (usageMinimum + n > usageMaximum) ? usageMaximum : usageMinimum + n;
                    uint8_t button = 0;
                    int kind = _Kind(u,&button);
                    if (padDepth >= 0 && variable && kind >= 0 && g.bits >= 1 && g.bits <= 32 &&
                                                            pad->count < HIDPAD_MAX_FIELDS) {
                        HIDFIELD *f = &pad->field[pad->count++];
                        f->report = g.report;f->kind = kind;f->button = button;
                        f->bits = g.bits;f->offset = bitsSoFar[g.report];
                        f->minimum = g.minimum;f->maximum = maximum;
                    }
                    // Wanted or not, it takes up room in the report.
                    bitsSoFar[g.report] += g.bits;
                }
            }
            usageCount = 0;usageRange = false;                                      // Locals end at a main item.
        }
    }
    return pad->driver != NULL || (isPad && pad->count > 0);
}

/**
 * @brief      An axis's value as -1, 0 or +1 : the bottom and top thirds of its range.
 */
static int _Axis(int32_t value,const HIDFIELD *f) {
    // So a stick that isn't quite centred is taken as centred.
    int32_t third = (f->maximum - f->minimum) / 3;
    if (third <= 0) return 0;
    if (value < f->minimum + third) return -1;
    if (value > f->maximum - third) return 1;
    return 0;
}

/**
 * @brief      Decode a report into a gamepad's state.
 *
 * @param      layout  The pad's layout
 * @param[in]  report  The report
 * @param[in]  length  Its length
 * @param      pad     Its state
 */
void HIDPadDecode(HIDPAD *layout,const uint8_t *report,int length,INPGAMEPAD *pad) {
    // A pad that needs its own code has it.
    if (layout->driver != NULL) {
        layout->driver(report,length,pad);
        return;
    }
    uint8_t id = 0;
    if (layout->hasIds) {
        if (length < 1) return;
        id = *report++;length--;
    }
    bool any = false;
    int axisX = 0,axisY = 0,hatX = 0,hatY = 0,dpadX = 0,dpadY = 0;
    uint32_t buttons = 0;
    for (int i = 0;i < layout->count;i++) {
        const HIDFIELD *f = &layout->field[i];
        // (Not in this report, or past its end.)
        if (f->report != id || f->offset + f->bits > length * 8) continue;
        // Put the value together, a bit at a time, the lowest first.
        uint32_t raw = 0;
        for (int b = 0;b < f->bits;b++) {
            int bit = f->offset + b;
            if (report[bit >> 3] & (1 << (bit & 7))) raw |= 1u << b;
        }
        // Make a negative one negative in 32 bits.
        if (f->minimum < 0 && f->bits < 32 && (raw >> (f->bits - 1)) & 1) raw |= ~0u << f->bits;
        int32_t value = (int32_t)raw;
        any = true;
        switch (f->kind) {
            case HIDPAD_X:      if (_Axis(value,f) != 0) axisX = _Axis(value,f);break;
            case HIDPAD_Y:      if (_Axis(value,f) != 0) axisY = _Axis(value,f);break;
            case HIDPAD_HAT: {                                                      // 4 or 8 ways, clockwise from up ;
                int32_t ways = f->maximum - f->minimum + 1;                         // out of range is centred.
                if (value >= f->minimum && value <= f->maximum && (ways == 4 || ways == 8)) {
                    static const int8_t x[8] = { 0,1,1,1,0,-1,-1,-1 },y[8] = { -1,-1,0,1,1,1,0,-1 };
                    int direction = (value - f->minimum) * (8 / ways);
                    hatX = x[direction];hatY = y[direction];
                }
                break;
            }
            case HIDPAD_UP:     if (value) dpadY = -1;break;
            case HIDPAD_DOWN:   if (value) dpadY = 1;break;
            case HIDPAD_LEFT:   if (value) dpadX = -1;break;
            case HIDPAD_RIGHT:  if (value) dpadX = 1;break;
            case HIDPAD_BUTTON: if (value) buttons |= 1u << (f->button - 1);break;
        }
    }
    if (!any) return;                                                               // Another of its reports.
    // The hat is used if it is pressed, then the D-pad, then the stick.
    pad->dx = hatX ? hatX : dpadX ? dpadX : axisX;
    pad->dy = hatY ? hatY : dpadY ? dpadY : axisY;
    // The pad's button numbers, as A, B, X and Y.
    pad->buttons = (((buttons >> (layout->buttonA - 1)) & 1) ? INP_BUTTON_A : 0) |
                   (((buttons >> (layout->buttonB - 1)) & 1) ? INP_BUTTON_B : 0) |
                   (((buttons >> (layout->buttonX - 1)) & 1) ? INP_BUTTON_X : 0) |
                   (((buttons >> (layout->buttonY - 1)) & 1) ? INP_BUTTON_Y : 0);
}

/**
 * @brief      The SNES style pad Olimex sell (081F:E401), whose descriptor doesn't say
 *             where its D-pad is. Byte 0 is X and byte 1 Y ($00, $7F centred, $FF) ;
 *             byte 5 has the buttons : X bit 4, A bit 5, B bit 6, Y bit 7.
 */
static void _OlimexSNES(const uint8_t *report,int length,INPGAMEPAD *pad) {
    if (length < 6) return;
    pad->dx = (report[0] == 0x7F) ? 0 : (report[0] < 0x7F ? -1 : 1);
    pad->dy = (report[1] == 0x7F) ? 0 : (report[1] < 0x7F ? -1 : 1);
    pad->buttons = ((report[5] & 0x20) ? INP_BUTTON_A : 0) | ((report[5] & 0x40) ? INP_BUTTON_B : 0) |
                   ((report[5] & 0x10) ? INP_BUTTON_X : 0) | ((report[5] & 0x80) ? INP_BUTTON_Y : 0);
}
