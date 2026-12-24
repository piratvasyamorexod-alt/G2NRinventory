#pragma once
namespace G2NRSprint {
struct State {
    bool enabled=false, held=false, saving=false;
    void release(bool down) { if (!down) held=false; }
    bool press() {
        if (held) return false;
        held=true; enabled=!enabled; return true;
    }
    bool wants(bool safe) const { return enabled && !saving && safe; }
    void reset() { enabled=false; held=false; saving=false; }
};
}
