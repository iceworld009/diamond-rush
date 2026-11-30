#include "audio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    struct dr_audio au;
    int16_t pcm[256];
    assert(dr_audio_priority(19) == 30);
    assert(dr_audio_priority(3) == 20);
    assert(dr_audio_priority(0) == 10);
    assert(dr_audio_priority(99) == 0);
    assert(dr_audio_is_music(19) == 1);
    assert(dr_audio_is_music(0) == 0);

    if (argc == 2) {
        FILE *f = fopen(argv[1], "rb");
        long end;
        uint8_t *buf;
        int i;
        assert(f && !fseek(f, 0, SEEK_END) && (end = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET));
        buf = malloc((size_t)end);
        assert(buf && fread(buf, 1, (size_t)end, f) == (size_t)end);
        fclose(f);

        assert(dr_audio_init(&au, buf, (size_t)end));
        for (i = 0; i < DR_SOUND_COUNT; ++i)
            assert(au.tracks[i].count > 0);
        dr_audio_play(&au, 19, 100);
        assert(au.current_id == 19 && au.current_prio == 30);
        /* Lower priority SFX must not interrupt priority-30 music */
        dr_audio_play(&au, 0, 200);
        assert(au.current_id == 19);
        /* Equal priority within 50ms must not interrupt */
        dr_audio_play(&au, 15, 130);
        assert(au.current_id == 19);
        /* Equal priority after 50ms interrupts */
        dr_audio_play(&au, 15, 200);
        assert(au.current_id == 15);
        dr_audio_render(&au, pcm, 256);
        dr_audio_set_enabled(&au, 0);
        assert(au.current_id == -1);
        dr_audio_free(&au);
        free(buf);
        printf("Audio tests passed (21 MIDI tracks parsed and verified)\n");
    } else {
        printf("Audio tests passed (unit checks only)\n");
    }
    return 0;
}
