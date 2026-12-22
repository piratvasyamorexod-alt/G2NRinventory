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

} // namespace InventoryMouse
