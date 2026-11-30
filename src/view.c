#include "world.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Diagnostic colors, not game collision rules or original artwork. */
static void draw(SDL_Renderer *renderer, const struct dr_room *room,
                 int left, int top, int layer)
{
    int x, y;
    SDL_SetRenderDrawColor(renderer, 19, 22, 28, 255);
    SDL_RenderClear(renderer);
    for (y = 0; y < 18 && y + top < room->height; ++y) {
        for (x = 0; x < 32 && x + left < room->width; ++x) {
            size_t i = (size_t)(y + top) * room->width + x + left;
            uint8_t tile = room->tiles[i];
            SDL_FRect cell = {(float)(x * 20), (float)(y * 20), 19, 19};
            if (tile == 255)
                SDL_SetRenderDrawColor(renderer, 40, 43, 50, 255);
            else if (tile == 10)
                SDL_SetRenderDrawColor(renderer, 38, 76, 65, 255);
            else if (tile == 2)
                SDL_SetRenderDrawColor(renderer, 191, 92, 235, 255);
            else
                SDL_SetRenderDrawColor(renderer, 90 + tile % 80,
                                       66 + tile % 55, 47, 255);
            SDL_RenderFillRect(renderer, &cell);
            if (layer && room->objects[i] != 255) {
                cell.x += 5;
                cell.y += 5;
                cell.w = cell.h = 9;
                if (room->objects[i] == 4)
                    SDL_SetRenderDrawColor(renderer, 66, 225, 255, 255);
                else
                    SDL_SetRenderDrawColor(renderer, 255, 165, 54, 255);
                SDL_RenderFillRect(renderer, &cell);
            }
        }
    }
}

int main(int argc, char **argv)
{
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    struct dr_room room;
    void *data;
    size_t size, index, count;
    char *end;
    unsigned long parsed;
    int left = 0, top = 0, layer = 1, running = 1, rc = 1, once;

    if (argc < 3 || argc > 4 || (argc == 4 && strcmp(argv[3], "--once"))) {
        fprintf(stderr, "Usage: %s WORLD.bin ROOM [--once]\n", argv[0]);
        return 1;
    }
    once = argc == 4;
    parsed = strtoul(argv[2], &end, 10);
    if (!argv[2][0] || *end || parsed > 255) {
        fputs("Invalid room number\n", stderr);
        return 1;
    }
    index = (size_t)parsed;
    data = SDL_LoadFile(argv[1], &size);
    if (!data || !dr_world_read(data, size, index, &room, &count)) {
        fputs("Cannot read requested room\n", stderr);
        goto done;
    }
    if (!SDL_Init(SDL_INIT_VIDEO) ||
        !SDL_CreateWindowAndRenderer("Diamond Rush room viewer", 640, 360,
                                     once ? SDL_WINDOW_HIDDEN : 0,
                                     &window, &renderer)) {
        fprintf(stderr, "%s\n", SDL_GetError());
        goto done;
    }
    do {
        char title[128];
        SDL_Event event;
        snprintf(title, sizeof title, "Room %zu/%zu (%ux%u) | Arrows pan; Tab objects",
                 index, count - 1, (unsigned)room.width, (unsigned)room.height);
        SDL_SetWindowTitle(window, title);
        draw(renderer, &room, left, top, layer);
        if (!SDL_RenderPresent(renderer)) {
            fprintf(stderr, "%s\n", SDL_GetError());
            goto done;
        }
        if (once)
            break;
        if (!SDL_WaitEvent(&event))
            goto done;
        if (event.type == SDL_EVENT_QUIT)
            running = 0;
        if (event.type == SDL_EVENT_KEY_DOWN) {
            switch (event.key.key) {
            case SDLK_ESCAPE: running = 0; break;
            case SDLK_LEFT: if (left > 0) --left; break;
            case SDLK_RIGHT: if (left + 32 < room.width) ++left; break;
            case SDLK_UP: if (top > 0) --top; break;
            case SDLK_DOWN: if (top + 18 < room.height) ++top; break;
            case SDLK_TAB: if (!event.key.repeat) layer = !layer; break;
            default: break;
            }
        }
    } while (running);
    rc = 0;
done:
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    SDL_Quit();
    SDL_free(data);
    return rc;
}
