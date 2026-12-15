// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c264_cartridge.c
//      Purpose :   Cartridges : .crt files, and raw ROMs
//      Date :      15th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A .crt (VICE's format) has a header, "PLUS4 CARTRIDGE ", then its length at 16 and
//      the cartridge's type at 22 (both high byte first) ; then a CHIP packet for each ROM :
//      "CHIP", the packet's length (4), the chip's type (2), bank (2), address (2) and size
//      (2), and the bytes.
//
//          Type 0      Plain : banks 0 and 1 are cartridges 1 and 2, $8000 the low 16K and
//                      $C000 the high
//          Type 1      Magic Cart : up to 128 banks of 16K at $8000 in cartridge 1, picked by
//                      a write to $FDFE
//
//      Anything else is a raw ROM, as many of the files called .crt are : up to 32K is
//      cartridge 1, low half first ; 128K or more, a Magic Cart. An 8K ROM is there twice in
//      its 16K. A pair of files, "name (Low ROM).crt" and "name (High ROM).crt", are the two
//      halves of one : naming either plugs in both.
//
//      The kernal looks for "CBM" at +7 in each slot when it starts, and runs a cartridge
//      whose number at +6 is 1.
//
// *******************************************************************************************
// *******************************************************************************************

#include <ctype.h>
#include "platform.h"
#include "c264_private.h"

#define SLOT_SIZE       (0x4000)
#define MAX_BANKS       (128)

static uint8_t *memory = NULL;                                                      // The ROMs in it
static char cartridgeName[STG_MAX_PATH] = "";

static uint32_t _Big(const uint8_t *p,int bytes) {                                  // High byte first
    uint32_t v = 0;
    while (bytes-- > 0) v = (v << 8) | *p++;
    return v;
}

/**
 * @brief      Unplug it, without a reset.
 */
static void _Unplug(void) {
    memset(&_mchCartridge,0,sizeof(_mchCartridge));
    free(memory);
    memory = NULL;cartridgeName[0] = '\0';
}

/**
 * @brief      A ROM smaller than its 16K is there as many times as fills it.
 */
static void _Fill(uint8_t *slot,uint32_t size) {
    while (size > 0 && size < SLOT_SIZE) {
        uint32_t n = (size * 2 <= SLOT_SIZE) ? size : SLOT_SIZE - size;
        memcpy(slot + size,slot,n);
        size += n;
    }
}

/**
 * @brief      Take in a .crt's packets.
 *
 * @param[in]  data  The file
 * @param[in]  size  Its size
 *
 * @return     NULL, or what is wrong with it
 */
static const char *_ReadCRT(const uint8_t *data,uint32_t size) {
    uint32_t at = _Big(data + 16,4);
    int type = _Big(data + 22,2);
    if (type > 1) return "that type of cartridge isn't emulated";
    int slots = (type == 0) ? 4 : MAX_BANKS,top = 0;
    memory = malloc(slots * SLOT_SIZE);
    if (memory == NULL) return "no memory";
    memset(memory,0xFF,slots * SLOT_SIZE);
    while (at + 16 <= size && memcmp(data + at,"CHIP",4) == 0) {
        uint32_t length = _Big(data + at + 4,4),bytes = _Big(data + at + 14,2);
        int bank = _Big(data + at + 10,2),address = _Big(data + at + 12,2);
        if (bytes == 0 || bytes > SLOT_SIZE || at + 16 + bytes > size) return "a damaged .crt";
        int slot = (type == 0) ? bank * 2 + (address >= 0xC000 ? 1 : 0) : bank;
        if (slot >= slots) return "a .crt with too many banks";
        memcpy(memory + slot * SLOT_SIZE,data + at + 16,bytes);
        _Fill(memory + slot * SLOT_SIZE,bytes);
        if (type == 0) _mchCartridge.rom[slot] = memory + slot * SLOT_SIZE;
        if (slot >= top) top = slot + 1;
        at += (length >= 16 + bytes) ? length : 16 + bytes;
    }
    if (top == 0) return "a .crt with nothing in it";
    if (type == 1) {
        int banks = 1;
        while (banks < top) banks *= 2;
        _mchCartridge.banks = memory;_mchCartridge.bankCount = banks;
    }
    return NULL;
}

