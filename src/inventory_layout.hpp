#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace InventoryLayout {

inline constexpr int HotbarSlots = 10;
enum class Category { Recent, All, Weapons, Armor, Ammo, Magic, Potions, Supplies, Documents, Other, Sale, Jewelry, Count };

inline constexpr std::array<Category, static_cast<int>(Category::Count)> CategoryDisplayOrder{
    Category::Recent, Category::All, Category::Weapons, Category::Armor, Category::Ammo, Category::Magic,
    Category::Jewelry, Category::Potions, Category::Supplies, Category::Documents, Category::Other, Category::Sale
};

inline Category NextCategory(Category current) {
    const auto index = std::find(CategoryDisplayOrder.begin(), CategoryDisplayOrder.end(), current)
        - CategoryDisplayOrder.begin();
    return CategoryDisplayOrder[(index + 1) % CategoryDisplayOrder.size()];
}

inline std::string FormatGold(std::int64_t amount) {
    auto digits = std::to_string(amount);
    const std::size_t firstDigit = amount < 0 ? 1 : 0;
    for (auto end = digits.size(); end > firstDigit + 3;) {
        end -= 3;
        digits.insert(end, 1, ' ');
    }
    return digits;
}

struct Box {
    int x = 0, y = 0, width = 0, height = 0;
    int Right() const { return x + width; }
    int Bottom() const { return y + height; }
    bool Hit(int px, int py) const { return x <= px && px < Right() && y <= py && py < Bottom(); }
};

struct PairHeader {
    Box close, takeAll;
    int ruleY, tabsTop, extraHeight;
    bool titlesAboveRule;

    Box Title(Box grid, int lineHeight, bool hero, int walletReserve = 0) const {
        if (!titlesAboveRule) return {grid.x, ruleY + 5, grid.width, lineHeight};
        const int y = close.y + (close.height - lineHeight) / 2;
        const int width = hero ? std::clamp(close.x - grid.x - walletReserve - 8, 0, grid.width) : grid.width;
        return {grid.x, y, width, lineHeight};
    }

    void MoveDown(int offset) {
        close.y += offset;
        takeAll.y += offset;
        ruleY += offset;
        tabsTop += offset;
    }
};

inline PairHeader PlacePairHeader(Box panel, int padding, int lineHeight, int leftGridWidth,
                                  std::optional<int> takeAllWidth, bool trading = false) {
    const bool titlesAboveRule = takeAllWidth.has_value() || trading;
    const int topInset = padding + (titlesAboveRule ? (std::max)(6, padding / 2) : 0);
    const int height = lineHeight + (takeAllWidth ? 4 : 0);
    const int gap = titlesAboveRule ? (std::max)(4, padding / 2) : 0;
    const int closeWidth = lineHeight + 8;
    const Box close{panel.Right() - padding - closeWidth, panel.y + topInset, closeWidth, height};
    const int ruleY = close.Bottom() + gap;
    const int tabsTop = ruleY + padding + (trading ? 0 : lineHeight);
    Box takeAll;
    if (takeAllWidth) {
        const int width = (std::min)(*takeAllWidth, leftGridWidth);
        const int left = panel.x + padding + (leftGridWidth - width) / 2;
        const int top = ruleY + 1 + (tabsTop - ruleY - 1 - height) / 2;
        takeAll = {left, top, width, height};
    }
    return {close, takeAll, ruleY, tabsTop, tabsTop - panel.y - 2 * (lineHeight + padding), titlesAboveRule};
}

struct HotbarLayout {
    Box bounds;
    int cellSize, gap, inset;

    Box Cell(int index) const {
        return {bounds.x + inset + index * (cellSize + gap), bounds.y + inset, cellSize, cellSize};
    }

    int Hit(int x, int y) const {
        for (int i = 0; i < HotbarSlots; ++i) if (Cell(i).Hit(x, y)) return i;
        return -1;
    }
};

inline HotbarLayout PlaceHotbar(int width, int height) {
    const int gap = std::clamp(height / 450, 2, 4);
    const int inset = 2 * gap;
    const int maxSize = (width - 2 * inset - (HotbarSlots + 1) * gap) / HotbarSlots;
    const int size = (std::min)(maxSize, std::clamp(height / 18, 35, 72));
    const int barWidth = HotbarSlots * size + (HotbarSlots - 1) * gap + 2 * inset;
    const int barHeight = size + 2 * inset;
    const int bottomMargin = std::clamp(height / 60, 8, 28);
    return {{(width - barWidth) / 2, height - bottomMargin - barHeight, barWidth, barHeight}, size, gap, inset};
}

// Gameplay displays only occupied/bound slots in two small groups. Reserve
// the full editable F-row exclusively for inventory; it never reflows when
// the player drags or assigns an item.
struct CompactHotbarLayout {
    std::array<Box, HotbarSlots> native{}, function{};
    int cellSize = 0, gap = 0, labelHeight = 0;
    bool stacked = false;

    Box Label(Box cell) const { return {cell.x, cell.Bottom() + 1, cell.width, labelHeight - 1}; }
};

