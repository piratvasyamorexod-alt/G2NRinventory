#pragma once

#include <algorithm>
#include <string_view>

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

} // namespace InventorySearch
