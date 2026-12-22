#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
#include <cstdint>
#include <optional>
#include <string_view>

namespace InventoryNative {

struct CategoryModes {
    int g1 = 0;
    int active = 0;
    constexpr bool IsAll() const { return g1 == 0 && active == 0; }
};

inline CategoryModes RestoreCategoryModes(CategoryModes saved, CategoryModes observed) {
    const int g1 = observed.g1 ? observed.g1 : saved.g1;
    const int active = observed.active ? observed.active : saved.active;
    return {g1, (std::max)(g1, active)};
}

inline bool CanOverlay(bool canonicalHeroList, std::optional<int> category, bool requiresNative = false) {
    return canonicalHeroList && !category.value_or(0) && !requiresNative;
}

inline bool ReadIndex(int index, unsigned size) {
    return index > 0 && static_cast<unsigned>(index) < size;
}

inline int ConfirmOne(bool incoming, std::int64_t heroDelta, int sourceDecrease, bool nativeReplacement) {
    if (incoming ? heroDelta > 0 : heroDelta < 0) return 1;
    return incoming && sourceDecrease == 1 && nativeReplacement ? 1 : 0;
}

// A script can atomically replace all copies of an item by removing and
// recreating the same instance while updating its effects. Wait until the
// native script has returned before deciding whether this was new stock.
struct RebuiltStock {
    int before;
    bool inserted = false;
    constexpr bool IsAcquisition(int after) const { return inserted && after > before; }
};

// Stock Archolos uses the equipment slots for borrowed cutscene props.
struct HeadProp {
    std::string_view item;
    const char* scene;
    const char* mesh;
    bool weapon = false;
};

inline constexpr std::array<HeadProp, 6> NativeHeadProps{{
    {"ITAR_ROD", "DIA_KURT_Q108_FISHINGTIME_INFO", "KM_fishing_rod_01.3ds"},
    {"ITAR_SCROLL", "DIA_GUMBERT_SQ127_FINISH_YES", "ItWr_Scroll_01.3DS"},
    {"ITAR_SAW", "SQ419_WOODCUTTINGCUTSCENE_START", "ITMI_SAW.3ds"},
    {"ITAR_KNIFE", "SQ419_TANNINGCUTSCENE_START", "KM_ItMw_Knife_01.3ds"},
    {"ITAR_ART_NORMAL", "GHOSTPREPARETOSHOOT", "NOTHING.3DS"},
    {"ITAR_WS_H_HELMET", "Q603_NOVIZE_FINISH_APPLY", "ITAR_WS_H_HELMET.3DS", true}
}};

inline constexpr const HeadProp* FindNativeHeadProp(std::string_view name) {
    for (const auto& prop : NativeHeadProps) {
        if (prop.item == name) return &prop;
    }
    return nullptr;
}

// Verify the known side-effect-free Archolos predicate, not just its name.
// No parser/VM calls or runtime writes. Unknown predicates remain native.
inline bool RecognizesInventoryLock(const unsigned char* code, std::size_t size, std::uint32_t start,
                                    int truth, int falsity, int fistFight, int lockInventory) {
    constexpr unsigned Return = 60, PushVar = 65, Equal = 16, BranchZero = 76;
    constexpr std::uint32_t testSize = 22;
    if (!code || truth < 0 || falsity < 0 || fistFight < 0 || lockInventory < 0
        || start > size || size - start < 2 * testSize + 6
        || start > (std::numeric_limits<std::uint32_t>::max)() - 2 * testSize) return false;
    std::size_t at = start;
    const auto byte = [&](unsigned op) { return code[at++] == op; };
    const auto operand = [&](unsigned op, std::uint32_t expected) {
        if (!byte(op)) return false;
        std::uint32_t value;
        std::memcpy(&value, code + at, sizeof value); // little endian ZenGin VM
        at += sizeof value;
        return value == expected;
    };
    const auto test = [&](int flag, std::uint32_t next) {
        return operand(PushVar, truth) && operand(PushVar, flag) && byte(Equal)
            && operand(BranchZero, next) && operand(PushVar, falsity) && byte(Return);
    };
    return test(fistFight, start + testSize) && test(lockInventory, start + 2 * testSize)
        && operand(PushVar, truth) && byte(Return);
}

inline constexpr bool ScriptedScene(int camera, int finalBoards, int specialPhase, bool playing, bool tracked) {
    return camera != 0 || finalBoards != 0 || ((specialPhase == 1 || specialPhase == 2) && playing && tracked);
}

inline constexpr int AvailablePackedStock(int count, int remainingReservation) {
    return count > remainingReservation && remainingReservation >= 0 ? count - remainingReservation : 0;
}

inline constexpr bool NeedsPackedPreview(int id, bool liveModel, int packed, int remainingReservation) {
    return id >= 0 && !liveModel && AvailablePackedStock(packed, remainingReservation) > 0;
}

// The stock archive writes INSTANCE:amount records separated by commas.
inline constexpr std::size_t MaxPlainPackBytes = 256 * 1024;
template<class Visit>
bool VisitPlainPack(std::string_view pack, Visit visit) {
    if (pack.empty() || pack.size() > MaxPlainPackBytes) return false;
    for (unsigned records = 0;; ++records) {
        const auto comma = pack.find(',');
        const auto record = pack.substr(0, comma);
        const auto colon = record.find(':');
        if (records == 4096 || colon == 0 || colon == std::string_view::npos || colon + 1 == record.size()) return false;
        const auto name = record.substr(0, colon);
        if (!((name.front() >= 'A' && name.front() <= 'Z') || (name.front() >= 'a' && name.front() <= 'z')
            || name.front() == '_')) return false;
        for (const char c : name) {
            if (!(c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                || (c >= '0' && c <= '9'))) return false;
        }
        int count = 0;
        for (const char c : record.substr(colon + 1)) {
            // In particular reject a trailing E, which silently equips the item.
            if (c < '0' || c > '9' || count > ((std::numeric_limits<int>::max)() - (c - '0')) / 10) return false;
            count = count * 10 + (c - '0');
        }
        if (!count || !visit(name, count)) return false;
        if (comma == std::string_view::npos) return true;
        pack.remove_prefix(comma + 1);
    }
}

struct PackedPreviewDelay {
    std::optional<std::uint64_t> stableSince;
    bool checked = false;

