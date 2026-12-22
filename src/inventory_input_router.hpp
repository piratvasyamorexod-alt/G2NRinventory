#pragma once

namespace InventoryInput {

enum class PairKey { AsIs, Left, Right, Up, Down, Confirm, Close };

constexpr PairKey RoutePairKey(bool dedicatedKey, bool mouse, bool editingQuantity, PairKey mapped, bool textKey = false) {
    // The overlay already owns these physical shortcuts. Never turn a mouse
    // press into a second click or a quantity field's key into a transfer.
    if (dedicatedKey || mouse) return PairKey::AsIs;
    // Keep the existing mapped loot cancel, except for actual numeric input.
    if (editingQuantity && (textKey || mapped != PairKey::Close)) return PairKey::AsIs;
    return mapped;
}

constexpr bool OwnsNativeCategoryShortcut(bool ownsNativeLease, bool shift, bool homeOrEnd) {
    return ownsNativeLease && shift && homeOrEnd;
}

} // namespace InventoryInput
