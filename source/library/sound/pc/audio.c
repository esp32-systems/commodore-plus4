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

static volatile SNDSOURCE source = NULL;
static SDL_AudioStream *stream = NULL;

/**
 * @brief      SDL wants more samples (on its audio thread) : from the source, or silence.
 */
static void SDLCALL _More(void *user,SDL_AudioStream *s,int wanted,int total) {
    int16_t block[BLOCK * 2];
    int frames = wanted / (2 * sizeof(int16_t));
    while (frames > 0) {
        int count = (frames < BLOCK) ? frames : BLOCK;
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
    SDL_ResumeAudioStreamDevice(stream);
}

void SNDSetSource(SNDSOURCE s) {
    source = s;
}

int SNDSampleRate(void) {
    return SAMPLE_RATE;
}

void SNDSetVolume(int volume) {
    if (stream != NULL) SDL_SetAudioStreamGain(stream,(volume < 0 ? 0 : volume > 100 ? 100 : volume) / 100.0f);
}
