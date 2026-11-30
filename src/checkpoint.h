#ifndef DR_CHECKPOINT_H
#define DR_CHECKPOINT_H

#include <stdint.h>
#include "world.h"

struct dr_checkpoint {
    unsigned next_id;
    uint32_t banner_until;
    int visited;
};

/* Process an object/flag pair at the movement probe. Return 1 on activation. */
int dr_checkpoint_probe(struct dr_checkpoint *state, uint8_t object,
                        uint8_t id, int alternate_probe, uint32_t frame);
int dr_checkpoint_probe_room(struct dr_checkpoint *state,
                             const struct dr_room *room, int x, int y,
                             int alternate_probe, uint32_t frame);

#endif
