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

void CoverCursorVisibility() {
    InventoryMouse::CursorVisibilityLease lease;
    int count = -1;
    auto show = [&](bool visible) { return visible ? ++count : --count; };
    assert(lease.Reveal(show) && count == 0);
    for (int i = 0; i < 10; ++i) {
        --count; // a renderer hides the cursor again
        assert(lease.Reveal(show) && count == 0);
    }
    lease.Release(show);
    assert(count == -1); // no accumulated hides
    count = 2;
    assert(lease.Reveal(show) && count == 2);
    lease.Release(show);
    assert(count == 2);
    count = -3;
    assert(lease.Reveal(show) && count == 0);
    lease.Release(show);
    assert(count == -3);
    count = -1;
    assert(lease.Reveal(show) && count == 0);
    --count; // already hidden on exit
    lease.Release(show);
    assert(count == -1);
    count = -30;
    assert(!lease.Reveal(show) && count == -30); // bound retry + rollback
    lease.Release(show);
    assert(count == -30);
}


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

static_assert(FindNativeHeadProp("ITAR_ROD")->item == "ITAR_ROD");
static_assert(!FindNativeHeadProp("ITAR_SCROLL")->weapon);
static_assert(!FindNativeHeadProp("ITAR_SAW")->weapon);
static_assert(!FindNativeHeadProp("ITAR_KNIFE")->weapon);
static_assert(std::string_view(FindNativeHeadProp("ITAR_ART_NORMAL")->mesh) == "NOTHING.3DS");
static_assert(FindNativeHeadProp("ITAR_WS_H_HELMET")->weapon);
static_assert(!FindNativeHeadProp("ITAR_ART_SWORD"));
static_assert(!FindNativeHeadProp("ITAR_GUARD_HELMET"));
static_assert(!ScriptedScene(0, 0, 0, false, false));
static_assert(ScriptedScene(1, 0, 0, false, false));
static_assert(ScriptedScene(0, 1, 0, false, false));
static_assert(ScriptedScene(0, 0, 1, true, true));
static_assert(ScriptedScene(0, 0, 2, true, true));
static_assert(!ScriptedScene(0, 0, 2, false, true)); // stale Q306 phase
static_assert(!ScriptedScene(0, 0, 2, true, false)); // no Archolos camera
static_assert(!ScriptedScene(0, 0, 3, true, true)); // unknown phase
static_assert(AvailablePackedStock(8, 3) == 5);
static_assert(AvailablePackedStock(3, 3) == 0);
static_assert(AvailablePackedStock(1, 3) == 0);

void CoverPackedPreviews() {
    // Reported save: F2/F5/F8/F10 are packed, F9 has a live equipped model.
    constexpr std::array<int, 10> ids{-1, 202, -1, -1, 205, -1, -1, 208, 209, 210};
    constexpr std::array<int, 10> amounts{0, 7, 0, 0, 49, 0, 0, 81, 0, 1};
    constexpr std::array<bool, 10> models{false, false, false, false, false, false, false, false, true, false};
    for (unsigned i = 0; i < ids.size(); ++i)
        assert(NeedsPackedPreview(ids[i], models[i], amounts[i], 0) == (amounts[i] > 0));
    assert(!NeedsPackedPreview(205, true, 49, 0));
    assert(!NeedsPackedPreview(205, false, 49, 49));
    assert(!NeedsPackedPreview(-1, false, 49, 0));

    std::vector<std::pair<std::string_view, int>> records;
    const auto visit = [&](std::string_view name, int count) {
        records.emplace_back(name, count);
        return name != "ITMIS_MISSING";
    };
    assert(VisitPlainPack("ITPO_HEALTH:7,ITFO_BREAD:49,ITRW_ARROW:81,ITMI_RING:1", visit));
    assert(records.size() == 4 && records[0].second == 7 && records[2].second == 81);
    assert(!VisitPlainPack("ITPO_HEALTH:7,ITMI_RING:1E", visit));
    assert(!VisitPlainPack("ITPO_HEALTH:7,ITMI_RING:-1", visit));
    assert(VisitPlainPack("ITPO_HEALTH:2147483647", visit));
    assert(!VisitPlainPack("ITPO_HEALTH:2147483648", visit));
    assert(!VisitPlainPack("ITPO_HEALTH:0", visit));
    assert(!VisitPlainPack("ITPO_HEALTH:1,", visit));
    assert(!VisitPlainPack("ITMIS_MISSING:1", visit));

    PackedPreviewDelay delay;
    assert(!delay.CheckOnce(100)); // first safe post-native poll
    assert(!delay.CheckOnce(110));
    delay.Defer(); // focus loss, parser callback, trade, loading, etc.
    assert(!delay.CheckOnce(1000));
    assert(!delay.CheckOnce(1023));
    assert(delay.CheckOnce(1024)); // a single native unpack can fill all four
    assert(!delay.CheckOnce(2000));
    delay.Defer();
    assert(!delay.CheckOnce(3000)); // same pack epoch does not retry
    delay = {}; // entering a new save/pack epoch
    assert(!delay.CheckOnce(3001));
    assert(delay.CheckOnce(3025));

    const unsigned char setFlag[] = {65, 10, 0, 0, 0, 65, 20, 0, 0, 0, 9, 60};
    assert(RecognizesUnpackFlag(setFlag, sizeof setFlag, 10, 20));
    assert(!RecognizesUnpackFlag(setFlag, sizeof setFlag, 11, 20));
    assert(!RecognizesUnpackFlag(setFlag, sizeof setFlag - 1, 10, 20));
}

void CoverNativeLockPredicate() {
    // Exact 2.0.1 predicate shape, deliberately shifted VM addresses and IDs.
    const std::uint32_t start = 3;
    std::vector<unsigned char> code(start, 0);
    const auto push = [&](unsigned char op, std::uint32_t word) {
        code.push_back(op);
        for (unsigned shift = 0; shift < 32; shift += 8)
            code.push_back(static_cast<unsigned char>(word >> shift));
    };
    for (const int flag : {30, 40}) {
        push(65, 10); // true
        push(65, flag);
        code.push_back(16); // EQ
        push(76, static_cast<std::uint32_t>(code.size() + 11));
        push(65, 20); // false
        code.push_back(60); // RETURN
    }
    push(65, 10);
    code.push_back(60);
    assert(RecognizesInventoryLock(code.data(), code.size(), start, 10, 20, 30, 40));
    assert(!RecognizesInventoryLock(code.data(), code.size() - 1, start, 10, 20, 30, 40));
    assert(!RecognizesInventoryLock(code.data(), code.size(), start, 10, 20, 30, 50));
    assert(!RecognizesInventoryLock(code.data(), code.size(), start, 10, 20, -1, 40));
    code[start + 12] ^= 1; // wrong target
    assert(!RecognizesInventoryLock(code.data(), code.size(), start, 10, 20, 30, 40));
}

int main() {
    CoverCursorVisibility();
    CoverNativeLockPredicate();
    CoverPackedPreviews();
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
