#include "audio.h"
#include "pack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DR_USE_FLUIDSYNTH
#include <fluidsynth.h>
#endif

/* Exact priority table from h.a(I)I */
int dr_audio_priority(int id)
{
    switch (id) {
    case 1: case 2: case 4:
    case 15: case 16: case 17: case 18: case 19: case 20:
        return 30;
    case 3: case 7: case 8: case 9: case 11: case 12: case 13:
        return 20;
    case 0: case 5: case 6: case 10: case 14:
        return 10;
    default:
        return 0;
    }
}

/* Exact music/interrupt classification from h.a(I)Z */
int dr_audio_is_music(int id)
{
    switch (id) {
    case 0: case 5: case 6: case 7: case 8:
    case 10: case 11: case 12: case 13: case 14:
        return 0;
    default:
        return 1;
    }
}

static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint16_t rd_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int parse_midi(struct dr_midi_track *tr, const uint8_t *data, size_t size)
{
    size_t pos = 0, trk_end, cap = 64;
    uint32_t trk_len, tick = 0;
    uint8_t running = 0;
    memset(tr, 0, sizeof *tr);
    if (size < 22 || memcmp(data, "MThd", 4) != 0)
        return 0;
    tr->ppqn = rd_be16(data + 12);
    if (tr->ppqn == 0) tr->ppqn = 96;
    pos = 8 + rd_be32(data + 4);
    if (pos + 8 > size || memcmp(data + pos, "MTrk", 4) != 0)
        return 0;
    trk_len = rd_be32(data + pos + 4);
    pos += 8;
    trk_end = pos + trk_len;
    if (trk_end > size) trk_end = size;

    tr->events = malloc(cap * sizeof *tr->events);
    if (!tr->events) return 0;

    while (pos < trk_end) {
        uint32_t delta = 0;
        uint8_t status;
        while (pos < trk_end) {
            uint8_t b = data[pos++];
            delta = (delta << 7) | (b & 0x7Fu);
            if (!(b & 0x80u)) break;
        }
        tick += delta;
        if (pos >= trk_end) break;

        if (data[pos] & 0x80u) {
            status = data[pos++];
            if (status < 0xF0u) running = status;
        } else {
            status = running;
        }

        if (status == 0xFFu) {
            uint8_t type;
            uint32_t mlen = 0;
            if (pos >= trk_end) break;
            type = data[pos++];
            while (pos < trk_end) {
                uint8_t b = data[pos++];
                mlen = (mlen << 7) | (b & 0x7Fu);
                if (!(b & 0x80u)) break;
            }
            if (type == 0x51u && mlen == 3 && pos + 3 <= trk_end) {
                struct dr_midi_event ev = {0};
                ev.tick = tick;
                ev.status = 0xFFu;
                ev.tempo_us = ((uint32_t)data[pos] << 16) |
                              ((uint32_t)data[pos + 1] << 8) | data[pos + 2];
                if (tr->count == cap) {
                    struct dr_midi_event *nb = realloc(tr->events, (cap *= 2) * sizeof *nb);
                    if (!nb) { free(tr->events); tr->events = NULL; return 0; }
                    tr->events = nb;
                }
                tr->events[tr->count++] = ev;
            }
            pos += mlen;
        } else if (status == 0xF0u || status == 0xF7u) {
            uint32_t slen = 0;
            while (pos < trk_end) {
                uint8_t b = data[pos++];
                slen = (slen << 7) | (b & 0x7Fu);
                if (!(b & 0x80u)) break;
            }
            pos += slen;
        } else {
            uint8_t cmd = status & 0xF0u;
            uint8_t d1 = pos < trk_end ? data[pos++] : 0;
            uint8_t d2 = (cmd != 0xC0u && cmd != 0xD0u && pos < trk_end) ? data[pos++] : 0;
            if (cmd == 0x80u || cmd == 0x90u || cmd == 0xB0u || cmd == 0xC0u || cmd == 0xE0u) {
                struct dr_midi_event ev = {0};
                ev.tick = tick;
                ev.status = status;
                ev.d1 = d1;
                ev.d2 = d2;
                if (tr->count == cap) {
                    struct dr_midi_event *nb = realloc(tr->events, (cap *= 2) * sizeof *nb);
                    if (!nb) { free(tr->events); tr->events = NULL; return 0; }
                    tr->events = nb;
                }
                tr->events[tr->count++] = ev;
            }
        }
    }
    tr->end_tick = tick > 0 ? tick : 1u;
    return 1;
}

