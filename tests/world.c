#include "world.h"
#include "checkpoint.h"
#include "demo.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    uint8_t fixture[] = {1, 1, 2, 0, 1, 0, 2, 10, 255, 0, 14, 33};
    const size_t expected[] = {14, 13, 14};
    struct dr_room room;
    size_t count, i, total = 0;
    int arg;
    assert(dr_world_read(fixture, sizeof fixture, 0, &room, &count));
    assert(count == 1 && room.width == 2 && room.height == 1);
    assert(room.tiles[0] == 2 && room.flags[1] == 0 && room.objects[1] == 33);
    assert(!dr_world_read(fixture, sizeof fixture, 1, &room, NULL));
    for (i = 0; i < sizeof fixture; ++i)
        assert(!dr_world_read(fixture, i, 0, NULL, NULL));
    fixture[3] = 255;
    assert(!dr_world_read(fixture, sizeof fixture, 0, NULL, NULL));

    if (argc != 1 && argc != 4)
        return 1;
    for (arg = 1; arg < argc; ++arg) {
        FILE *file = fopen(argv[arg], "rb");
        uint8_t *data;
        long end;
        if (!file || fseek(file, 0, SEEK_END) || (end = ftell(file)) <= 0 ||
            fseek(file, 0, SEEK_SET))
            return 1;
        data = malloc((size_t)end);
        if (!data || fread(data, 1, (size_t)end, file) != (size_t)end ||
            !dr_world_read(data, (size_t)end, 0, NULL, &count) ||
            count != expected[arg - 1])
            return 1;
        for (i = 0; i < count; ++i) {
            assert(dr_world_read(data, (size_t)end, i, &room, NULL));
            if (arg == 1) {
                struct demo preview;
                assert(demo_angkor(&preview, &room));
                assert(preview.x >= 0 && preview.x < preview.width);
                assert(preview.y >= 0 && preview.y < preview.height);
                demo_tick(&preview);
            }
            if (arg == 1 && i == 0)
                assert(room.width == 26 && room.height == 21);
            if (arg == 1 && i == 13) {
                struct dr_checkpoint checkpoint = {0};
                assert(room.width == 68 && room.height == 11);
                assert(room.tiles[4 * room.width + 5] == 79);
                assert(room.flags[4 * room.width + 5] == 0);
                assert(room.objects[4 * room.width + 5] == 4);
                assert(room.flags[7 * room.width + 36] == 1);
                assert(room.objects[7 * room.width + 36] == 4);
                assert(!dr_checkpoint_probe_room(&checkpoint, &room, -1, 4, 0, 20));
                assert(!dr_checkpoint_probe_room(&checkpoint, &room, 5, 4, 1, 20));
                assert(dr_checkpoint_probe_room(&checkpoint, &room, 5, 4, 0, 20));
                assert(checkpoint.next_id == 1 && checkpoint.banner_until == 33);
                assert(!dr_checkpoint_probe_room(&checkpoint, &room, 5, 4, 0, 21));
                assert(dr_checkpoint_probe_room(&checkpoint, &room, 36, 7, 0, 50));
                assert(checkpoint.next_id == 2 && checkpoint.banner_until == 63);
            }
        }
        total += count;
        fclose(file);
        free(data);
    }
    printf("World tests passed (%zu reference rooms)\n", total);
    return 0;
}
