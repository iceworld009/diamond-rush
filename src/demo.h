#ifndef DR_DEMO_H
#define DR_DEMO_H

#include "world.h"

enum { DEMO_W = 68, DEMO_H = 75, DEMO_VIEW_W = 12, DEMO_VIEW_H = 8,
       DEMO_TICK_MS = 100, DEMO_HOLD_TICKS = 2000 / DEMO_TICK_MS };
struct demo {
    char cells[DEMO_H][DEMO_W + 1];
    unsigned char falling[DEMO_H][DEMO_W];
    int width, height, x, y, gems, starting_gems, won, dead, exit_blocks;
    int hold_ticks;
};
void demo_reset(struct demo *game);
int demo_angkor(struct demo *game, const struct dr_room *room);
void demo_move(struct demo *game, int dx, int dy);
void demo_tick(struct demo *game);

#endif
