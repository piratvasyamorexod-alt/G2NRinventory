#pragma once

#include "inventory_layout.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string_view>

namespace InventoryTrade {

inline constexpr std::uint64_t TransferFlightMs = 280;

enum class TransferResult { Completed, Interrupted, Cancelled };

inline bool ShowTransferFlight(TransferResult result, std::int64_t received, InventoryLayout::Box source) {
    return result != TransferResult::Cancelled && received > 0 && source.width > 0 && source.height > 0;
}

inline InventoryLayout::Box TransferFlightOrigin(const InventoryLayout::Grid& grid, int firstRow,
    int index, bool bulk, int hidden = 0) {
    if (index < 0) {
        // Use the top edge of the source pane for stacks hidden by the active category.
        return bulk ? grid.Cell(grid.columns - 1 - hidden % grid.columns) : InventoryLayout::Box{};
    }
    const int row = index / grid.columns - firstRow;
    if (!bulk && (row < 0 || row >= grid.rows)) return {};
    // Project off-screen rows to the closest visible edge without changing scroll.
    return grid.Cell(std::clamp(row, 0, grid.rows - 1) * grid.columns + index % grid.columns);
}

// A visual hint only: the destination is inside the inventory pane, not a slot.
inline std::optional<InventoryLayout::Box> SampleTransferFlight(InventoryLayout::Box source,
    InventoryLayout::Box destinationPane, InventoryLayout::Box viewport, std::uint64_t elapsed) {
    if (elapsed >= TransferFlightMs || source.width <= 0 || source.height <= 0
        || destinationPane.width <= 0 || destinationPane.height <= 0) return std::nullopt;
    const auto t = static_cast<double>(elapsed) / TransferFlightMs;
    const auto movement = t * t * (3.0 - 2.0 * t);
    const auto shrink = 1.0 - t * t;
    const auto scale = [shrink](int length) {
        return (std::max)(1, static_cast<int>(std::lround(length * shrink)));
    };
    const int width = scale(source.width), height = scale(source.height);
    if (width > viewport.width || height > viewport.height || width < 4 || height < 4)
        return std::nullopt;
    const auto mix = [movement](double a, double b) { return a + (b - a) * movement; };
    const auto x0 = source.x + source.width * 0.5;
    const auto y0 = source.y + source.height * 0.5;
    const auto x1 = destinationPane.x + (std::min)(12, destinationPane.width / 2);
    const auto y1 = destinationPane.y + destinationPane.height * 0.5;
    const auto arc = (std::min)(42.0, source.height * 0.55) * 4.0 * t * (1.0 - t);
    return InventoryLayout::Box{
        std::clamp(static_cast<int>(std::lround(mix(x0, x1) - width * 0.5)), viewport.x, viewport.Right() - width),
        std::clamp(static_cast<int>(std::lround(mix(y0, y1) - arc - height * 0.5)), viewport.y, viewport.Bottom() - height),
        width, height};
}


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
