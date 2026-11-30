#include "pack.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    uint8_t fixture[] = {2, 0,0,0,0, 1,0,0,0, 1,0,0,0, 2,0,0,0, 42, 7, 8};
    struct dr_pack pack;
    const uint8_t *entry;
    size_t length, i;
    int arg;
    assert(dr_pack_open(&pack, fixture, sizeof fixture));
    assert(dr_pack_entry(&pack, 0, &entry, &length) && length == 1 && entry[0] == 42);
    assert(dr_pack_entry(&pack, 1, &entry, &length) && length == 2 && entry[1] == 8);
    assert(!dr_pack_entry(&pack, 2, &entry, &length));
    for (i = 0; i < sizeof fixture; ++i)
        assert(!dr_pack_open(&pack, fixture, i));
    fixture[9] = 0;
    assert(!dr_pack_open(&pack, fixture, sizeof fixture));
    fixture[9] = 1;
    fixture[16] = 255;
    assert(!dr_pack_open(&pack, fixture, sizeof fixture));

    for (arg = 1; arg < argc; ++arg) {
        FILE *file = fopen(argv[arg], "rb");
        uint8_t *data;
        long end;
        if (!file || fseek(file, 0, SEEK_END) || (end = ftell(file)) <= 0 ||
            fseek(file, 0, SEEK_SET))
            return 1;
        data = malloc((size_t)end);
        if (!data || fread(data, 1, (size_t)end, file) != (size_t)end ||
            !dr_pack_open(&pack, data, (size_t)end))
            return 1;
        fclose(file);
        free(data);
    }
    printf("Pack tests passed (%d reference packs)\n", argc - 1);
    return 0;
}
