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

bool pcHeadless = false;
const char *pcStorage = ".";

static bool running = true;
static int exitCode = 0;
static int argumentCount = 0;
static const char **arguments = NULL;
static uint64_t nextFrame = 0;                                                      // When to draw next (ns)

/**
 * @brief      The platform's options, for --help.
 */
static void _Help(void) {
    printf("Platform options :\n");
    printf("  -storage <dir>   the directory that is the SD card (the current one if not given)\n");
    printf("  -headless        no window or sound\n");
    printf("  -control         the serial link on TCP port %d (127.0.0.1)\n",CONTROL_PORT);
    printf("  -help            this, then the application's own\n\n");
}

/**
 * @brief      The program : the options, then the application.
 */
int main(int argc,char *argv[]) {
    static const char *rest[256];
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-storage") == 0 && i + 1 < argc) {
            pcStorage = argv[++i];
        } else if (strcmp(argv[i],"-headless") == 0) {
            pcHeadless = true;
        } else if (strcmp(argv[i],"-control") == 0) {
            if (!_PCListen(CONTROL_PORT)) {
                printf("Can't listen on port %d.\n",CONTROL_PORT);
                return 1;
            }
        } else {
            if (strcmp(argv[i],"--help") == 0 || strcmp(argv[i],"-help") == 0 || strcmp(argv[i],"-h") == 0) _Help();
            if (argumentCount < 256) rest[argumentCount++] = argv[i];
        }
    }
    arguments = rest;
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
    if (now < nextFrame) return;
    nextFrame = (now - nextFrame > 100000000ull) ? now : nextFrame;                 // (Far behind : start again.)
    nextFrame += 1000000000ull / FRAME_RATE;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) running = false;
        _PCInputEvent(&event);
    }
    if (window != NULL) _PCDisplayPresent(window);
}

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
    if (running) exitCode = code;
    running = false;
}

uint32_t SYSClock(void) {
    return (uint32_t)SDL_GetTicks();
}

uint64_t SYSMicroseconds(void) {
    return SDL_GetTicksNS() / 1000;
}

int SYSArgumentCount(void) {
    return argumentCount;
}

const char *SYSArgument(int n) {
    return (n >= 0 && n < argumentCount) ? arguments[n] : NULL;
}

const char *SYSPlatform(void) {
    return "PC";
}

uint32_t SYSFreeMemory(void) {
    return 500000;                                                                  // About the board's, at start.
}

/**
 * @brief      The log going on or off : on the PC it is not on the serial link, so it
 *             stays on.
 */
void _SYSLoggingChanged(bool on) {
}