int dr_audio_init(struct dr_audio *au, const uint8_t *snd_pack, size_t snd_size)
{
    struct dr_pack pk;
    size_t i;
    memset(au, 0, sizeof *au);
    au->enabled = 1;
    au->current_id = -1;
    au->tempo_us = 500000.0;
    for (i = 0; i < 16; ++i) au->ch_vol[i] = 100;
    if (!snd_pack || !snd_size)
        return 1;
    if (!dr_pack_open(&pk, snd_pack, snd_size) || pk.count != DR_SOUND_COUNT)
        return 0;
    for (i = 0; i < DR_SOUND_COUNT; ++i) {
        const uint8_t *entry = NULL;
        size_t entry_size = 0;
        if (!dr_pack_entry(&pk, i, &entry, &entry_size) ||
            !parse_midi(&au->tracks[i], entry, entry_size)) {
            dr_audio_free(au);
            return 0;
        }
    }
#ifdef DR_USE_FLUIDSYNTH
    {
        const char *env_sf = getenv("DR_SOUNDFONT");
        const char *home = getenv("HOME");
        char home_sf[512];
        const char *candidates[5];
        int ci, ncand = 0;
        fluid_settings_t *st = new_fluid_settings();
        if (st) {
            fluid_synth_t *sy;
            fluid_settings_setnum(st, "synth.sample-rate", (double)DR_AUDIO_RATE);
            fluid_settings_setnum(st, "synth.gain", 0.75);
            sy = new_fluid_synth(st);
            if (sy) {
                int sfont_id = FLUID_FAILED;
                if (env_sf && env_sf[0])
                    candidates[ncand++] = env_sf;
                if (home && home[0]) {
                    snprintf(home_sf, sizeof home_sf, "%s/.gervill/soundbank-emg.sf2", home);
                    candidates[ncand++] = home_sf;
                }
                candidates[ncand++] = "/usr/share/soundfonts/FluidR3_GM.sf2";
                candidates[ncand++] = "/usr/share/soundfonts/default.sf2";
                for (ci = 0; ci < ncand; ++ci) {
                    FILE *probe = fopen(candidates[ci], "rb");
                    if (!probe) continue;
                    fclose(probe);
                    sfont_id = fluid_synth_sfload(sy, candidates[ci], 1);
                    if (sfont_id != FLUID_FAILED) break;
                }
                if (sfont_id != FLUID_FAILED) {
                    au->fs_settings = st;
                    au->fs_synth = sy;
                    au->fs_sfont_id = sfont_id;
                } else {
                    delete_fluid_synth(sy);
                    delete_fluid_settings(st);
                }
            } else {
                delete_fluid_settings(st);
            }
        }
    }
#endif
    return 1;
}

void dr_audio_free(struct dr_audio *au)
{
    int i;
    if (!au) return;
#ifdef DR_USE_FLUIDSYNTH
    if (au->fs_synth)
        delete_fluid_synth((fluid_synth_t *)au->fs_synth);
    if (au->fs_settings)
        delete_fluid_settings((fluid_settings_t *)au->fs_settings);
#endif
    for (i = 0; i < DR_SOUND_COUNT; ++i)
        free(au->tracks[i].events);
    memset(au, 0, sizeof *au);
    au->current_id = -1;
}

void dr_audio_set_enabled(struct dr_audio *au, int enabled)
{
    au->enabled = enabled ? 1 : 0;
    if (!au->enabled)
        dr_audio_stop(au);
}

void dr_audio_stop(struct dr_audio *au)
{
    au->current_id = -1;
    au->current_prio = 0;
    memset(au->voices, 0, sizeof au->voices);
#ifdef DR_USE_FLUIDSYNTH
    if (au->fs_synth) {
        int ch;
        for (ch = 0; ch < 16; ++ch) {
            fluid_synth_all_notes_off((fluid_synth_t *)au->fs_synth, ch);
            fluid_synth_all_sounds_off((fluid_synth_t *)au->fs_synth, ch);
        }
    }
#endif
}

