#include "../src/sprint_state.hpp"
#include <cassert>
int main() {
    G2NRSprint::State state;
    assert(!state.enabled); assert(state.press()); assert(state.enabled);
    assert(!state.press()); assert(state.enabled);
    assert(state.wants(true)); assert(!state.wants(false));
    state.saving=true; assert(!state.wants(true));
    state.saving=false; assert(state.wants(true));
    state.release(true); assert(!state.press());
    state.release(false); assert(state.press()); assert(!state.enabled);
    state.release(false); state.press(); state.reset(); assert(!state.enabled && !state.held);
}
