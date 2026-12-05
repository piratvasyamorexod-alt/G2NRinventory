#pragma once

#include <array>
#include <bitset>

namespace InventorySearch {

class KeyboardCapture {
public:
    using KeyState = std::array<unsigned char, 256>;
    using Keys = std::bitset<256>;

    static bool IsKeyboard(int event) {
        const int scan = ScanCode(event);
        return scan > 0 && scan < 256;
    }

    static int ScanCode(int event) { return event & ~0x8000; }
    static bool IsRelease(int event) { return (event & 0x8000) != 0; }

    bool IsActive() const { return editing || held.any(); }

    void Begin() { editing = true; }

    template<class IsDown>
    void End(IsDown down) {
        if (!editing) return;
        editing = false;
        for (int key = 1; key < 256; ++key) held[key] = down(key, sampled[key]);
    }

    void BeforePoll(KeyState& raw) const {
        for (int key = 1; key < 256; ++key) {
            if (editing || held[key]) raw[key] = sampled[key];
        }
    }

    template<class IsDown, class DrainToggle>
    Keys Mask(KeyState& raw, IsDown down, DrainToggle drainToggle) {
        const Keys previouslyHeld = held;
        for (int key = 1; key < 256; ++key) {
            if (!editing && !previouslyHeld[key]) continue;
            const bool pressed = previouslyHeld[key] ? down(key, raw[key]) : raw[key] != 0;
            sampled[key] = pressed ? raw[key] : 0;
            drainToggle(key);
            raw[key] = 0;
            if (!pressed) held[key] = false;
        }
        // Keep suppressing any event queued on the poll that observed release.
        return previouslyHeld;
    }

    void IgnoreUntilRelease(int key) {
        if (IsKeyboard(key)) held[ScanCode(key)] = true;
    }

    bool Blocks(int event) const {
        return IsKeyboard(event) && (editing || held[ScanCode(event)]);
    }

    template<class OnText>
    int FilterQueue(int* events, int count, const Keys& previouslyHeld, OnText text) const {
        int kept = 0;
        for (int i = 0; i < count; ++i) {
            const int event = events[i];
            if (IsKeyboard(event) && (editing || previouslyHeld[ScanCode(event)])) {
                if (editing && !previouslyHeld[ScanCode(event)] && !IsRelease(event)) text(ScanCode(event));
            } else {
                events[kept++] = event;
            }
        }
        return kept;
    }

private:
    bool editing = false;
    KeyState sampled{};
    Keys held;
};

} // namespace InventorySearch
