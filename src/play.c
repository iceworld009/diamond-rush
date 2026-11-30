#include "demo.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static int reset(struct demo *game, const struct dr_room *room,
                 Uint64 *next_tick, Uint64 tick_ms)
{
    if (room) {
        if (!demo_angkor(game, room))
            return 0;
    } else {
        demo_reset(game);
    }
    *next_tick = SDL_GetTicks() + tick_ms;
    return 1;
}

static void draw_tile(SDL_Renderer *renderer, SDL_Texture *atlas, unsigned id,
                      int x, int y)
{
    SDL_FRect source = {id % 16 * 24, id / 16 * 24, 24, 24};
    SDL_FRect dest = {x, y, 24, 24};
    SDL_RenderTexture(renderer, atlas, &source, &dest);
}

static int save_frame(SDL_Renderer *renderer, const char *path)
{
    SDL_Surface *frame = SDL_RenderReadPixels(renderer, NULL);
    int saved = frame && SDL_SaveBMP(frame, path);
    SDL_DestroySurface(frame);
    if (!saved)
        fprintf(stderr, "Cannot save screenshot: %s\n", SDL_GetError());
    return saved;
}

static void draw_levels(SDL_Renderer *renderer, size_t choice, size_t count)
{
    size_t i;
    SDL_SetRenderDrawColor(renderer, 14, 31, 40, 255);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer, 249, 218, 117, 255);
    SDL_RenderDebugText(renderer, 16, 12, "ANGKOR ROOM SELECT");
    for (i = 0; i < count; ++i) {
        char label[40];
        int y = 33 + (int)i * 17;
        if (i == choice) {
            SDL_FRect highlight = {8, y - 3, 224, 15};
            SDL_SetRenderDrawColor(renderer, 166, 111, 20, 255);
            SDL_RenderFillRect(renderer, &highlight);
        }
        SDL_SetRenderDrawColor(renderer, 255, 248, 211, 255);
        if (i == 0)
            SDL_RenderDebugText(renderer, 16, y, "Opening room");
        else {
            snprintf(label, sizeof label, "Room %u", (unsigned)i);
            SDL_RenderDebugText(renderer, 16, y, label);
        }
    }
    SDL_RenderDebugText(renderer, 16, 302, "Enter: play  Esc: back");
}

