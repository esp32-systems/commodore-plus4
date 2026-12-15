// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The PC : the program's start, its options, and keeping SDL going
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      main() takes the platform's own options off the command line, and passes the rest
//      to the application (SYSArgument()). SDL's parts are started by the parts that use
//      them : the window by DSPInitialise(), gamepads by INPInitialise(), the sound by
//      SNDInitialise(). SYSUpdate() reads SDL's events, and draws the window 60 times a
//      second.
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"
#include <SDL3/SDL_main.h>

#define FRAME_RATE      (60)                                                        // As the board's HDMI output
#define CONTROL_PORT    (6565)                                                      // -control's TCP port

// -headless and -storage, for the other parts.
bool pcHeadless = false;
const char *pcStorage = ".";

static bool running = true;
static int exitCode = 0;
static int argumentCount = 0;
// What is left of the command line is the application's.
static const char **arguments = NULL;
static uint64_t nextFrame = 0;                                                      // When to draw next (ns)

/**
 * @brief      The platform's options, for --help.
 */
static void _Help(void) {
    printf("Platform options :\n");
    printf("  -storage <dir>   the directory that is the SD card (the current one if not given)\n");
    printf("  -headless        no window or sound\n");
    printf("  -control         let source/scripts/control.py work it, on TCP port %d (127.0.0.1)\n",CONTROL_PORT);
    printf("  -port <n>        the same, on another port\n");
    printf("  -help            this, then the application's own\n\n");
}

/**
 * @brief      The program : the options, then the application.
 */
int main(int argc,char *argv[]) {
    static const char *rest[256];
    // Take out the options that are the platform's.
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-storage") == 0 && i + 1 < argc) {
            pcStorage = argv[++i];
        } else if (strcmp(argv[i],"-headless") == 0) {
            pcHeadless = true;
        } else if (strcmp(argv[i],"-control") == 0 || (strcmp(argv[i],"-port") == 0 && i + 1 < argc)) {
            int port = (argv[i][1] == 'p') ? atoi(argv[++i]) : CONTROL_PORT;
            if (!_PCListen(port)) {
                printf("Can't listen on port %d.\n",port);
                return 1;
            }
        } else {
            // (Not taken out, as the application has help of its own.)
            if (strcmp(argv[i],"--help") == 0 || strcmp(argv[i],"-help") == 0 || strcmp(argv[i],"-h") == 0) _Help();
            if (argumentCount < 256) rest[argumentCount++] = argv[i];
        }
    }
    arguments = rest;
    // Only SDL itself : each part starts what it wants.
    if (!SDL_Init(0)) {
        printf("SDL : %s\n",SDL_GetError());
        return 1;
    }
    AppMain();
    SDL_Quit();
    return exitCode;
}

/**
 * @brief      Keep the platform going : SDL's events, and the window drawn, at most
 *             FRAME_RATE times a second.
 */
void SYSUpdate(void) {
    SDL_Window *window = _PCDisplayWindow();
    uint64_t now = SDL_GetTicksNS();
    // Called far more than 60 times a second, so this is usually all there is to do.
    if (now < nextFrame) return;
    nextFrame = (now - nextFrame > 100000000ull) ? now : nextFrame;                 // (Far behind : start again.)
    nextFrame += 1000000000ull / FRAME_RATE;
    SDL_Event event;
    // The keys go to the input part, even with no window.
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) running = false;
        _PCInputEvent(&event);
    }
    if (window != NULL) _PCDisplayPresent(window);
}

/**
 * @brief      Should the application go on ?
 *
 * @return     false once the window is closed, or SYSExit() has been called
 */
bool SYSRunning(void) {
    return running;
}

/**
 * @brief      End the program : SYSRunning() is false from now on, and the program exits
 *             with this code when the application returns.
 *
 * @param[in]  code  0 for success
 */
void SYSExit(int code) {
    // The first code is the one that counts.
    if (running) exitCode = code;
    running = false;
}

/**
 * @brief      The time.
 *
 * @return     Milliseconds since it started
 */
uint32_t SYSClock(void) {
    return (uint32_t)SDL_GetTicks();
}

/**
 * @brief      The time, for measuring.
 *
 * @return     Microseconds since it started
 */
uint64_t SYSMicroseconds(void) {
    return SDL_GetTicksNS() / 1000;
}

/**
 * @brief      The application's options, after the platform's were taken out.
 *
 * @return     How many
 */
int SYSArgumentCount(void) {
    return argumentCount;
}

/**
 * @brief      One of the application's options.
 *
 * @param[in]  n  Which, from 0
 *
 * @return     It, or NULL if there aren't that many
 */
const char *SYSArgument(int n) {
    return (n >= 0 && n < argumentCount) ? arguments[n] : NULL;
}

/**
 * @brief      Where it is running, for the log.
 *
 * @return     "PC"
 */
const char *SYSPlatform(void) {
    return "PC";
}

/**
 * @brief      Memory left. The PC has plenty, so it says about what the board would.
 *
 * @return     Bytes
 */
uint32_t SYSFreeMemory(void) {
    return 500000;                                                                  // About the board's, at start.
}

/**
 * @brief      The log going on or off : on the PC it is not on the serial link, so it
 *             stays on.
 */
void _SYSLoggingChanged(bool on) {
}
