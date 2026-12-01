#ifndef DR_AUDIO_H
#define DR_AUDIO_H

#include <stddef.h>
#include <stdint.h>

enum { DR_SOUND_COUNT = 21, DR_AUDIO_RATE = 44100 };

struct dr_midi_event {
    uint32_t tick;
    uint8_t status;
    uint8_t d1;
    uint8_t d2;
    uint32_t tempo_us; /* non-zero for Set Tempo meta events */
};

struct dr_midi_track {
    uint16_t ppqn;
    uint32_t end_tick;
    struct dr_midi_event *events;
    size_t count;
};

struct dr_voice {
    int active;
    uint8_t ch;
    uint8_t note;
    uint8_t vel;
    uint8_t prog;
    double phase;
    double freq;
    double env;
    int releasing;
    uint32_t noise;
};

/* 1:1 port of h.class (SoundEngine) + lightweight C99 MIDI synthesizer. */
struct dr_audio {
    struct dr_midi_track tracks[DR_SOUND_COUNT];
    int enabled;           /* h.a (boolean) */
    int current_id;        /* h.a (int), -1 if none */
    int current_prio;      /* h.c (int) */
    uint64_t start_ms;     /* h.a (long) */

    /* Active playback state */
    size_t ev_index;
    double cur_tick;
    double tempo_us;
    uint8_t ch_prog[16];
    uint8_t ch_vol[16];
    struct dr_voice voices[16];

    /* Optional FluidSynth backend (opaque pointers, NULL if using fallback) */
    void *fs_settings;
    void *fs_synth;
    int fs_sfont_id;
};

int dr_audio_priority(int id);
int dr_audio_is_music(int id);

int dr_audio_init(struct dr_audio *au, const uint8_t *snd_pack, size_t snd_size);
void dr_audio_free(struct dr_audio *au);

void dr_audio_set_enabled(struct dr_audio *au, int enabled);
void dr_audio_play(struct dr_audio *au, int id, uint64_t now_ms);
void dr_audio_stop(struct dr_audio *au);
void dr_audio_render(struct dr_audio *au, int16_t *out, size_t frames);

#endif
