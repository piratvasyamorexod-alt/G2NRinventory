#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace InventorySearch {

// Gothic item names in the Russian localization use Windows-1251, independently
// of the system ANSI locale. Keep a single-byte query for the engine font.
inline unsigned char Fold(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    if (c >= 0xC0 && c <= 0xDF) c += 0x20;
    return c == 0xA8 || c == 0xB8 ? 0xE5 : c; // Ё/ё are searchable as е.
}

inline std::string_view Trim(std::string_view query) {
    const auto first = query.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view{}
        : query.substr(first, query.find_last_not_of(' ') - first + 1);
}

inline bool Matches(std::string_view name, std::string_view query) {
    return query.empty() || std::search(name.begin(), name.end(), query.begin(), query.end(),
        [](unsigned char a, unsigned char b) { return Fold(a) == Fold(b); }) != name.end();
}

// Separate query storage for each trade pane, never a shared global filter.
class PairQueries {
    std::array<std::string, 2> queries{};
public:
    const std::string& Text(int side) const { return queries.at(side); }
    bool Active(int side) const { return !Trim(Text(side)).empty(); }
    bool Match(int side, std::string_view name) const { return Matches(name, Trim(Text(side))); }
    bool Set(int side, std::string value) {
        auto& current = queries.at(side);
        if (current == value) return false;
        current = std::move(value);
        return true;
    }
};

} // namespace InventorySearch
