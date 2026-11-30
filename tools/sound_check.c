/* Diamond Rush sound checker: plays each snd.f track through the same
 * dr_audio backend the game uses and shows what the decompiled code says
 * the sound is used for. Mark each one correct/wrong; results are saved to
 * build/sound_check.txt.
 *
 * Keys: Up/Down select, Enter/Space play, S stop, Y mark correct,
 *       N mark wrong, C clear mark, Esc quit.
 */
#include "audio.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct snd_info {
    const char *guess;
    const char *where;
};

static const struct snd_info INFO[DR_SOUND_COUNT] = {
    { "Ice slide / sound toggle in menu",     "i.java 7698, 1810" },
    { "Puzzle solved: camera pans to gate",   "i.java 11662, 12697" },
    { "Death jingle (short)",                 "i.java 7441, 8682, 9005" },
    { "Chest opening",                        "i.java 13936" },
    { "Chest reward (item shown overhead)",   "i.java 8795" },
    { "Player takes damage",                  "i.java 563" },
    { "Hammer smash",                         "i.java 7583" },
    { "Floor switch / button",                "i.java 9261, 9679, 12624" },
    { "Gate closes (camera pan)",             "i.java 8652, 11698" },
    { "Checkpoint reached",                   "i.java 7226, 7920" },
    { "Enemy killed / crushed",               "i.java 7615, 9712, 13161" },
    { "Tile 30 triggered (fuse/explosive?)",  "i.java 7559, 7749, 12511" },
    { "Hookshot (guess)",                     "i.java 13489" },
    { "Water (guess)",                        "i.java 15539" },
    { "Stone / boulder lands",                "i.java 8674, 12524, 14342" },
    { "Level clear",                          "i.java 734" },
    { "World intro: Angkor Wat",              "i.java 1666 (16+world)" },
    { "World intro: Bavaria",                 "i.java 1666 (16+world)" },
    { "World intro: Tibet",                   "i.java 1666 (16+world)" },
    { "Menu / title theme",                   "i.java 7518, 808, 980" },
    { "Game over (long death jingle)",        "no direct C() call found" },
};

static uint8_t *read_all(const char *path, size_t *out)
{
    FILE *f = fopen(path, "rb");
    long n;
    uint8_t *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc(n > 0 ? (size_t)n : 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *out = (size_t)n;
    return b;
}

static void save_results(const char *path, const int *mark)
{
    FILE *f = fopen(path, "w");
    int i;
    if (!f) return;
    for (i = 0; i < DR_SOUND_COUNT; ++i)
        fprintf(f, "%2d %-7s %s\n", i,
                mark[i] > 0 ? "CORRECT" : mark[i] < 0 ? "WRONG" : "-",
                INFO[i].guess);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *snd_path = argc > 1 ? argv[1] : "build/packs/snd.f";
    const char *out_path = argc > 2 ? argv[2] : "build/sound_check.txt";
    size_t snd_size = 0;
    uint8_t *snd = read_all(snd_path, &snd_size);
    static struct dr_audio au;
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_AudioStream *stream = NULL;
    SDL_AudioSpec spec;
    int mark[DR_SOUND_COUNT];
    int sel = 0, playing = -1, running = 1, i;

    memset(mark, 0, sizeof mark);
    if (!snd || !dr_audio_init(&au, snd, snd_size)) {
        fprintf(stderr, "Cannot load %s\n", snd_path);
        return 1;
    }
    dr_audio_set_enabled(&au, 1);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) ||
        !SDL_CreateWindowAndRenderer("Diamond Rush - Sound Check", 720, 480, 0, &win, &ren)) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        return 1;
    }
    spec.format = SDL_AUDIO_S16;
    spec.channels = 1;
    spec.freq = DR_AUDIO_RATE;
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (stream) SDL_ResumeAudioStreamDevice(stream);

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = 0;
            if (e.type != SDL_EVENT_KEY_DOWN) continue;
            switch (e.key.key) {
            case SDLK_ESCAPE: running = 0; break;
            case SDLK_UP:   sel = (sel + DR_SOUND_COUNT - 1) % DR_SOUND_COUNT; break;
            case SDLK_DOWN: sel = (sel + 1) % DR_SOUND_COUNT; break;
            case SDLK_RETURN:
            case SDLK_SPACE:
                dr_audio_stop(&au);
                if (stream) SDL_ClearAudioStream(stream);
                dr_audio_play(&au, sel, SDL_GetTicks());
                playing = sel;
                break;
            case SDLK_S:
                dr_audio_stop(&au);
                if (stream) SDL_ClearAudioStream(stream);
                playing = -1;
                break;
            case SDLK_Y: mark[sel] = 1;  save_results(out_path, mark); sel = (sel + 1) % DR_SOUND_COUNT; break;
            case SDLK_N: mark[sel] = -1; save_results(out_path, mark); sel = (sel + 1) % DR_SOUND_COUNT; break;
            case SDLK_C: mark[sel] = 0;  save_results(out_path, mark); break;
            default: break;
            }
        }

        if (stream) {
            int16_t pcm[1024];
            while (SDL_GetAudioStreamQueued(stream) < 4096) {
                dr_audio_render(&au, pcm, 1024);
                SDL_PutAudioStreamData(stream, pcm, (int)sizeof pcm);
            }
        }
        if (au.current_id < 0) playing = -1;

        SDL_SetRenderDrawColor(ren, 20, 24, 30, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderDrawColor(ren, 230, 200, 80, 255);
        SDL_RenderDebugText(ren, 12, 10, "DIAMOND RUSH SOUND CHECK  (snd.f, 21 tracks)");
        SDL_SetRenderDrawColor(ren, 150, 150, 150, 255);
        SDL_RenderDebugText(ren, 12, 24, "Up/Down select  Enter play  S stop  Y correct  N wrong  C clear  Esc quit");

        for (i = 0; i < DR_SOUND_COUNT; ++i) {
            char line[160];
            float y = 48.0f + (float)i * 18.0f;
            const char *m = mark[i] > 0 ? "[OK] " : mark[i] < 0 ? "[XX] " : "[  ] ";
            if (i == sel) {
                SDL_FRect r = { 6.0f, y - 4.0f, 708.0f, 16.0f };
                SDL_SetRenderDrawColor(ren, 70, 60, 20, 255);
                SDL_RenderFillRect(ren, &r);
            }
            snprintf(line, sizeof line, "%s%2d %s %-38s %s", m, i,
                     i == playing ? ">" : " ", INFO[i].guess, INFO[i].where);
            if (mark[i] > 0)      SDL_SetRenderDrawColor(ren, 110, 220, 110, 255);
            else if (mark[i] < 0) SDL_SetRenderDrawColor(ren, 240, 100, 100, 255);
            else                  SDL_SetRenderDrawColor(ren, 225, 225, 225, 255);
            SDL_RenderDebugText(ren, 12, y, line);
        }
        SDL_SetRenderDrawColor(ren, 150, 150, 150, 255);
        {
            char foot[200];
            snprintf(foot, sizeof foot, "Results saved to %s", out_path);
            SDL_RenderDebugText(ren, 12, 440, foot);
        }
        SDL_RenderPresent(ren);
        SDL_Delay(10);
    }

    save_results(out_path, mark);
    if (stream) SDL_DestroyAudioStream(stream);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    dr_audio_free(&au);
    free(snd);
    return 0;
}
