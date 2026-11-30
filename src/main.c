#include "game.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t key_to_mask(SDL_Keycode key)
{
    switch (key) {
    case SDLK_UP:
    case SDLK_W:        return DR_KEY_UP;
    case SDLK_DOWN:
    case SDLK_S:        return DR_KEY_DOWN;
    case SDLK_LEFT:
    case SDLK_A:        return DR_KEY_LEFT;
    case SDLK_RIGHT:
    case SDLK_D:        return DR_KEY_RIGHT;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
    case SDLK_5:
    case SDLK_KP_5:
    case SDLK_Z:        return DR_KEY_FIRE;
    case SDLK_TAB:      return DR_KEY_LSK;
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:return DR_KEY_RSK;
    case SDLK_R:
    case SDLK_KP_MULTIPLY:
    case SDLK_ASTERISK:
    case SDLK_8:        return DR_KEY_STAR;
    default:            return 0;
    }
}

static uint32_t poll_keyboard_mask(void)
{
    int numkeys = 0;
    const bool *st = SDL_GetKeyboardState(&numkeys);
    uint32_t m = 0;
    if (!st)
        return 0;
    if ((SDL_SCANCODE_UP < numkeys && st[SDL_SCANCODE_UP]) ||
        (SDL_SCANCODE_W < numkeys && st[SDL_SCANCODE_W]))
        m |= DR_KEY_UP;
    if ((SDL_SCANCODE_DOWN < numkeys && st[SDL_SCANCODE_DOWN]) ||
        (SDL_SCANCODE_S < numkeys && st[SDL_SCANCODE_S]))
        m |= DR_KEY_DOWN;
    if ((SDL_SCANCODE_LEFT < numkeys && st[SDL_SCANCODE_LEFT]) ||
        (SDL_SCANCODE_A < numkeys && st[SDL_SCANCODE_A]))
        m |= DR_KEY_LEFT;
    if ((SDL_SCANCODE_RIGHT < numkeys && st[SDL_SCANCODE_RIGHT]) ||
        (SDL_SCANCODE_D < numkeys && st[SDL_SCANCODE_D]))
        m |= DR_KEY_RIGHT;
    if ((SDL_SCANCODE_RETURN < numkeys && st[SDL_SCANCODE_RETURN]) ||
        (SDL_SCANCODE_KP_ENTER < numkeys && st[SDL_SCANCODE_KP_ENTER]) ||
        (SDL_SCANCODE_SPACE < numkeys && st[SDL_SCANCODE_SPACE]) ||
        (SDL_SCANCODE_5 < numkeys && st[SDL_SCANCODE_5]) ||
        (SDL_SCANCODE_KP_5 < numkeys && st[SDL_SCANCODE_KP_5]) ||
        (SDL_SCANCODE_Z < numkeys && st[SDL_SCANCODE_Z]))
        m |= DR_KEY_FIRE;
    if (SDL_SCANCODE_TAB < numkeys && st[SDL_SCANCODE_TAB])
        m |= DR_KEY_LSK;
    if ((SDL_SCANCODE_ESCAPE < numkeys && st[SDL_SCANCODE_ESCAPE]) ||
        (SDL_SCANCODE_BACKSPACE < numkeys && st[SDL_SCANCODE_BACKSPACE]))
        m |= DR_KEY_RSK;
    if ((SDL_SCANCODE_R < numkeys && st[SDL_SCANCODE_R]) ||
        (SDL_SCANCODE_KP_MULTIPLY < numkeys && st[SDL_SCANCODE_KP_MULTIPLY]) ||
        (SDL_SCANCODE_8 < numkeys && st[SDL_SCANCODE_8]))
        m |= DR_KEY_STAR;
    return m;
}

static uint32_t pad_to_mask(Uint8 button)
{
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP:    return DR_KEY_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  return DR_KEY_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  return DR_KEY_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return DR_KEY_RIGHT;
    case SDL_GAMEPAD_BUTTON_SOUTH:      return DR_KEY_FIRE;
    case SDL_GAMEPAD_BUTTON_START:
    case SDL_GAMEPAD_BUTTON_EAST:       return DR_KEY_RSK;
    case SDL_GAMEPAD_BUTTON_BACK:       return DR_KEY_LSK;
    default:                            return 0;
    }
}

static void pump_audio(SDL_AudioStream *stream, struct dr_game *g)
{
    int16_t pcm[1024];
    if (!stream || !g->has_audio)
        return;
    /* Keep ~90ms queued (2048 samples * 2 bytes = 4096 bytes) */
    while (SDL_GetAudioStreamQueued(stream) < 4096) {
        dr_audio_render(&g->audio, pcm, 1024);
        if (!SDL_PutAudioStreamData(stream, pcm, (int)sizeof pcm))
            break;
    }
}

static int save_fb_bmp(const struct dr_fb *fb, const char *path)
{
    SDL_Surface *surf = SDL_CreateSurfaceFrom(
        DR_FB_W, DR_FB_H, SDL_PIXELFORMAT_ARGB8888,
        (void *)fb->pixels, DR_FB_W * (int)sizeof(uint32_t));
    int ok = surf && SDL_SaveBMP(surf, path);
    if (surf) SDL_DestroySurface(surf);
    if (!ok)
        fprintf(stderr, "Cannot save screenshot: %s\n", SDL_GetError());
    return ok;
}

