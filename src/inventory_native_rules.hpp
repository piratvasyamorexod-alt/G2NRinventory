#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
#include <cstdint>
#include <optional>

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
