// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      directory.c
//      Purpose :   Storage on the PC : a directory standing in for the SD card
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"
#include "storage_private.h"
#include <sys/stat.h>

/**
 * @brief      Where the top of the "card" is : a directory on the PC.
 *
 * @return     -storage's, or the current one
 */
const char *_STGRoot(void) {
    return pcStorage;
}

/**
 * @return     true if the directory (-storage, or the current one) is there.
 */
bool _STGMount(void) {
    struct stat info;
    return stat(pcStorage,&info) == 0 && S_ISDIR(info.st_mode);
}
