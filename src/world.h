#ifndef DR_WORLD_H
#define DR_WORLD_H

#include <stddef.h>
#include <stdint.h>

struct dr_room {
    uint16_t width, height;
    const uint8_t *tiles, *flags, *objects;
};

/* Validate the entire world and return a borrowed view of the selected room.
 * Pass NULL for room to validate and count rooms without selecting one. */
int dr_world_read(const uint8_t *data, size_t size, size_t index,
                  struct dr_room *room, size_t *count);

#endif
