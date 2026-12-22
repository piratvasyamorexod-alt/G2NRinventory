#include "../src/inventory_native_rules.hpp"
#include "../src/inventory_mouse_handoff.hpp"
#include "../src/inventory_input_router.hpp"

#include <cassert>
#include <vector>

using namespace InventoryNative;

constexpr bool CoverMouseHandoff() {
    int first = 0, replacement = 0;
    InventoryMouse::DeviceHandoff<int> lease;
    lease.Begin(&first, false);
    if (!lease.IsCurrent(&first) || lease.End(&first) || lease.IsCurrent(&first)) return false;
    lease.Begin(&first, false);
    if (lease.TakeReturned(&first, false) || lease.TakeReturned(&replacement, true)) return false;
    if (!lease.TakeReturned(&first, true) || !lease.End(&first) || lease.End(&first)) return false;
    lease.Begin(&first, true);
    if (lease.End(&replacement)) return false;
    lease.Begin(&replacement, true);
    return lease.End(&replacement);
}
static_assert(CoverMouseHandoff());

constexpr bool CoverPairRouting() {
    using namespace InventoryInput;
    return OwnsNativeCategoryShortcut(true, true, true)
        && !OwnsNativeCategoryShortcut(false, true, true)
        && !OwnsNativeCategoryShortcut(true, false, true)
        && !OwnsNativeCategoryShortcut(true, true, false)
        && RoutePairKey(true, false, false, PairKey::Confirm) == PairKey::AsIs
        && RoutePairKey(false, true, false, PairKey::Confirm) == PairKey::AsIs
        && RoutePairKey(false, false, true, PairKey::Confirm) == PairKey::AsIs
        && RoutePairKey(false, false, true, PairKey::Left) == PairKey::AsIs
        && RoutePairKey(false, false, true, PairKey::Close) == PairKey::Close
        && RoutePairKey(false, false, true, PairKey::Close, true) == PairKey::AsIs
        && RoutePairKey(false, false, false, PairKey::Confirm) == PairKey::Confirm
        && RoutePairKey(false, false, false, PairKey::Up) == PairKey::Up
        && RoutePairKey(false, false, false, PairKey::Right) == PairKey::Right
        && RoutePairKey(false, false, false, PairKey::AsIs) == PairKey::AsIs;
}
static_assert(CoverPairRouting());