static void draw(SDL_Renderer *r, const struct demo *g,
                 const struct dr_room *room, SDL_Texture *atlas,
                 Uint64 tick, Uint64 moved, int facing_left, int fall_offset)
{
    int width = room ? 10 : DEMO_VIEW_W, height = room ? 10 : DEMO_VIEW_H;
    int cell = room ? 24 : 32, y_origin = room ? 40 : 0;
    int x, y, left = g->x - width / 2, top = g->y - height / 2;
    if (left > g->width - width) left = g->width - width;
    if (top > g->height - height) top = g->height - height;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    SDL_SetRenderDrawColor(r, 16, 27, 24, 255);
    SDL_RenderClear(r);
    if (atlas) {
        static const int hud_y[] = {0, 24, 272, 296};
        SDL_Rect viewport = {0, 40, 240, 240};
        for (y = 0; y < 4; ++y)
            for (x = 0; x < 10; ++x)
                draw_tile(r, atlas, 128 + y * 10 + x, x * 24, hud_y[y]);
        SDL_SetRenderClipRect(r, &viewport);
    }
    for (y = 0; y < height; ++y) {
        for (x = 0; x < width; ++x) {
            int gx = x + left, gy = y + top;
            char kind = g->cells[gy][gx];
            SDL_FRect rect = {(float)(x * cell + 2),
                              (float)(y * cell + y_origin + 2),
                              (float)(cell - 4), (float)(cell - 4)};
            if (atlas && kind != '#') {
                uint8_t obj = room->objects[gy * room->width + gx];
                draw_tile(r, atlas, 255, x * cell, y * cell + y_origin);
                if (obj == 4)
                    draw_tile(r, atlas, 184, x * cell, y * cell + y_origin);
                switch (kind) {
                case 'O':
                    if (!g->falling[gy][gx])
                        draw_tile(r, atlas, 0, x * cell, y * cell + y_origin);
                    break;
                case '$': draw_tile(r, atlas, 1, x * cell, y * cell + y_origin); break;
                case 'E': draw_tile(r, atlas, g->gems ? 6 : 7, x * cell,
                                    y * cell + y_origin); break;
                case 'L': draw_tile(r, atlas, 10, x * cell, y * cell + y_origin); break;
                default: break;
                }
                if (room->width == 68 && room->height == 11 &&
                    room->tiles[4 * room->width + 5] == 79 && gx == 3 && gy == 4)
                    draw_tile(r, atlas, 186, x * cell, y * cell + y_origin);
                continue;
            }
            switch (kind) {
            case '#': SDL_SetRenderDrawColor(r, 74, 99, 67, 255); break;
            case 'O': SDL_SetRenderDrawColor(r, 148, 158, 172, 255); break;
            case '$': SDL_SetRenderDrawColor(r, 207, 93, 231, 255); break;
            case 'L': SDL_SetRenderDrawColor(r, 75, 151, 65, 255); break;
            case 'E': SDL_SetRenderDrawColor(r, g->gems ? 106 : 48, 180, 110, 255); break;
            case '.': SDL_SetRenderDrawColor(r, 112, 77, 47, 255); break;
            default: continue;
            }
            SDL_RenderFillRect(r, &rect);
            if (atlas && kind == '#') {
                size_t idx = (size_t)gy * room->width + gx;
                uint8_t id = room->tiles[idx];
                uint8_t obj = room->objects[idx];
                draw_tile(r, atlas, id, x * cell, y * cell + y_origin);
                if (obj >= 20 && obj <= 23)
                    draw_tile(r, atlas, 188 + (obj - 20), x * cell, y * cell + y_origin);
                if (room->width == 68 && room->height == 11 &&
                    room->tiles[4 * room->width + 5] == 79 && gx == 3 && gy == 3)
                    draw_tile(r, atlas, 185, x * cell, y * cell + y_origin);
            }
        }
    }
    if (atlas) {
        for (y = 0; y < height; ++y)
            for (x = 0; x < width; ++x)
                if (g->falling[y + top][x + left])
                    draw_tile(r, atlas, 176 + tick % 8, x * cell,
                              y * cell + y_origin - fall_offset);
    }
    {
        SDL_FRect player = {(float)((g->x - left) * cell + (cell - 16) / 2),
                            (float)((g->y - top) * cell + y_origin + (cell - 16) / 2),
                            16, 16};
        SDL_SetRenderDrawColor(r, 255, g->dead ? 65 :
                               g->hold_ticks ? 140 : 210, 55, 255);
        if (atlas && !g->dead) {
            static const unsigned walk[] = {6, 2, 3, 2};
            unsigned pose = g->hold_ticks ? 4 + (unsigned)(tick % 2) :
                            moved && tick - moved < 4 ? walk[tick % 4] :
                            ((tick - moved) % 45 >= 41 ? 1 : 0);
            SDL_FRect src = {(float)(pose * 32), 288, 32, 32};
            SDL_FRect dst = {(float)((g->x - left) * cell - 4),
                             (float)((g->y - top) * cell + y_origin - 4), 32, 32};
            SDL_RenderTextureRotated(r, atlas, &src, &dst, 0, NULL,
                                     facing_left ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        } else {
            SDL_RenderFillRect(r, &player);
            if (g->hold_ticks && !g->dead) {
                SDL_FRect arms = {player.x - 4, player.y - 5, 24, 5};
                SDL_RenderFillRect(r, &arms);
            }
        }
    }
    if (atlas) {
        SDL_FRect jars_src = {0, 336, 74, 25};
        SDL_FRect jars_dst = {158, 277, 74, 25};
        SDL_SetRenderClipRect(r, NULL);
        SDL_RenderTexture(r, atlas, &jars_src, &jars_dst);
        if (g->gems != g->starting_gems) {
            char collected[12];
            SDL_FRect counter = {178, 308, 12, 10};
            snprintf(collected, sizeof collected, "%d", g->starting_gems - g->gems);
            SDL_SetRenderDrawColor(r, 12, 16, 17, 255);
            SDL_RenderFillRect(r, &counter);
            SDL_SetRenderDrawColor(r, 133, 236, 91, 255);
            SDL_RenderDebugText(r, 179, 309, collected);
        }
    }
}

int main(int argc, char **argv)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *atlas = NULL;
    SDL_Texture *canvas = NULL;
    SDL_Texture *menu = NULL;
    struct demo game;
    struct dr_room room, *selected = NULL;
    void *world = NULL;
    size_t size, room_count = 0, level_choice = 0;
    const Uint64 tick_ms = DEMO_TICK_MS;
    Uint64 next_tick;
    Uint64 tick = 1, moved = 0;
    int last_x = -1, last_y = -1, facing_left = 0;
    int ok = 0, once = argc > 1 && !strcmp(argv[argc - 1], "--once");
    const char *capture = SDL_getenv("DR_CAPTURE_BMP");
    int native_capture = SDL_getenv("DR_CAPTURE_NATIVE") != NULL;
    int width, height;
    int menu_open = 0, menu_row = 0, submenu = 0, sub_row = 0, vibration = 1;
    int levels_open = 0;
    if (once)
        --argc;
    if (argc != 1 && ((argc < 3 || argc > 5) || strcmp(argv[1], "--angkor"))) {
        fprintf(stderr, "Usage: %s [--angkor w0.bin [atlas.bmp [menu.bmp]]] [--once]\n",
                argv[0]);
        return 1;
    }
    if (argc >= 3) {
        world = SDL_LoadFile(argv[2], &size);
        if (!world || !dr_world_read(world, size, 13, &room, &room_count) ||
            room_count != 14) {
            fputs("Cannot load Angkor opening room\n", stderr);
            goto done;
        }
        selected = &room;
    }
    width = selected ? 240 : DEMO_VIEW_W * 32;
    height = selected ? 320 : DEMO_VIEW_H * 32;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) ||
        !SDL_CreateWindowAndRenderer("Diamond Rush prototype",
                                     width * 6 / 5, height * 6 / 5,
                                     once ? SDL_WINDOW_HIDDEN : 0,
                                     &window, &renderer)) {
        fprintf(stderr, "%s\n", SDL_GetError());
        goto done;
    }
    canvas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                               SDL_TEXTUREACCESS_TARGET, width, height);
    if (!canvas || !SDL_SetTextureScaleMode(canvas, SDL_SCALEMODE_NEAREST)) {
        fprintf(stderr, "Cannot create native canvas: %s\n", SDL_GetError());
        goto done;
    }
    if (argc >= 4) {
        SDL_Surface *surface = SDL_LoadBMP(argv[3]);
        if (surface) {
            if (surface->w == 384 && surface->h == 384)
                atlas = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_DestroySurface(surface);
        }
        if (!atlas || !SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND) ||
            !SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_NEAREST)) {
            fputs("Cannot load 384x384 terrain atlas\n", stderr);
            goto done;
        }
    }
    if (argc == 5) {
        SDL_Surface *surface = SDL_LoadBMP(argv[4]);
        if (surface) {
            if (surface->w == 480 && surface->h == 7 * 320)
                menu = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_DestroySurface(surface);
        }
        if (!menu || !SDL_SetTextureScaleMode(menu, SDL_SCALEMODE_NEAREST)) {
            fputs("Cannot load 480x2240 menu bitmap\n", stderr);
            goto done;
        }
        menu_open = 1;
    }
    if (!reset(&game, selected, &next_tick, tick_ms)) {
        fputs("Unexpected opening room layout\n", stderr);
        goto done;
    }
    for (;;) {
        SDL_Event e;
        char title[128];
        Uint64 now = SDL_GetTicks();
        /* Keep the tick schedule independent of input and render duration.
         * Drop long gaps (e.g. system suspend) instead of replaying them. */
        if (now >= next_tick && now - next_tick > 4 * tick_ms)
            next_tick = now;
        while (now >= next_tick) {
            if (!menu_open && !levels_open)
                demo_tick(&game);
            ++tick;
            next_tick += tick_ms;
        }
        snprintf(title, sizeof title, "Diamond Rush prototype | Gems: %d | %s",
                 game.gems, game.won ? "Room cleared! R: restart" :
                 game.dead ? "Crushed! R: restart" :
                 game.hold_ticks ? "Holding boulder! Move away" :
                 "Arrows: move | R: restart");
        SDL_SetWindowTitle(window, title);
        if (!SDL_SetRenderTarget(renderer, canvas))
            goto done;
        if (levels_open) {
            draw_levels(renderer, level_choice, room_count);
        } else if (menu_open) {
            int frame = submenu ? 5 + submenu : menu_row;
            if (submenu == 2 && sub_row)
                frame = vibration ? 11 : 12;
            if (submenu == 5 && sub_row)
                frame = 13;
            SDL_FRect source = {frame % 2 * 240, frame / 2 * 320, 240, 320};
            if (!SDL_RenderTexture(renderer, menu, &source, NULL))
                goto done;
        } else {
            if (last_x >= 0 && (game.x != last_x || game.y != last_y)) {
                moved = tick;
                if (game.x != last_x)
                    facing_left = game.x < last_x;
            }
            last_x = game.x;
            last_y = game.y;
            draw(renderer, &game, selected, atlas, tick, moved, facing_left,
                 (int)((next_tick - now) * 24 / tick_ms));
        }
        if (once && capture && native_capture && !save_frame(renderer, capture))
            goto done;
        if (!SDL_SetRenderTarget(renderer, NULL) ||
            !SDL_RenderTexture(renderer, canvas, NULL, NULL))
            goto done;
        if (once && capture && !native_capture && !save_frame(renderer, capture))
            goto done;
        if (!SDL_RenderPresent(renderer))
            goto done;
        if (once)
            break;
        now = SDL_GetTicks();
        if (now >= next_tick)
            continue;
        if (!SDL_WaitEventTimeout(&e, (Sint32)(next_tick - now > 16 && atlas && !menu_open ?
                                             16 : next_tick - now)))
            continue;
        if (e.type == SDL_EVENT_QUIT ||
            (!menu_open && !levels_open && e.type == SDL_EVENT_KEY_DOWN &&
             e.key.key == SDLK_ESCAPE))
            break;
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
            if (!SDL_OpenGamepad(e.gdevice.which))
                SDL_Log("Could not open gamepad: %s", SDL_GetError());
        }
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
            SDL_Gamepad *pad = SDL_GetGamepadFromID(e.gdevice.which);
            if (pad)
                SDL_CloseGamepad(pad);
        }
        if (selected && !levels_open &&
            ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.key == SDLK_L) ||
             (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
              e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK))) {
            levels_open = 1;
            continue;
        }
        if (menu_open || levels_open) {
            SDL_Keycode key = e.type == SDL_EVENT_KEY_DOWN ? e.key.key : SDLK_UNKNOWN;
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                switch (e.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP: key = SDLK_UP; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key = SDLK_DOWN; break;
                case SDL_GAMEPAD_BUTTON_SOUTH:
                case SDL_GAMEPAD_BUTTON_START: key = SDLK_RETURN; break;
                case SDL_GAMEPAD_BUTTON_EAST: key = SDLK_ESCAPE; break;
                default: break;
                }
            }
            if (levels_open) {
                if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE)
                    levels_open = 0;
                if (key == SDLK_UP)
                    level_choice = (level_choice + room_count - 1) % room_count;
                if (key == SDLK_DOWN)
                    level_choice = (level_choice + 1) % room_count;
                if (key == SDLK_RETURN || key == SDLK_SPACE) {
                    size_t index = level_choice ? level_choice - 1 : 13;
                    struct dr_room candidate;
                    if (dr_world_read(world, size, index, &candidate, NULL) &&
                        reset(&game, &candidate, &next_tick, tick_ms)) {
                        room = candidate;
                        levels_open = menu_open = 0;
                        last_x = -1;
                        moved = 0;
                        facing_left = 0;
                    }
                }
                continue;
            }
            if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) {
                if (submenu)
                    submenu = 0;
                else
                    break;
                continue;
            }
            if (submenu) {
                if ((key == SDLK_UP || key == SDLK_DOWN) &&
                    (submenu == 2 || submenu == 5))
                    sub_row = !sub_row;
                if (key == SDLK_RETURN || key == SDLK_SPACE) {
                    if (submenu == 5 && sub_row)
                        break;
                    if (submenu == 2 && sub_row)
                        vibration = !vibration;
                    else if (submenu != 2)
                        submenu = 0;
                }
                continue;
            }
            if (key == SDLK_UP)
                menu_row = (menu_row + 5) % 6;
            if (key == SDLK_DOWN)
                menu_row = (menu_row + 1) % 6;
            if (key == SDLK_RETURN || key == SDLK_SPACE) {
                if (menu_row == 0) {
                    menu_open = 0;
                    reset(&game, selected, &next_tick, tick_ms);
                } else {
                    submenu = menu_row;
                    sub_row = 0;
                }
            }
            continue;
        }
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: demo_move(&game, -1, 0); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: demo_move(&game, 1, 0); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: demo_move(&game, 0, -1); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: demo_move(&game, 0, 1); break;
            case SDL_GAMEPAD_BUTTON_START: reset(&game, selected, &next_tick, tick_ms); break;
            default: break;
            }
        }
        if (e.type != SDL_EVENT_KEY_DOWN)
            continue;
        switch (e.key.key) {
        case SDLK_LEFT: demo_move(&game, -1, 0); break;
        case SDLK_RIGHT: demo_move(&game, 1, 0); break;
        case SDLK_UP: demo_move(&game, 0, -1); break;
        case SDLK_DOWN: demo_move(&game, 0, 1); break;
        case SDLK_R:
            if (!e.key.repeat)
                reset(&game, selected, &next_tick, tick_ms);
            break;
        default: break;
        }
    }
    ok = 1;
done:
    if (menu) SDL_DestroyTexture(menu);
    if (canvas) SDL_DestroyTexture(canvas);
    if (atlas) SDL_DestroyTexture(atlas);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    SDL_free(world);
    return !ok;
}