/**
 * @brief      Take in a raw ROM.
 */
static const char *_ReadRaw(const uint8_t *data,uint32_t size) {
    if (size >= 2 && (size & 0x1FFF) == 2) { data += 2;size -= 2; }                // (A load address first.)
    bool magic = size >= 0x20000 && (size & (size - 1)) == 0 && size <= MAX_BANKS * SLOT_SIZE;
    if (size == 0 || (size > 2 * SLOT_SIZE && !magic)) return "not the size of a cartridge";
    memory = malloc(magic ? size : 2 * SLOT_SIZE);
    if (memory == NULL) return "no memory";
    memset(memory,0xFF,magic ? size : 2 * SLOT_SIZE);
    memcpy(memory,data,size);
    if (magic) {
        _mchCartridge.banks = memory;_mchCartridge.bankCount = size / SLOT_SIZE;
        return NULL;
    }
    _mchCartridge.rom[0] = memory;
    if (size > SLOT_SIZE) {
        _mchCartridge.rom[1] = memory + SLOT_SIZE;
        _Fill(memory + SLOT_SIZE,size - SLOT_SIZE);
    } else if ((size & (size - 1)) == 0) {
        _Fill(memory,size);
    }
    return NULL;
}

/**
 * @brief      If the ROM just read is one of a pair of files, read the other.
 *
 * @param[in]  name  The file read, now cartridge 1's low half
 */
static void _ReadPair(const char *name) {
    static const char *half[2] = { "(Low ROM)","(High ROM)" };
    for (int i = 0;i < 2;i++) {
        const char *at = strstr(name,half[i]);
        if (at == NULL) continue;
        char other[STG_MAX_PATH];
        snprintf(other,sizeof(other),"%.*s%s%s",(int)(at - name),name,half[1 - i],at + strlen(half[i]));
        FILE *f = STGOpen(other,"rb");
        if (f == NULL) return;
        uint8_t *second = memory + SLOT_SIZE;
        _Fill(second,fread(second,1,SLOT_SIZE,f));
        fclose(f);
        _mchCartridge.rom[i] = memory;_mchCartridge.rom[1 - i] = second;
        LOG("Cartridge %s",other);
        return;
    }
}

/**
 * @brief      Plug a cartridge in, and power on.
 *
 * @param[in]  name  The file
 *
 * @return     false if it can't be used (the log says why) : the machine goes on as it was,
 *             but with no cartridge
 */
bool MCHInsertCartridge(const char *name) {
    STGENTRY entry;
    FILE *f = STGExists(name,&entry) && !entry.isDirectory ? STGOpen(name,"rb") : NULL;
    const char *problem = NULL;
    if (f == NULL) { LOG("Can't read %s",name);return false; }
    uint8_t *data = (entry.size <= 0x210000) ? malloc(entry.size + 1) : NULL;
    _Unplug();
    if (data == NULL) problem = "too big";
    else if (fread(data,1,entry.size,f) != entry.size) problem = "can't be read";
    else if (entry.size > 64 && memcmp(data,"PLUS4 CARTRIDGE ",16) == 0) problem = _ReadCRT(data,entry.size);
    else {
        problem = _ReadRaw(data,entry.size);
        if (problem == NULL && entry.size <= SLOT_SIZE + 2) _ReadPair(name);
    }
    fclose(f);
    free(data);
    if (problem != NULL) {
        LOG("Cartridge %s : %s",name,problem);
        _Unplug();
        return false;
    }
    snprintf(cartridgeName,sizeof(cartridgeName),"%s",name);
    LOG("Cartridge %s",name);
    MCHReset();
    return true;
}

/**
 * @brief      Unplug the cartridge, if there is one, and power on.
 */
void MCHRemoveCartridge(void) {
    if (cartridgeName[0] == '\0') return;
    _Unplug();
    MCHReset();
}

const char *MCHCartridge(void) {
    return cartridgeName;
}
