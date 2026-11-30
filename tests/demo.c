#include "demo.h"
#include <assert.h>

int main(void)
{
    const char *p = "DDRRRLDDRRRRRRDURUULLLLRRRRUU";
    struct demo game;
    int tick;
    demo_reset(&game);
    demo_move(&game, -1, 0);
    assert(game.x == 1 && game.y == 1);
    for (; *p; ++p) {
        demo_move(&game, (*p == 'R') - (*p == 'L'),
                  (*p == 'D') - (*p == 'U'));
        demo_tick(&game);
    }
    assert(game.gems == 0 && game.won && !game.dead);
    demo_reset(&game);
    game.x = 3;
    game.y = 3;
    game.cells[3][3] = ' ';
    game.cells[2][3] = 'O';
    for (tick = 0; tick < DEMO_HOLD_TICKS; ++tick) {
        demo_tick(&game);
        assert(!game.dead && game.cells[2][3] == 'O');
    }
    demo_tick(&game);
    assert(game.dead && game.cells[3][3] == 'O');
    demo_reset(&game);
    game.x = 2;
    game.y = 3;
    game.cells[3][3] = ' ';
    game.cells[2][3] = 'O';
    demo_move(&game, 1, 0);
    assert(!game.dead && game.cells[2][3] == 'O');
    demo_tick(&game);
    assert(!game.dead && game.hold_ticks == 1);
    demo_move(&game, 1, 0);
    demo_tick(&game);
    assert(!game.dead && !game.hold_ticks && game.cells[3][3] == 'O');

    demo_reset(&game);
    game.cells[3][3] = ' ';
    game.cells[4][3] = ' ';
    game.cells[2][3] = 'O';
    demo_tick(&game);
    assert(game.cells[3][3] == 'O' && game.cells[4][3] == ' ');
    demo_tick(&game);
    assert(game.cells[3][3] == ' ' && game.cells[4][3] == 'O');
    demo_tick(&game);
    assert(game.cells[4][3] == ' ' && game.cells[5][3] == 'O');
    assert(game.x == 1 && game.y == 1 && !game.dead);

    demo_reset(&game);
    game.x = 2;
    game.y = 4;
    game.cells[3][3] = 'O';
    game.cells[4][3] = 'L';
    demo_tick(&game);
    assert(game.cells[3][3] == 'O' && game.cells[4][3] == 'L');
    demo_move(&game, 1, 0);
    assert(game.cells[4][3] == ' ' && !game.dead);
    demo_tick(&game);
    assert(game.cells[3][3] == 'O' && game.hold_ticks == 1 && !game.dead);
    return 0;
}
