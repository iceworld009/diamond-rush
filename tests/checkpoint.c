#include "checkpoint.h"
#include <assert.h>

int main(void)
{
    struct dr_checkpoint state = {2, 0, 0};
    assert(!dr_checkpoint_probe(&state, 14, 0, 0, 41));
    assert(!dr_checkpoint_probe(&state, 4, 1, 0, 41));
    assert(!dr_checkpoint_probe(&state, 4, 2, 1, 41));
    assert(!state.visited && state.next_id == 2 && state.banner_until == 0);
    assert(dr_checkpoint_probe(&state, 4, 2, 0, 41));
    assert(state.visited && state.next_id == 3 && state.banner_until == 54);
    assert(!dr_checkpoint_probe(&state, 4, 2, 0, 42));
    return 0;
}
