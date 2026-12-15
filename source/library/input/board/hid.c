// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hid.c
//      Purpose :   USB HID devices on the board : keyboards and gamepads
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      TinyUSB calls these in its own task. Keyboards use the boot protocol (TinyUSB's
//      default), so their reports are 8 bytes. Any other HID interface that describes a
//      gamepad (or is a pad known to need help) becomes a gamepad : its report descriptor
//      is read (gamepad.c in this directory) to find where the D-pad and buttons are.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "input_private.h"
#include "hidpad.h"
#include "tusb.h"

typedef struct _interface {                                                         // A gamepad's interface
    bool        inUse;
    uint8_t     address,instance;
    int         pad;                                                                // Its gamepad number
    HIDPAD      layout;
} INTERFACE;

// Those in use. A device can have more than one interface, so both numbers are needed.
static INTERFACE interfaces[INP_MAX_GAMEPADS];

/**
 * @brief      Start : no gamepads. INPInitialise() calls this so that this file is linked :
 *             TinyUSB has weak versions of the callbacks below, and nothing else would
 *             make the linker take this file from the library, so without it no keyboard
 *             or gamepad report would ever arrive.
 */
void _INPHIDInitialise(void) {
    memset(interfaces,0,sizeof(interfaces));
}

/**
 * @return     The gamepad interface with this address and instance, or NULL.
 */
static INTERFACE *_Find(uint8_t address,uint8_t instance) {
    for (int i = 0;i < INP_MAX_GAMEPADS;i++) {
        INTERFACE *f = &interfaces[i];
        if (f->inUse && f->address == address && f->instance == instance) return f;
    }
    return NULL;
}

/**
 * @brief      A HID interface has been plugged in : if it is a gamepad, give it a number.
 *             Then ask for its reports.
 */
void tuh_hid_mount_cb(uint8_t address,uint8_t instance,uint8_t const *descriptor,uint16_t length) {
    // A keyboard or mouse says so. Anything else says nothing, and has to be looked at.
    if (tuh_hid_interface_protocol(address,instance) == HID_ITF_PROTOCOL_NONE) {
        uint16_t vid,pid;
        tuh_vid_pid_get(address,&vid,&pid);
        INTERFACE *f = NULL;
        for (int i = 0;i < INP_MAX_GAMEPADS && f == NULL;i++) if (!interfaces[i].inUse) f = &interfaces[i];
        // There is room, and it is a gamepad.
        if (f != NULL && HIDPadLayout(vid,pid,descriptor,length,&f->layout)) {
            f->pad = _INPGamepadAttach();
            if (f->pad >= 0) {
                f->inUse = true;f->address = address;f->instance = instance;
                LOG("Gamepad %04x:%04x is pad %d",vid,pid,f->pad);
            }
        }
    }
    tuh_hid_receive_report(address,instance);
}

/**
 * @brief      A HID interface has been unplugged.
 */
void tuh_hid_umount_cb(uint8_t address,uint8_t instance) {
    // Let go of its keys, as nothing else will.
    if (tuh_hid_interface_protocol(address,instance) == HID_ITF_PROTOCOL_KEYBOARD) _INPKeyboardReset();
    INTERFACE *f = _Find(address,instance);
    if (f != NULL) {
        LOG("Gamepad %d unplugged",f->pad);
        _INPGamepadDetach(f->pad);
        f->inUse = false;
    }
}

/**
 * @brief      A report has come from a HID interface. Then ask for the next.
 */
void tuh_hid_report_received_cb(uint8_t address,uint8_t instance,uint8_t const *report,uint16_t length) {
    if (tuh_hid_interface_protocol(address,instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        if (length >= 8) _INPKeyboardReport(report);
    } else {
        INTERFACE *f = _Find(address,instance);
        if (f != NULL) HIDPadDecode(&f->layout,report,length,_INPGamepadState(f->pad));
    }
    // TinyUSB gives one report for each time it's asked.
    tuh_hid_receive_report(address,instance);
}
