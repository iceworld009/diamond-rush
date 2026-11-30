#include "world.h"

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8);
}

int dr_world_read(const uint8_t *data, size_t size, size_t index,
                  struct dr_room *room, size_t *count)
{
    struct dr_room selected = {0};
    size_t i, n, pos = 2;
    if (!data || size < pos || data[0] != 1)
        return 0;
    n = data[1];
    if (room && index >= n)
        return 0;
    for (i = 0; i < n; ++i) {
        uint16_t w, h;
        size_t cells;
        if (size - pos < 4)
            return 0;
        w = le16(data + pos);
        h = le16(data + pos + 2);
        pos += 4;
        if (!w || !h || w > (size - pos) / 3 / h)
            return 0;
        cells = (size_t)w * h;
        if (i == index) {
            selected.width = w;
            selected.height = h;
            selected.tiles = data + pos;
            selected.flags = data + pos + cells;
            selected.objects = data + pos + 2 * cells;
        }
        pos += 3 * cells;
    }
    if (pos != size)
        return 0;
    if (room)
        *room = selected;
    if (count)
        *count = n;
    return 1;
}