int main(int argc, char **argv)
{
    const char *packs_dir = "build/packs";
    const char *capture = SDL_getenv("DR_CAPTURE_BMP");
    int direct_room = 0, start_world = 0, start_room = 13;
    int once = 0, i;
    struct dr_game *game = NULL;
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *tex = NULL;
    SDL_AudioStream *audio_stream = NULL;
    Uint64 next_tick;
    uint32_t pad_held = 0;
    int ok = 0;

    for (i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--once") == 0) {
            once = 1;
        } else if (strcmp(argv[i], "--room") == 0 && i + 2 < argc) {
            direct_room = 1;
            start_world = atoi(argv[++i]);
            start_room = atoi(argv[++i]);
        } else if (argv[i][0] != '-') {
            packs_dir = argv[i];
        } else {
            fprintf(stderr, "Usage: %s [packs_dir] [--room world room] [--once]\n",
                    argv[0]);
            return 1;
        }
    }

    game = calloc(1, sizeof *game);
    if (game && !dr_game_init(game, packs_dir) && strcmp(packs_dir, "build/packs") == 0) {
        const char *slash = strrchr(argv[0], '/');
        if (slash) {
            static char exe_packs[512];
            size_t dlen = (size_t)(slash - argv[0]);
            if (dlen + 7 < sizeof exe_packs) {
                memcpy(exe_packs, argv[0], dlen);
                memcpy(exe_packs + dlen, "/packs", 7);
                if (dr_game_init(game, exe_packs))
                    packs_dir = exe_packs;
            }
        }
    }
    if (!game || !game->world_data[0]) {
        fprintf(stderr, "Cannot initialize Diamond Rush from '%s'\n", packs_dir);
        free(game);
        return 1;
    }

    if (direct_room) {
        if (!dr_game_load_room(game, start_world, start_room)) {
            fprintf(stderr, "Cannot load world %d room %d\n", start_world, start_room);
            goto done;
        }
        game->state = DR_STATE_PLAYING;
        if (game->has_audio) {
            dr_audio_set_enabled(&game->audio, 1);
            dr_audio_stop(&game->audio);
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | (once ? 0u : SDL_INIT_AUDIO)) ||
        !SDL_CreateWindowAndRenderer("Diamond Rush",
                                     DR_FB_W * 6 / 5, DR_FB_H * 6 / 5,
                                     once ? SDL_WINDOW_HIDDEN : 0,
                                     &window, &renderer)) {
        fprintf(stderr, "SDL init failed: %s\n", SDL_GetError());
        goto done;
    }

    tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                            SDL_TEXTUREACCESS_STREAMING, DR_FB_W, DR_FB_H);
    if (!tex || !SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST)) {
        fprintf(stderr, "Cannot create framebuffer texture: %s\n", SDL_GetError());
        goto done;
    }

    if (!once && game->has_audio) {
        SDL_AudioSpec spec;
        spec.format = SDL_AUDIO_S16;
        spec.channels = 1;
        spec.freq = DR_AUDIO_RATE;
        audio_stream = SDL_OpenAudioDeviceStream(
            SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (audio_stream)
            SDL_ResumeAudioStreamDevice(audio_stream);
    }

    next_tick = SDL_GetTicks() + DR_TICK_MS;
    {
        uint32_t tap_keys = 0;

        for (;;) {
            SDL_Event e;
            Uint64 now;

            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) {
                    game->state = DR_STATE_QUIT;
                    break;
                }
                if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    pad_held = 0;
                    tap_keys = 0;
                } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                    tap_keys |= key_to_mask(e.key.key);
                } else if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                    SDL_OpenGamepad(e.gdevice.which);
                } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
                    SDL_Gamepad *pad = SDL_GetGamepadFromID(e.gdevice.which);
                    if (pad) SDL_CloseGamepad(pad);
                    pad_held = 0;
                } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    uint32_t m = pad_to_mask(e.gbutton.button);
                    pad_held |= m;
                    tap_keys |= m;
                } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
                    pad_held &= ~pad_to_mask(e.gbutton.button);
                }
            }
            if (game->state == DR_STATE_QUIT)
                break;

            now = SDL_GetTicks();
            if (now >= next_tick && now - next_tick > 4 * DR_TICK_MS)
                next_tick = now;

            while (now >= next_tick) {
                uint32_t kb_held = (SDL_GetKeyboardFocus() == window)
                                 ? poll_keyboard_mask() : 0;
                dr_game_set_keys(game, kb_held | pad_held | tap_keys);
                tap_keys = 0;
                dr_game_tick(game, now);
                next_tick += DR_TICK_MS;
                if (game->state == DR_STATE_QUIT)
                    break;
            }
            if (game->state == DR_STATE_QUIT)
                break;

            dr_game_render(game);
            if (once && capture && !save_fb_bmp(&game->fb, capture))
                goto done;

            SDL_UpdateTexture(tex, NULL, game->fb.pixels,
                              DR_FB_W * (int)sizeof(uint32_t));
            SDL_RenderClear(renderer);
            SDL_RenderTexture(renderer, tex, NULL, NULL);
            SDL_RenderPresent(renderer);

            if (once)
                break;

            pump_audio(audio_stream, game);

            now = SDL_GetTicks();
            if (now < next_tick) {
                Uint64 wait = next_tick - now;
                if (wait > 8) wait = 8;
                SDL_Delay((Uint32)wait);
            }
        }
    }

    ok = 1;
done:
    if (audio_stream) SDL_DestroyAudioStream(audio_stream);
    if (tex) SDL_DestroyTexture(tex);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    if (game) {
        dr_game_free(game);
        free(game);
    }
    return !ok;
}