/* Exact priority & 50ms re-trigger logic from h.b(I)V */
void dr_audio_play(struct dr_audio *au, int id, uint64_t now_ms)
{
    int prio, i;
    if (!au->enabled || id < 0 || id >= DR_SOUND_COUNT)
        return;
    prio = dr_audio_priority(id);
    if (au->current_id != -1) {
        if (au->current_prio < prio ||
            (au->current_prio == prio &&
             (now_ms >= au->start_ms ? now_ms - au->start_ms : au->start_ms - now_ms) > 50)) {
            dr_audio_stop(au);
        } else {
            return;
        }
    } else {
        au->current_prio = 0;
    }
    if (prio < au->current_prio)
        return;
    au->current_id = id;
    au->current_prio = prio;
    au->start_ms = now_ms;
    au->ev_index = 0;
    au->cur_tick = 0.0;
    au->tempo_us = 500000.0;
    memset(au->voices, 0, sizeof au->voices);
    for (i = 0; i < 16; ++i) {
        au->ch_prog[i] = 0;
        au->ch_vol[i] = 100;
    }
#ifdef DR_USE_FLUIDSYNTH
    if (au->fs_synth)
        fluid_synth_system_reset((fluid_synth_t *)au->fs_synth);
#endif
}

static void note_on(struct dr_audio *au, uint8_t ch, uint8_t note, uint8_t vel)
{
    int i, slot = 0;
    double min_env = 2.0;
    for (i = 0; i < 16; ++i) {
        if (!au->voices[i].active) { slot = i; break; }
        if (au->voices[i].env < min_env) { min_env = au->voices[i].env; slot = i; }
    }
    au->voices[slot].active = 1;
    au->voices[slot].ch = ch;
    au->voices[slot].note = note;
    au->voices[slot].vel = vel;
    au->voices[slot].prog = au->ch_prog[ch];
    au->voices[slot].phase = 0.0;
    au->voices[slot].freq = 440.0 * pow(2.0, ((int)note - 69) / 12.0);
    au->voices[slot].env = 1.0;
    au->voices[slot].releasing = 0;
    au->voices[slot].noise = 0x12345678u ^ ((uint32_t)note * 2654435761u);
}

static void note_off(struct dr_audio *au, uint8_t ch, uint8_t note)
{
    int i;
    for (i = 0; i < 16; ++i)
        if (au->voices[i].active && au->voices[i].ch == ch && au->voices[i].note == note)
            au->voices[i].releasing = 1;
}

