#ifndef DR_PACK_H
#define DR_PACK_H

#include <stddef.h>
#include <stdint.h>

struct dr_pack {
    const uint8_t *bytes;
    size_t count;
};

/* The caller retains ownership of the input bytes. */
int dr_pack_open(struct dr_pack *pack, const uint8_t *bytes, size_t size);
int dr_pack_entry(const struct dr_pack *pack, size_t index,
                  const uint8_t **bytes, size_t *size);

#endif
