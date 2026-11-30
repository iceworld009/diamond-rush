#include "demo.h"
#include <string.h>

void demo_reset(struct demo *game)
{
    static const char map[DEMO_VIEW_H][DEMO_W + 1] = {
        "############",
        "#    #    E#",
        "# #  # ##  #",
        "#  O  $    #",
        "###.### ## #",
        "#     $    #",
        "#  #     $ #",
        "############"
    };
    memcpy(game->cells, map, sizeof map);
    memset(game->falling, 0, sizeof game->falling);
    game->width = DEMO_VIEW_W;
    game->height = DEMO_VIEW_H;
    game->x = game->y = 1;
    game->gems = game->starting_gems = 3;
    game->won = game->dead = 0;
    game->exit_blocks = 1;
    game->hold_ticks = 0;
}

int demo_angkor(struct demo *game, const struct dr_room *room)
{
    int x, y;
    if (room->width < 10 || room->width > DEMO_W ||
        room->height < 10 || room->height > DEMO_H)
        return 0;
    game->width = room->width;
    game->height = room->height;
    game->x = -1;
    game->y = 0;
    game->gems = game->won = game->dead = 0;
    game->exit_blocks = 0;
    game->hold_ticks = 0;
    for (y = 0; y < game->height; ++y) {
        for (x = 0; x < game->width; ++x) {
            size_t i = (size_t)y * room->width + x;
            char cell = '#';
            switch (room->tiles[i]) {
            case 79: game->x = x; game->y = y; cell = ' '; break;
            case 1: cell = '$'; ++game->gems; break;
            case 0: cell = 'O'; break;
            case 6: cell = 'E'; break;
            case 10: cell = 'L'; break;
            case 255: cell = ' '; break;
            default: break;
            }
            game->cells[y][x] = cell;
        }
    }
    if (game->x < 0) {
        /* Rooms without the intro marker need a temporary preview spawn. */
        for (y = 0; y < game->height && game->x < 0; ++y)
            for (x = 0; x < game->width && game->x < 0; ++x)
                if (game->cells[y][x] == ' ' || game->cells[y][x] == 'L') {
                    game->x = x;
                    game->y = y;
                }
    }
    if (game->x < 0)
        return 0;
    memset(game->falling, 0, sizeof game->falling);
    game->cells[game->y][game->x] = ' ';
    game->starting_gems = game->gems;
    return 1;
}

void demo_move(struct demo *game, int dx, int dy)
{
    int x, y;
    char tile;
    if (!((dx == 0 && (dy == -1 || dy == 1)) ||
          (dy == 0 && (dx == -1 || dx == 1))) ||
        game->dead || game->won)
        return;
    x = game->x + dx;
    y = game->y + dy;
    if (x < 0 || x >= game->width || y < 0 || y >= game->height)
        return;
    tile = game->cells[y][x];
    if (tile == '#' || (tile == 'E' && game->gems && game->exit_blocks))
        return;
    if (tile == 'O') {
        if (dy || x + dx < 0 || x + dx >= game->width ||
            game->cells[y][x + dx] != ' ')
            return;
        game->cells[y][x + dx] = 'O';
    }
    game->x = x;
    game->y = y;
    game->hold_ticks = 0;
    if (tile == 'E') {
        game->won = game->gems == 0;
        return;
    }
    if (tile == '$')
        --game->gems;
    game->cells[y][x] = ' ';
}

void demo_tick(struct demo *game)
{
    int col, row, holding = 0;
    if (game->dead || game->won)
        return;
    memset(game->falling, 0, sizeof game->falling);
    for (row = game->height - 2; row >= 0; --row) {
        for (col = 0; col < game->width; ++col) {
            if (game->cells[row][col] == 'O' &&
                game->cells[row + 1][col] == ' ') {
                if (game->x == col && game->y == row + 1) {
                    holding = 1;
                    if (game->hold_ticks < DEMO_HOLD_TICKS) {
                        ++game->hold_ticks;
                        continue;
                    }
                    game->dead = 1;
                }
                game->cells[row][col] = ' ';
                game->cells[row + 1][col] = 'O';
                game->falling[row + 1][col] = 1;
            }
        }
    }
    if (!holding)
        game->hold_ticks = 0;
}