inline CompactHotbarLayout PlaceCompactHotbar(int width, int height, int nativeCount, int functionCount,
                                               int fontHeight = 0) {
    CompactHotbarLayout result;
    nativeCount = std::clamp(nativeCount, 0, HotbarSlots);
    functionCount = std::clamp(functionCount, 0, HotbarSlots);
    if (nativeCount + functionCount == 0) return result;
    const int gap = std::clamp(height / 360, 2, 4);
    const int groupGap = 4 * gap;
    const int margin = std::clamp(height / 80, 8, 24);
    const int desired = std::clamp((height * 56 + 540) / 1080, 32, 88);
    const int labelHeight = (std::max)(fontHeight + 3, std::clamp(height / 54, 14, 30));
    const int available = width - 2 * margin;
    const int total = nativeCount + functionCount;
    const int extra = nativeCount && functionCount ? groupGap : 0;
    const int gaps = ((std::max)(0, nativeCount - 1) + (std::max)(0, functionCount - 1)) * gap + extra;
    const int oneRowSize = (available - gaps) / total;
    // At the minimum supported resolution, wrap only if a single strip
    // would be too small to read. Both groups remain in physical-key order.
    result.stacked = nativeCount && functionCount && oneRowSize < 32;
    const int largestGroup = (std::max)(nativeCount, functionCount);
    const int maxSize = result.stacked ? (available - (largestGroup - 1) * gap) / largestGroup : oneRowSize;
    const int size = (std::min)(desired, maxSize);
    if (size <= 12) return result;
    result.cellSize = size;
    result.gap = gap;
    result.labelHeight = labelHeight;
    auto span = [size, gap](int count) { return count ? count * size + (count - 1) * gap : 0; };
    const int nativeWidth = span(nativeCount), functionWidth = span(functionCount);
    const int bottom = height - margin - labelHeight - size;
    const int left = (width - nativeWidth - functionWidth - extra) / 2;
    const int nativeX = result.stacked ? (width - nativeWidth) / 2 : left;
    const int fnX = result.stacked ? (width - functionWidth) / 2 : left + nativeWidth + extra;
    const int nativeY = result.stacked ? bottom - size - labelHeight - gap : bottom;
    for (int i = 0; i < nativeCount; ++i) result.native[i] = {nativeX + i * (size + gap), nativeY, size, size};
    for (int i = 0; i < functionCount; ++i) result.function[i] = {fnX + i * (size + gap), bottom, size, size};
    return result;
}

// Native magic-book keys 1..7 correspond to physical digits 4..0, not to
// spell IDs or the order of inventory items. Slot 3 recalls the last spell.
inline constexpr int NativeDigit(int slot) { return (slot + 1) % 10; }
inline constexpr int NativeSpellKey(int slot) { return slot >= 3 && slot < HotbarSlots ? slot - 2 : 0; }

struct HelpCard {
    Box frame, close, body, version;
    int rows;
};

inline int HelpCardWidth(int screenWidth, int padding) {
    return (std::min)(620, screenWidth - 2 * padding);
}

inline HelpCard PlaceHelpCard(int screenWidth, int screenHeight, int padding, int lineHeight, int lineCount) {
    const int bottom = PlaceHotbar(screenWidth, screenHeight).bounds.y;
    const int width = HelpCardWidth(screenWidth, padding);
    const int rows = std::clamp((bottom - 6 * padding) / lineHeight - 2, 0, lineCount);
    const int height = 4 * padding + (rows + 2) * lineHeight;
    const Box frame{(screenWidth - width) / 2, (bottom - height) / 2, width, height};
    const int innerWidth = width - 2 * padding;
    const Box close{frame.Right() - padding - lineHeight, frame.y + padding, lineHeight, lineHeight};
    const Box body{frame.x + padding, close.Bottom() + padding, innerWidth, rows * lineHeight};
    const Box version{body.x, body.Bottom() + padding, innerWidth, lineHeight};
    return {frame, close, body, version, rows};
}

class PointerMotion {
    int originX, originY;
    int distanceX = 0, distanceY = 0;

public:
    PointerMotion(int x, int y) : originX(x), originY(y) {}

    void Extend(int x, int y) {
        distanceX = (std::max)(distanceX, std::abs(x - originX));
        distanceY = (std::max)(distanceY, std::abs(y - originY));
    }

    bool MovedBy(int thresholdX, int thresholdY) const {
        return distanceX >= thresholdX || distanceY >= thresholdY;
    }
};

struct FittedTabs {
    std::array<Box, static_cast<int>(Category::Count)> cells{};
    int height = 0;

    std::optional<Category> Hit(int x, int y) const {
        for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
            if (cells[i].Hit(x, y)) return static_cast<Category>(i);
        }
        return std::nullopt;
    }

    void MoveBy(int dx, int dy) {
        for (auto& cell : cells) {
            cell.x += dx;
            cell.y += dy;
        }
    }
};

