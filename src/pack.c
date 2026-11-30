#include "pack.h"

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int dr_pack_open(struct dr_pack *pack, const uint8_t *bytes, size_t size)
{
    size_t data, pos = 0, i;
    pack->bytes = NULL;
    pack->count = 0;
    if (!bytes || size == 0)
        return 0;
    data = 1 + 8 * (size_t)bytes[0];
    if (data > size)
        return 0;
    for (i = 0; i < bytes[0]; ++i) {
        const uint8_t *entry = bytes + 1 + 8 * i;
        uint32_t length = le32(entry + 4);
        if (le32(entry) != pos || length > size - data - pos)
            return 0;
        pos += length;
    }
    if (pos != size - data)
        return 0;
    pack->bytes = bytes;
    pack->count = bytes[0];
    return 1;
}

int dr_pack_entry(const struct dr_pack *pack, size_t index,
                  const uint8_t **bytes, size_t *size)
{
    const uint8_t *entry;
    if (index >= pack->count)
        return 0;
    entry = pack->bytes + 1 + 8 * index;
    *bytes = pack->bytes + 1 + 8 * pack->count + le32(entry);
    *size = le32(entry + 4);
    return 1;
}