void dr_audio_render(struct dr_audio *au, int16_t *out, size_t frames)
{
    size_t f;
    if (!au->enabled) {
        memset(out, 0, frames * sizeof(int16_t));
        return;
    }
#ifdef DR_USE_FLUIDSYNTH
    if (au->fs_synth) {
        fluid_synth_t *sy = (fluid_synth_t *)au->fs_synth;
        size_t pos = 0;
        if (au->current_id < 0 && fluid_synth_get_active_voice_count(sy) == 0) {
            memset(out, 0, frames * sizeof(int16_t));
            return;
        }
        while (pos < frames) {
            size_t chunk = frames - pos;
            int16_t lbuf[64], rbuf[64];
            size_t k;
            if (chunk > 64) chunk = 64;

            if (au->current_id >= 0 && au->tracks[au->current_id].events) {
                const struct dr_midi_track *tr = &au->tracks[au->current_id];
                double ticks_per_sample = ((double)tr->ppqn * 1000000.0) /
                                          (au->tempo_us * (double)DR_AUDIO_RATE);

                while (au->ev_index < tr->count &&
                       (double)tr->events[au->ev_index].tick <= au->cur_tick) {
                    const struct dr_midi_event *ev = &tr->events[au->ev_index++];
                    uint8_t cmd = ev->status & 0xF0u;
                    uint8_t ch = ev->status & 0x0Fu;
                    if (ev->status == 0xFFu && ev->tempo_us > 0) {
                        au->tempo_us = (double)ev->tempo_us;
                    } else if (cmd == 0x90u && ev->d2 > 0) {
                        fluid_synth_noteon(sy, ch, ev->d1, ev->d2);
                    } else if (cmd == 0x80u || (cmd == 0x90u && ev->d2 == 0)) {
                        fluid_synth_noteoff(sy, ch, ev->d1);
                    } else if (cmd == 0xC0u) {
                        fluid_synth_program_change(sy, ch, ev->d1);
                    } else if (cmd == 0xB0u) {
                        fluid_synth_cc(sy, ch, ev->d1, ev->d2);
                    } else if (cmd == 0xE0u) {
                        fluid_synth_pitch_bend(sy, ch, ((int)ev->d2 << 7) | (int)ev->d1);
                    }
                }
                au->cur_tick += ticks_per_sample * (double)chunk;

                /* Match h.java playerUpdate(END_OF_MEDIA) at exact MIDI end_tick so
                 * SoundFont release/reverb tails never block subsequent SFX! */
                if (au->ev_index >= tr->count && au->cur_tick >= (double)tr->end_tick) {
                    if (au->current_id == 19) {
                        au->ev_index = 0;
                        au->cur_tick = 0.0;
                    } else {
                        au->current_id = -1;
                        au->current_prio = 0;
                    }
                }
            }

            fluid_synth_write_s16(sy, (int)chunk, lbuf, 0, 1, rbuf, 0, 1);
            for (k = 0; k < chunk; ++k)
                out[pos + k] = (int16_t)(((int)lbuf[k] + (int)rbuf[k]) >> 1);
            pos += chunk;
        }
        return;
    }
#endif
    if (au->current_id < 0 || !au->tracks[au->current_id].events) {
        memset(out, 0, frames * sizeof(int16_t));
        return;
    }
    for (f = 0; f < frames; ++f) {
        const struct dr_midi_track *tr = &au->tracks[au->current_id];
        double ticks_per_sample = ((double)tr->ppqn * 1000000.0) /
                                  (au->tempo_us * (double)DR_AUDIO_RATE);
        double mix = 0.0;
        int i, any_voice = 0;

        while (au->ev_index < tr->count &&
               (double)tr->events[au->ev_index].tick <= au->cur_tick) {
            const struct dr_midi_event *ev = &tr->events[au->ev_index++];
            uint8_t cmd = ev->status & 0xF0u;
            uint8_t ch = ev->status & 0x0Fu;
            if (ev->status == 0xFFu && ev->tempo_us > 0) {
                au->tempo_us = (double)ev->tempo_us;
            } else if (cmd == 0x90u && ev->d2 > 0) {
                note_on(au, ch, ev->d1, ev->d2);
            } else if (cmd == 0x80u || (cmd == 0x90u && ev->d2 == 0)) {
                note_off(au, ch, ev->d1);
            } else if (cmd == 0xC0u) {
                au->ch_prog[ch] = ev->d1;
            } else if (cmd == 0xB0u && ev->d1 == 7) {
                au->ch_vol[ch] = ev->d2;
            }
        }
        au->cur_tick += ticks_per_sample;

        for (i = 0; i < 16; ++i) {
            struct dr_voice *v = &au->voices[i];
            double sample = 0.0, amp;
            if (!v->active) continue;
            any_voice = 1;
            if (v->ch == 9) {
                /* Percussion channel: short decaying noise / pitch kick */
                v->noise = v->noise * 1664525u + 1013904223u;
                sample = ((double)(int32_t)v->noise / 2147483648.0) * 0.6;
                v->env *= 0.9985;
            } else {
                double p = v->phase;
                if (v->prog >= 32 && v->prog < 40) {
                    /* Bass: triangle */
                    sample = 4.0 * fabs(p - 0.5) - 1.0;
                } else if (v->prog >= 40 && v->prog < 80) {
                    /* Strings/woodwind/brass: soft sawtooth */
                    sample = (2.0 * p - 1.0) * 0.7;
                } else {
                    /* Piano/bell/lead: pulse + fundamental */
                    sample = (p < 0.35 ? 0.55 : -0.55) + 0.45 * sin(6.2831853 * p);
                }
                v->phase += v->freq / (double)DR_AUDIO_RATE;
                if (v->phase >= 1.0) v->phase -= 1.0;
                v->env *= v->releasing ? 0.996 : 0.99992;
            }
            if (v->env < 0.002) {
                v->active = 0;
                continue;
            }
            amp = ((double)v->vel / 127.0) * ((double)au->ch_vol[v->ch] / 127.0) * v->env;
            mix += sample * amp * 0.22;
        }

        if (au->ev_index >= tr->count &&
            (au->cur_tick >= (double)tr->end_tick || !any_voice)) {
            if (au->current_id == 19) { /* only the menu theme repeats; h.java stops on endOfMedia */
                /* Loop background music tracks */
                au->ev_index = 0;
                au->cur_tick = 0.0;
            } else {
                dr_audio_stop(au);
                memset(out + f, 0, (frames - f) * sizeof(int16_t));
                return;
            }
        }
        if (mix > 1.0) mix = 1.0;
        if (mix < -1.0) mix = -1.0;
        out[f] = (int16_t)(mix * 30000.0);
    }
}
