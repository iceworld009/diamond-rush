#include "checkpoint.h"

int dr_checkpoint_probe(struct dr_checkpoint *state, uint8_t object,
                        uint8_t id, int alternate_probe, uint32_t frame)
{
    if (alternate_probe || object != 4 || id < state->next_id)
        return 0;
    state->visited = 1;
    state->next_id = (unsigned)id + 1;
    state->banner_until = frame + 13u;
    return 1;
}

int dr_checkpoint_probe_room(struct dr_checkpoint *state,
                             const struct dr_room *room, int x, int y,
                             int alternate_probe, uint32_t frame)
{
    size_t i;
    if (x < 0 || y < 0 || x >= room->width || y >= room->height)
        return 0;
    i = (size_t)y * room->width + (size_t)x;
    return dr_checkpoint_probe(state, room->objects[i], room->flags[i],
                               alternate_probe, frame);
}
