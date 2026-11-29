#pragma once

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string_view>

namespace InventoryTrade {

template<std::size_t Count>
inline std::int64_t ProtectionTotal(const int (&protection)[Count]) {
    // Both averages have the same denominator, so compare their sums exactly.
    return std::accumulate(protection, protection + Count, std::int64_t{0});
}

enum class ProtectionOrder { Lower, Equal, Higher };

template<std::size_t Count>
inline ProtectionOrder CompareProtection(const int (&item)[Count], const int (&equipped)[Count]) {
    const auto current = ProtectionTotal(item), baseline = ProtectionTotal(equipped);
    if (current == baseline) return ProtectionOrder::Equal;
    return current > baseline ? ProtectionOrder::Higher : ProtectionOrder::Lower;
}

inline std::string_view StatLabel(std::string_view text) {
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == text.npos) return {};
    const auto end = text.find_last_not_of(" :\t\r\n");
    return end == text.npos ? std::string_view{} : text.substr(start, end - start + 1);
}

inline bool RepeatsProtection(std::string_view text, int count, int protection, std::string_view label) {
    const auto key = StatLabel(label);
    return count == protection && !key.empty() && StatLabel(text) == key;
}

inline int SalePrice(int value, float multiplier) {
    if (value <= 0 || !std::isfinite(multiplier) || multiplier < 0) return 0;
    const float product = static_cast<float>(static_cast<double>(value) * multiplier);
    const auto rounded = std::nearbyint(static_cast<double>(product));
    if (!std::isfinite(rounded) || rounded > SHRT_MAX) return 0;
    return (std::max)(1, static_cast<int>(rounded));
}

inline int Affordable(int stock, int unitPrice, std::int64_t gold) {
    if (stock <= 0 || unitPrice < 0 || gold < 0) return 0;
    return unitPrice == 0 ? stock : static_cast<int>((std::min)(std::int64_t(stock), gold / unitPrice));
}

} // namespace InventoryTrade