    void Defer() { stableSince.reset(); }

    bool CheckOnce(std::uint64_t now) {
        if (checked) return false;
        if (!stableSince) stableSince = now;
        if (now - *stableSince < 24) return false;
        checked = true;
        return true;
    }
};

// The exact Archolos unpack begin/end scripts only assign one int; do not
// invoke script functions to test them or trust their names alone.
inline bool RecognizesUnpackFlag(const unsigned char* code, std::size_t size, int value, int flag) {
    if (!code || size < 12 || value < 0 || flag < 0
        || code[0] != 65 || code[5] != 65 || code[10] != 9 || code[11] != 60) return false;
    int actualValue, actualFlag;
    std::memcpy(&actualValue, code + 1, sizeof actualValue);
    std::memcpy(&actualFlag, code + 6, sizeof actualFlag);
    return actualValue == value && actualFlag == flag;
}

struct RecipeFields {
    int product, talent, document;
};

struct RecipeFacts {
    int product = -1;
    int talent = -1;
    int document = -1;
};

// Read literal fields of a C_RECIPE declaration. This is intentionally not an
// interpreter: no calls, jumps, parser mutation, object creation or class data
// reads. If a pack computes fields dynamically, ordinary tooltip text is safer.
template<class ReadConstant, class IsField>
std::optional<RecipeFacts> ReadRecipe(const unsigned char* code, std::size_t length,
                                    RecipeFields fields, ReadConstant constant, IsField isField) {
    constexpr unsigned MoveInt = 9, MoveString = 70, Return = 60,
        PushInt = 64, PushVar = 65, PushArrayVar = 245;
    length = (std::min)(length, std::size_t{1024});
    if (!code) return std::nullopt;
    struct Token {
        int value;
        bool variable;
        bool scalar;
    };
    std::array<Token, 8> stack{};
    unsigned depth = 0;
    RecipeFacts result;
    const auto number = [&](Token operand) {
        return operand.variable
            ? (operand.scalar ? constant(operand.value) : std::nullopt)
            : std::optional<int>{operand.value};
    };
    for (std::size_t at = 0; at < length;) {
        const auto op = code[at++];
        if (op == Return) return depth == 0 && result.product >= 0 && result.document >= 0
            ? std::optional<RecipeFacts>{result} : std::nullopt;
        if (op == PushInt || op == PushVar || op == PushArrayVar) {
            if (depth == stack.size() || length - at < (op == PushArrayVar ? 5u : 4u)) return std::nullopt;
            int value;
            std::memcpy(&value, code + at, sizeof value); // little endian ZenGin VM
            at += op == PushArrayVar ? 5 : 4;
            stack[depth++] = Token{value, op != PushInt, op != PushArrayVar};
        } else if (op == MoveInt || op == MoveString) {
            if (depth != 2 || !stack[1].variable || !isField(stack[1].value)) return std::nullopt;
            const auto dest = stack[1];
            if (dest.value == fields.product || dest.value == fields.talent || dest.value == fields.document) {
                if (op != MoveInt || !dest.scalar) return std::nullopt;
                const auto value = number(stack[0]);
                if (!value) return std::nullopt;
                if (dest.value == fields.product) result.product = *value;
                if (dest.value == fields.talent) result.talent = *value;
                if (dest.value == fields.document) result.document = *value;
            }
            depth = 0;
        } else if (op <= 2 && depth >= 2) {
            const auto lhs = number(stack[--depth]);
            const auto rhs = number(stack[depth - 1]);
            if (!lhs || !rhs) return std::nullopt;
            const std::int64_t left = *lhs, right = *rhs;
            const auto value = op == 0 ? left + right : op == 1 ? left - right : left * right;
            if (value < (std::numeric_limits<int>::min)() || value > (std::numeric_limits<int>::max)()) return std::nullopt;
            stack[depth - 1] = Token{static_cast<int>(value), false, true};
        } else return std::nullopt;
    }
    return std::nullopt;
}

} // namespace InventoryNative