int main() {
    // No script capability in Gothic II NotR or Odyssee: canonical list is all.
    assert(CanOverlay(true, std::nullopt));
    assert(!CanOverlay(false, std::nullopt));
    assert(CanOverlay(true, 0));
    // Archolos native G1 mode: never consume input on partial lists.
    assert(!CanOverlay(true, 1));
    const CategoryModes gothicOne{1, 3};
    const CategoryModes overlay{};
    assert(overlay.IsAll() && CanOverlay(true, overlay.active));
    const auto restored = RestoreCategoryModes(gothicOne, overlay);
    assert(restored.g1 == 1 && restored.active == 3);
    const auto movedByNative = RestoreCategoryModes(gothicOne, {0, 5});
    assert(movedByNative.g1 == 1 && movedByNative.active == 5);
    assert(!CanOverlay(false, 0));
    assert(ReadIndex(1, 800) && ReadIndex(31, 800) && ReadIndex(799, 800));
    assert(!ReadIndex(0, 800) && !ReadIndex(-1, 800) && !ReadIndex(800, 800));

    // One transaction is never credited twice and a native veto is not success.
    assert(ConfirmOne(true, 1, 1, false) == 1);
    assert(ConfirmOne(true, 12, 1, false) == 1);
    assert(ConfirmOne(true, 0, 1, true) == 1);  // original id replaced on delivery
    assert(ConfirmOne(true, 0, 0, true) == 0);  // receipt without a source move
    assert(ConfirmOne(true, 0, 4, true) == 0);  // ambiguous source change
    assert(ConfirmOne(true, 0, 1, false) == 0); // source move without a receipt
    assert(ConfirmOne(false, -1, 0, false) == 1);
    assert(ConfirmOne(false, 0, 0, false) == 0);
    constexpr RebuiltStock replaced{5, true}, removed{5, false};
    static_assert(!replaced.IsAcquisition(5));
    static_assert(!replaced.IsAcquisition(4));
    static_assert(replaced.IsAcquisition(6));
    static_assert(!removed.IsAcquisition(6));

    // Exact 2.0.1 RECIPE_PUMPKINCOMPOTE and RECIPE_ITPO_MANA_BLUEPLANT
    // declaration layout (only inert metadata; matches the native MOVI VM).
    const RecipeFields fields{57991, 57993, 57998};
    const auto constant = [](int sym) -> std::optional<int> {
        switch (sym) {
        case 5920: return 2;  // MEAL_PUMPKINCOMPOTE
        case 70000: return 0; // test alchemy array slot zero
        case 15: return 1;   // synthetic boolean TRUE for class array field
        default: return std::nullopt;
        }
    };
    const auto field = [](int sym) { return sym >= 57991 && sym <= 57999; };
    const auto encode = [](std::vector<unsigned char>& b, int op, int operand) {
        b.push_back(static_cast<unsigned char>(op));
        for (int i = 0; i < 4; ++i) b.push_back(static_cast<unsigned char>(static_cast<unsigned>(operand) >> (8 * i)));
    };
    const auto assign = [&](auto& b, int kind, int value, int destination, int subscript = -1) {
        encode(b, kind, value);
        encode(b, subscript >= 0 ? 245 : 65, destination);
        if (subscript >= 0) b.push_back(static_cast<unsigned char>(subscript));
        b.push_back(9);
    };
    const auto decode = [&](const auto& b) { return ReadRecipe(b.data(), b.size(), fields, constant, field); };
    std::vector<unsigned char> pumpkin;
    assign(pumpkin, 64, 65005, fields.product);
    assign(pumpkin, 65, 5920, fields.talent);
    assign(pumpkin, 64, 3, 57994);
    assign(pumpkin, 64, 64701, 57995);
    assign(pumpkin, 64, 2, 57996);
    assign(pumpkin, 64, 60303, 57995, 1);
    assign(pumpkin, 64, 1, 57996, 1);
    assign(pumpkin, 64, 63991, 57995, 2);
    assign(pumpkin, 64, 1, 57996, 2);
    assign(pumpkin, 65, 15, 57997, 2);
    assign(pumpkin, 64, 63801, fields.document);
    pumpkin.push_back(60);
    auto facts = decode(pumpkin);
    assert(facts && facts->product == 65005 && facts->talent == 2 && facts->document == 63801);
    pumpkin.pop_back();
    assert(!decode(pumpkin)); // Missing return cannot fall through as a complete declaration.
    pumpkin.push_back(61);
    assert(!decode(pumpkin)); // No calls.

    std::vector<unsigned char> alchemy;
    assign(alchemy, 64, 66865, fields.product);
    assign(alchemy, 65, 70000, fields.talent);
    assign(alchemy, 64, 61835, fields.document);
    alchemy.push_back(60);
    facts = decode(alchemy);
    assert(facts && facts->talent == 0 && facts->document == 61835);
    alchemy[5] = 245; // truncated/misaligned array assignment must fail safely
    assert(!decode(alchemy));
    std::vector<unsigned char> smith;
    assign(smith, 64, 51, fields.product);
    encode(smith, 64, 2); encode(smith, 65, 5920);
    smith.push_back(2); // 2 * static recipe talent id.
    encode(smith, 65, fields.talent);
    smith.push_back(9);
    assign(smith, 64, 52, fields.document);
    smith.push_back(60);
    facts = decode(smith);
    assert(facts && facts->talent == 4);
    smith[0] = 75;
    assert(!decode(smith)); // No branches.
}
