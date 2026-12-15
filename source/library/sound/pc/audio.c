// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      audio.c
//      Purpose :   Sound on the PC : an SDL audio stream, 16 bit stereo at 48kHz
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "platform.h"
#include "platform_pc.h"

#define SAMPLE_RATE     (48000)                                                     // As the board
#define BLOCK           (512)

// SDL calls from a thread of its own.
static volatile SNDSOURCE source = NULL;
static SDL_AudioStream *stream = NULL;

/**
 * @brief      SDL wants more samples (on its audio thread) : from the source, or silence.
 */
static void SDLCALL _More(void *user,SDL_AudioStream *s,int wanted,int total) {
    int16_t block[BLOCK * 2];
    // A frame is a sample for each side, two bytes each.
    int frames = wanted / (2 * sizeof(int16_t));
    // A block at a time, until it has what it asked for.
    while (frames > 0) {
        int count = (frames < BLOCK) ? frames : BLOCK;
        // (Copied, as it may change between the test and the call.)
        SNDSOURCE f = source;
        if (f != NULL) f(block,count); else memset(block,0,count * 2 * sizeof(int16_t));
        SDL_PutAudioStreamData(s,block,count * 2 * sizeof(int16_t));
        frames -= count;
    }
}

/**
 * @brief      Start the sound, silent (not at all if headless : the source is never
 *             called).
 */
void SNDInitialise(void) {
    static bool started = false;
    if (started || pcHeadless) return;
    started = true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        printf("SDL audio : %s\n",SDL_GetError());
        return;
    }
    SDL_AudioSpec spec = { .format = SDL_AUDIO_S16,.channels = 2,.freq = SAMPLE_RATE };
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,_More,NULL);
    if (stream == NULL) {
        printf("No sound : %s\n",SDL_GetError());                                   // Carry on without it.
        return;
    }
    // SDL opens it paused.
    SDL_ResumeAudioStreamDevice(stream);
}

/**
 * @brief      Set where the samples come from.
 *
 * @param[in]  s  Called from SDL's thread for each block ; NULL for silence
 */
void SNDSetSource(SNDSOURCE s) {
    source = s;
}

/**
 * @brief      How fast the samples are played.
 *
 * @return     Samples a second
 */
int SNDSampleRate(void) {
    return SAMPLE_RATE;
}

/**
 * @brief      Set the volume.
 *
 * @param[in]  volume  0 to 100. Anything outside is made the nearest.
 */
void SNDSetVolume(int volume) {
    if (stream != NULL) SDL_SetAudioStreamGain(stream,(volume < 0 ? 0 : volume > 100 ? 100 : volume) / 100.0f);
}
