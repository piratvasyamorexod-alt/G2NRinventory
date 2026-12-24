#pragma once

namespace InventoryMouse {

// The logical flag controls the game's polling; physical DirectInput
// ownership is separate. Never restore a flag on a replacement input object.
template<class Input>
class DeviceHandoff {
    const Input* owner = nullptr;
    bool restore = false;

public:
    constexpr void Begin(const Input* input, bool enabled) {
        owner = input;
        restore = enabled;
    }

    constexpr bool IsCurrent(const Input* input) const { return owner && owner == input; }

    constexpr bool TakeReturned(const Input* input, bool enabled) {
        if (!IsCurrent(input) || !enabled) return false;
        restore = true;
        return true;
    }

    constexpr bool End(const Input* input) {
        const bool shouldRestore = restore && IsCurrent(input);
        owner = nullptr;
        restore = false;
        return shouldRestore;
    }
};

// Keep ShowCursor's per-thread display count balanced. A renderer may
// consume an old reveal; repair that loss without accruing an ever-growing
// number of hide calls when our window closes.
class CursorVisibilityLease {
    int owned = 0;
    static constexpr int limit = 16;

public:
    template<class Show>
    bool Reveal(Show show) {
        int count = show(true);
        if (count > 0) { // was already nonnegative; not a visibility loss
            show(false);
            return true;
        }
        int calls = 1;
        while (count < 0 && calls < limit) {
            count = show(true);
            ++calls;
        }
        if (count < 0) {
            for (int i = 0; i < calls; ++i) show(false);
            return false;
        }
        if (calls > owned) owned = calls;
        return true;
    }

    template<class Show>
    void Release(Show show) {
        if (!owned) return;
        // A balanced probe observes whether another owner has hidden it
        // already. Do not accumulate an extra negative count in that case.
        const int probe = show(true);
        show(false);
        if (probe > 0) {
            for (int i = 0; i < owned; ++i) show(false);
        }
        owned = 0;
    }
};

} // namespace InventoryMouse