inline FittedTabs FitCategoryTabs(int width, int rowHeight, bool hero) {
    const int first = hero ? 0 : 1;
    const int end = static_cast<int>(CategoryDisplayOrder.size()) - (hero ? 0 : 1);
    const int count = end - first;
    FittedTabs tabs;
    tabs.height = rowHeight;
    for (int i = 0; i < count; ++i) {
        const int left = width * i / count;
        const auto category = CategoryDisplayOrder[first + i];
        tabs.cells[static_cast<int>(category)] = {left, 0, width * (i + 1) / count - left, rowHeight};
    }
    return tabs;
}

inline int PairTabBandHeight(int paneWidth, int rowHeight) {
    // Keep the grid footprint on narrow two-pane windows that previously wrapped the tabs.
    constexpr int previousHeroTabs = static_cast<int>(Category::Sale) + 1;
    const int oldColumns = std::clamp(paneWidth / rowHeight, 1, previousHeroTabs);
    return rowHeight * ((previousHeroTabs + oldColumns - 1) / oldColumns);
}

struct Entry {
    int nativeIndex;
    Category category;
    int damage;
    int recentRank = -1;
    int quantity = 0;
};

inline int AllocateSale(int amount, int& reserved) {
    const int sale = (std::min)(amount, reserved);
    reserved -= sale;
    return sale;
}

inline int QuantityFromText(std::string_view digits, int maximum) {
    std::int64_t quantity = 0;
    for (const char digit : digits) {
        if (digit < '0' || digit > '9') break;
        quantity = quantity * 10 + digit - '0';
        if (quantity >= maximum) return maximum;
    }
    return (std::max)(1, static_cast<int>(quantity));
}

inline int QuantityAt(Box slider, int x, int maximum) {
    const int span = (std::max)(1, slider.width - 1);
    const auto offset = static_cast<std::int64_t>(std::clamp(x - slider.x, 0, span));
    return 1 + static_cast<int>((offset * (maximum - 1) + span / 2) / span);
}

inline int QuantityPosition(Box slider, int quantity, int maximum) {
    if (maximum <= 1) return slider.x;
    const auto span = static_cast<std::int64_t>((std::max)(0, slider.width - 1));
    return slider.x + static_cast<int>(((quantity - 1) * span + (maximum - 1) / 2) / (maximum - 1));
}

inline constexpr int QuantityThumbHalfWidth = 3;

inline Box QuantityThumb(Box slider, int position) {
    return {position - QuantityThumbHalfWidth, slider.y + slider.height / 2 - 7,
            2 * QuantityThumbHalfWidth + 1, 14};
}

inline Box QuantitySliderHitArea(Box slider) {
    // The thumb is centered on the track endpoints and protrudes on both sides.
    constexpr int padding = QuantityThumbHalfWidth + 4;
    return {slider.x - padding, slider.y, slider.width + 2 * padding, slider.height};
}

inline bool ComesBefore(const Entry& a, const Entry& b, Category view) {
    if (view == Category::Recent) return a.recentRank < b.recentRank;
    if (a.category != b.category) return a.category < b.category;
    return a.category == Category::Weapons && a.damage > b.damage;
}

inline void Sort(std::vector<Entry>& entries, Category category = Category::All) {
    std::stable_sort(entries.begin(), entries.end(), [category](const Entry& a, const Entry& b) {
        return ComesBefore(a, b, category);
    });
}

struct Grid {
    Box area;
    int columns = 1, rows = 1, gap = 0, size = 1;

    int LastRow(int count) const {
        return (std::max)(0, (count + columns - 1) / columns - rows);
    }

    Box Cell(int slot) const {
        return {area.x + slot % columns * (size + gap), area.y + slot / columns * (size + gap), size, size};
    }

    int ItemAt(int x, int y, int firstRow, int count) const {
        if (!area.Hit(x, y)) return -1;
        const int dx = x - area.x, dy = y - area.y;
        const int col = dx / (size + gap), row = dy / (size + gap);
        if (col >= columns || row >= rows || dx % (size + gap) >= size || dy % (size + gap) >= size) return -1;
        const int index = (row + firstRow) * columns + col;
        return index < count ? index : -1;
    }
};

inline Grid MakeGrid(Box available, int target, int gap) {
    const int columns = std::clamp((available.width + gap) / (target + gap), 4, 7);
    const int size = (available.width - gap * (columns - 1)) / columns;
    const int rows = (std::max)(1, (available.height + gap) / (size + gap));
    return {{available.x, available.y, columns * (size + gap) - gap, rows * (size + gap) - gap},
            columns, rows, gap, size};
}

inline Box PlacePanel(int screenWidth, int screenHeight, int width, int height, int margin) {
    return {screenWidth - width - margin, (screenHeight - height) / 2, width, height};
}

inline Box PlaceTooltip(Box viewport, int x, int y, int width, int height, int gap) {
    const int maxX = viewport.Right() - width, maxY = viewport.Bottom() - height;
    return {std::clamp(x + gap <= maxX ? x + gap : x - gap - width, viewport.x, maxX),
            std::clamp(y + gap <= maxY ? y + gap : y - gap - height, viewport.y, maxY), width, height};
}

}  // namespace InventoryLayout
