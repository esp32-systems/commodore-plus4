// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      log.c
//      Purpose :   The parts of the system that are the same on the board and the PC
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include "platform.h"
#include "system_private.h"

static bool logging = true;                                                         // SYSLogging()

/**
 * @brief      Write a line to the log, unless it is off.
 *
 * @param[in]  format     As printf()
 * @param[in]  ...        Its values
 */
void SYSLog(const char *format,...) {
    if (!logging) return;
    // (A longer line is cut short.)
    char line[256];
    va_list args;
    va_start(args,format);
    vsnprintf(line,sizeof(line),format,args);
    va_end(args);
    fputs(line,stdout);fputs("\n",stdout);
    fflush(stdout);
}

/**
 * @brief      Turn the log on or off. On the board it shares the USB-C port with the
 *             serial link, so a program using the link turns it off.
 *
 * @param[in]  on    true for on
 */
void SYSLogging(bool on) {
    // The board's part logs as it changes, so the log is on while it does, either way.
    if (on) logging = true;
    _SYSLoggingChanged(on);
    if (!on) logging = false;
}

/**
 * @brief      Something that should never happen has : log it. On the PC the program
 *             then stops ; the board carries on.
 *
 * @param[in]  message  What
 * @param[in]  file     Where : the source file
 * @param[in]  line     and line
 */
void SYSFail(const char *message,const char *file,int line) {
    // This is always said, even with the log off.
    bool was = logging;
    logging = true;
    SYSLog("[ERROR] %s (%s:%d)",message,file,line);
    logging = was;
    #ifdef PLATFORM_PC
    exit(1);
    #endif
}

/**
 * @brief      Wait, keeping the platform going.
 *
 * @param[in]  ms    Milliseconds
 */
void SYSWait(uint32_t ms) {
    uint32_t start = SYSClock();
    while (SYSClock() - start < ms && SYSRunning()) SYSUpdate();
}
