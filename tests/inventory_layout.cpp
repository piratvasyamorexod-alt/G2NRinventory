#include "../src/inventory_layout.hpp"
#include "../src/inventory_history.hpp"
#include "../src/inventory_search.hpp"
#include "../src/inventory_search_input.hpp"
#include "../src/inventory_trade_rules.hpp"

#include <cassert>
#include <climits>
#include <limits>
#include <sstream>

using namespace InventoryLayout;

int main() {
    {
        using namespace InventoryTrade;
        const Box origin{100, 160, 72, 72}, inventory{500, 60, 400, 272}, screen{0, 0, 1000, 650};
        assert(!ShowTransferFlight(TransferResult::Interrupted, 0, origin));
        assert(!ShowTransferFlight(TransferResult::Cancelled, 3, origin));
        assert(!ShowTransferFlight(TransferResult::Completed, 3, {}));
        assert(ShowTransferFlight(TransferResult::Completed, 3, origin));
        assert(ShowTransferFlight(TransferResult::Interrupted, 2, origin));
        const Grid grid{{100, 160, 300, 148}, 4, 2, 4, 72};
        const auto firstStack = TransferFlightOrigin(grid, 1, 4, true);
        const auto secondStack = TransferFlightOrigin(grid, 1, 5, true);
        assert(firstStack.x == origin.x && firstStack.y == origin.y);
        assert(TransferFlightOrigin(grid, 1, 5, false).x == secondStack.x);
        assert(TransferFlightOrigin(grid, 1, 0, false).width == 0);
        assert(TransferFlightOrigin(grid, 1, 0, true).y == grid.area.y);
        assert(TransferFlightOrigin(grid, 1, 35, true).Bottom() == grid.area.Bottom());
        assert(TransferFlightOrigin(grid, 1, -1, true).Right() == grid.area.Right());
        assert(TransferFlightOrigin(grid, 1, -1, true, 1).x < TransferFlightOrigin(grid, 1, -1, true).x);
        const auto second = SampleTransferFlight(secondStack, inventory, screen, 0);
        assert(second && second->x == secondStack.x && second->x > firstStack.x);
        const auto first = SampleTransferFlight(firstStack, inventory, screen, 0);
        const auto middle = SampleTransferFlight(origin, inventory, screen, TransferFlightMs / 2);
        const auto last = SampleTransferFlight(origin, inventory, screen, TransferFlightMs * 9 / 10);
        assert(first && first->x == origin.x && first->y == origin.y && first->width == origin.width);
        assert(middle && middle->x > first->x && middle->y < first->y && middle->width < first->width);
        assert(last && last->x > middle->x && last->width < middle->width);
        assert(last->x + last->width / 2 >= inventory.x && last->Right() <= inventory.Right());
        const auto otherRow = SampleTransferFlight({origin.x, origin.y + 144, origin.width, origin.height},
            inventory, screen, TransferFlightMs * 9 / 10);
        assert(otherRow && std::abs(otherRow->y - last->y) <= 5);
        assert(!SampleTransferFlight(origin, inventory, screen, TransferFlightMs));
        assert(!SampleTransferFlight(origin, {}, screen, 0));
        const auto top = SampleTransferFlight({0, 0, 72, 72}, {500, 0, 400, 400}, screen, 100);
        assert(top && top->y >= 0 && top->Right() <= screen.Right());
    }

    {
        using InventorySearch::KeyboardCapture;
        constexpr int f = 0x21, enter = 0x1C, another = 0x20, mouse = 524;
        KeyboardCapture capture;
        KeyboardCapture::KeyState raw{};
        KeyboardCapture::Keys physical;
        const auto down = [&](int key, unsigned char) { return physical[key]; };
        const auto drain = [](int) {};
        std::vector<int> text;
        const auto type = [&](int key) { text.push_back(key); };
        capture.Begin();
        raw[f] = raw[another] = raw[enter] = 1;
        physical.set(f).set(another).set(enter);
        int queue[]{f, mouse, another, enter};
        auto withheld = capture.Mask(raw, down, drain);
        assert(!raw[f] && !raw[another] && !raw[enter]);
        assert(capture.FilterQueue(queue, 4, withheld, type) == 1 && queue[0] == mouse);
        assert((text == std::vector<int>{f, another, enter}));
        capture.End(down);
        capture.IgnoreUntilRelease(enter);
        assert(capture.Blocks(f) && capture.Blocks(enter) && !capture.Blocks(mouse));
        capture.BeforePoll(raw);
        assert(raw[f] && raw[enter]);
        physical.reset(f).reset(enter);
        raw[f] = raw[enter] = 0;
        withheld = capture.Mask(raw, down, drain);
        int released[]{f | 0x8000, mouse, enter, 0x22};
        assert(capture.FilterQueue(released, 4, withheld, type) == 2);
        assert(released[0] == mouse && released[1] == 0x22);
        assert(!capture.Blocks(f) && !capture.Blocks(enter) && capture.Blocks(another));
        physical.reset(another);
        capture.Mask(raw, down, drain);
        assert(!capture.IsActive());
    }

    // Strings are engine bytes, not UTF-8: "Рунный шлем" and "ШЛЕМ".
    constexpr std::string_view helmet = "\xD0\xF3\xED\xED\xFB\xE9 \xF8\xEB\xE5\xEC";
    constexpr std::string_view query = "  \xD8\xCB\xC5\xCC  ";
    assert(InventorySearch::Matches(helmet, InventorySearch::Trim(query)));
    assert(InventorySearch::Matches("Rusty Sword", "sWoRd"));
    assert(InventorySearch::Matches("\xC6\xB8\xEB\xF2\xFB\xE9", "\xC6\xC5\xCB")); // Жёлтый / ЖЕЛ
    assert(InventorySearch::Matches("\xA8" "123", "\xE5" "123"));
    assert(!InventorySearch::Matches(helmet, "sword"));
    assert(!InventorySearch::Matches("Bow", "Bows"));
    assert(!InventorySearch::Matches("", "a"));
    assert(InventorySearch::Matches(helmet, InventorySearch::Trim("    ")));
    assert(InventorySearch::Trim("  rusty sword  ") == "rusty sword");
    {
        InventorySearch::PairQueries q;
        assert(q.Match(0, "Rusty Sword") && q.Match(1, "Bow"));
        assert(q.Set(0, "  sword  ") && q.Active(0) && !q.Active(1));
        assert(q.Match(0, "Rusty Sword") && !q.Match(0, "Bow") && q.Match(1, "Bow"));
        assert(q.Set(1, "bow") && q.Match(1, "Bow") && !q.Match(1, "Sword"));
        assert(!q.Match(0, "Bow") && q.Match(0, "Sword"));
        assert(q.Set(0, "") && !q.Active(0) && q.Match(0, "Bow") && q.Active(1));
        assert(!q.Set(1, "bow"));
        assert(q.Set(1, "\xD1\xCC\xCE\xCB\xC0") && q.Match(1, "\xF1\xEC\xEE\xEB\xE0"));
    }
    assert(FormatGold(0) == "0");
    assert(FormatGold(999) == "999");
    assert(FormatGold(1000) == "1 000");
    assert(FormatGold(4467) == "4 467");
    assert(FormatGold(1234567) == "1 234 567");
    assert(FormatGold(std::numeric_limits<std::int64_t>::max()) == "9 223 372 036 854 775 807");
    assert(FormatGold(std::numeric_limits<std::int64_t>::min()) == "-9 223 372 036 854 775 808");

    std::vector<Entry> entries{
        {0, Category::Weapons, 30}, {1, Category::Armor, 999}, {2, Category::Weapons, 70},
        {3, Category::Weapons, 20}, {4, Category::Weapons, 70}, {5, Category::Supplies, 0},
        {6, Category::Ammo, 200}, {7, Category::Weapons, 0},
    };
    Sort(entries);
    const std::vector<int> expected{2, 4, 0, 3, 7, 1, 6, 5};
    for (std::size_t i = 0; i < entries.size(); ++i) assert(entries[i].nativeIndex == expected[i]);

    InventoryHistory::History history;
    history.Acquire(20);
    history.Acquire(21);
    history.Acquire(20);
    assert((history.Recent() == std::vector<int>{20, 21}));
    assert(history.Rank(20) == 0 && history.Rank(21) == 1 && history.Rank(22) == -1);
    std::vector<Entry> recent{{0, Category::Weapons, 90, history.Rank(21)},
                              {1, Category::Supplies, 0, history.Rank(20)}};
    Sort(recent, Category::Recent);
    assert(recent[0].nativeIndex == 1);
    assert(!history.WasRead(20));
    history.MarkRead(20);
    history.MarkRead(20);
    history.Acquire(20);
    assert(history.WasRead(20) && !history.WasRead(21));
    history.SetForSale(20, 15);
    assert(!history.HasHotbar());
    history.SetHotbar(0, 20);
    history.SetHotbar(9, 21);
    history.SetHotbar(10, 22);
    history.SetHotbar(-1, 22);
    assert(history.HasHotbar() && history.Hotbar()[0] == 20 && history.Hotbar()[9] == 21);
    int reserved = history.ForSale(20);
    assert(AllocateSale(4, reserved) == 4);
    assert(AllocateSale(16, reserved) == 11);
    assert(reserved == 0);
    history.SetForSale(21, 2);
    history.CapForSale(21, 1);
    assert(history.ForSale(21) == 1);
    std::stringstream save;
    history.Save(save, [](int instance) { return "IT_TEST_" + std::to_string(instance); });
    save << "R MISSING_SYMBOL\nD MISSING_SYMBOL\nU IT_TEST_21\nO IT_TEST_22\n"
         << "H MISSING_SYMBOL 0\nH IT_TEST_22 10\nH IT_TEST_22 -1\n";
    InventoryHistory::History loaded;
    loaded.Load(save, [](const std::string& name) {
        return name.compare(0, 8, "IT_TEST_") == 0 ? std::stoi(name.substr(8)) + 100 : -1;
    });
    assert((loaded.Recent() == std::vector<int>{120, 121}));
    assert(loaded.WasRead(120) && !loaded.WasRead(121) && !loaded.WasRead(122) && !loaded.WasRead(-1));
    loaded.MarkRead(121);
    assert(loaded.WasRead(121));
    assert(loaded.ForSale(120) == 15 && loaded.ForSale(121) == 1);
    assert(loaded.Hotbar()[0] == 120 && loaded.Hotbar()[9] == 121 && loaded.Hotbar()[8] == -1);
    loaded.SetHotbar(0, -1);
    assert(loaded.Hotbar()[0] == -1 && loaded.HasHotbar());
    loaded.ReconcileSale({{120, 7}});
    assert(loaded.ForSale(120) == 7 && loaded.ForSale(121) == 0);
    loaded.SetForSale(120, 7 - 7);
    assert(!loaded.HasSale());
    std::istringstream previousVersion("G2NRinventory 1\nR HERE\nD HERE\n");
    loaded.Load(previousVersion, [](const std::string&) { return 5; });
    assert(loaded.Rank(5) == 0 && loaded.WasRead(5) && !loaded.HasSale() && !loaded.HasHotbar());
    std::istringstream legacyRecent("G2NRinventory 2\nR LEGACY_DOCUMENT\nS LEGACY_DOCUMENT 1\n");
    loaded.Load(legacyRecent, [](const std::string&) { return 6; });
    assert(loaded.Rank(6) == 0 && !loaded.WasRead(5) && !loaded.WasRead(6) && loaded.ForSale(6) == 1);
    assert(!loaded.GetArmorLook());
    history.SetArmorLook(InventoryHistory::ArmorLook{"HUMAN Body Armor", 2});
    history.SetHelmetLook("ItAr_DJG_Helm.3ds");
    std::stringstream withArmorLook;
    history.Save(withArmorLook, [](int instance) { return "IT_TEST_" + std::to_string(instance); });
    assert(loaded.Load(withArmorLook, [](const std::string&) { return 6; }));
    assert(loaded.GetArmorLook() && loaded.GetArmorLook()->mesh == "HUMAN Body Armor"
        && loaded.GetArmorLook()->texture == 2 && loaded.HasHotbar());
    assert(loaded.GetHelmetLook() == "ItAr_DJG_Helm.3ds");
    std::istringstream baseBody("G2NRinventory 2\nA 0 \"\"\nA 0 \"..\\\\invalid\"\nM \"../invalid.3ds\"\n");
    assert(loaded.Load(baseBody, [](const std::string&) { return -1; }));
    assert(loaded.GetArmorLook() && loaded.GetArmorLook()->mesh.empty());
    assert(!loaded.GetHelmetLook());
    history.SetHelmetLook(std::string{});
    std::stringstream hiddenHelmet;
    history.Save(hiddenHelmet, [](int instance) { return "IT_TEST_" + std::to_string(instance); });
    assert(loaded.Load(hiddenHelmet, [](const std::string&) { return 6; }));
    assert(loaded.GetHelmetLook() && loaded.GetHelmetLook()->empty());
    std::istringstream noAppearance("G2NRinventory 2\n");
    assert(loaded.Load(noAppearance, [](const std::string&) { return -1; }));
    assert(!loaded.GetArmorLook() && !loaded.GetHelmetLook());
    for (int index = 100; index < 200; ++index) history.Acquire(index);
    assert(history.Recent().size() == InventoryHistory::History::MaximumRecent);
    assert(history.Rank(20) == -1 && history.Rank(199) == 0 && history.WasRead(20));

    for (const auto available : {Box{10, 15, 250, 170}, Box{10, 15, 480, 270}, Box{10, 15, 900, 650}}) {
        const auto grid = MakeGrid(available, 95, 4);
        assert(grid.columns >= 4 && grid.columns <= 7);
        assert(grid.area.Right() <= available.Right() && grid.area.Bottom() <= available.Bottom());
        assert(grid.LastRow(0) == 0);
        const int count = grid.columns * (grid.rows + 2) + 1;
        const int firstRow = grid.LastRow(count);
        const auto first = grid.Cell(0);
        assert(grid.ItemAt(first.x, first.y, firstRow, count) == firstRow * grid.columns);
        assert(grid.ItemAt(first.Right(), first.y, firstRow, count) == -1);
        assert(grid.ItemAt(first.x, first.Bottom(), firstRow, count) == -1);
        const auto lastVisible = grid.Cell(grid.columns * (grid.rows - 1));
        assert(grid.ItemAt(lastVisible.x, lastVisible.y, firstRow, count) == count - 1);
        assert(grid.ItemAt(lastVisible.Right() + grid.gap, lastVisible.y, firstRow, count) == -1);
    }

    const Box viewport{1, 1, 1918, 1078};
    const auto panel = PlacePanel(1920, 1080, 591, 780, 26);
    assert(panel.x > 1920 / 2 && panel.Right() == 1920 - 26 && panel.y == 150);
    const auto compact = MakeGrid({0, 0, 557, 680}, 77, 3);
    assert(compact.columns == 7 && compact.rows == 8 && compact.size == 77);

    for (const auto bounds : {Box{14, 61, 452, 238}, Box{442, 162, 1036, 756}, Box{1150, 270, 1549, 1620}}) {
        const int padding = bounds.width < 500 ? 8 : bounds.width < 1100 ? 13 : 20;
        const int paneWidth = (bounds.width - 5 * padding) / 2;
        const int leftGridWidth = paneWidth - 4;
        const Box leftGrid{bounds.x + padding, 0, leftGridWidth, 0};
        const Box rightGrid{leftGrid.x + paneWidth + 3 * padding, 0, leftGridWidth, 0};
        for (const int line : {16, 28, 36}) {
            const auto normal = PlacePairHeader(bounds, padding, line, leftGridWidth, std::nullopt);
            assert(normal.close.y == bounds.y + padding && normal.ruleY == normal.close.Bottom());
            assert(normal.extraHeight == 0 && normal.takeAll.width == 0);
            assert(normal.Title(rightGrid, line, true).y == normal.ruleY + 5);

            const auto loot = PlacePairHeader(bounds, padding, line, leftGridWidth, 139);
            const auto button = loot.takeAll;
            assert(button.width == 139 && button.height == line + 4);
            const int gridCenterTwice = 2 * (bounds.x + padding) + leftGridWidth;
            assert(std::abs(2 * button.x + button.width - gridCenterTwice) <= 1);
            assert(loot.close.Bottom() < loot.ruleY && loot.ruleY < button.y);
            assert(button.Bottom() < loot.tabsTop);
            const auto lootTitle = loot.Title(leftGrid, line, false);
            const auto heroTitle = loot.Title(rightGrid, line, true);
            assert(lootTitle.x == leftGrid.x && lootTitle.Right() == leftGrid.Right());
            assert(heroTitle.x == rightGrid.x && heroTitle.Right() <= loot.close.x - 8);
            assert(lootTitle.y == heroTitle.y && lootTitle.y >= loot.close.y);
            assert(lootTitle.Bottom() <= loot.close.Bottom() && lootTitle.Bottom() < button.y);
            assert(loot.extraHeight == loot.ruleY - normal.ruleY);
            assert(loot.tabsTop == bounds.y + 2 * (line + padding) + loot.extraHeight);
            assert(loot.ruleY + 5 + line <= loot.tabsTop);
            const int footerTop = bounds.Bottom() - 2 * line - padding + loot.extraHeight;
            assert(footerTop + 8 + line <= bounds.Bottom());
            assert(button.Hit(button.x, button.y) && !button.Hit(button.x, button.y - 1));

            constexpr int walletReserve = 110;
            auto trade = PlacePairHeader({bounds.x, 0, bounds.width, 0},
                padding, line, leftGridWidth, std::nullopt, true);
            trade.MoveDown(bounds.y);
            const auto merchant = trade.Title(leftGrid, line, false, walletReserve);
            const auto player = trade.Title(rightGrid, line, true, walletReserve);
            assert(merchant.y == trade.close.y && player.y == merchant.y);
            assert(merchant.width == leftGrid.width && player.width > 0);
            assert(player.Right() + 8 <= trade.close.x - walletReserve);
            assert(merchant.Bottom() < trade.ruleY && trade.tabsTop == trade.ruleY + padding);
            assert(trade.tabsTop == normal.tabsTop + trade.extraHeight && trade.takeAll.width == 0);
        }
    }
    const auto screenshotLoot = PlacePairHeader({440, 158, 1039, 764}, 13, 28, 483, 139);
    assert(screenshotLoot.takeAll.x == 625 && screenshotLoot.takeAll.y == 220);

    for (const auto viewport : {Box{0, 0, 480, 360}, Box{0, 0, 1920, 1080}, Box{0, 0, 3840, 2160}}) {
        const auto bar = PlaceHotbar(viewport.width, viewport.height);
        assert(bar.bounds.x > 0 && bar.bounds.Right() < viewport.width && bar.bounds.Bottom() < viewport.height);
        assert(bar.bounds.y > 3 * viewport.height / 4 && bar.bounds.x == (viewport.width - bar.bounds.width) / 2);
        for (int i = 0; i < HotbarSlots; ++i) {
            const auto cell = bar.Cell(i);
            assert(bar.Hit(cell.x, cell.y) == i && bar.Hit(cell.Right() - 1, cell.Bottom() - 1) == i);
            assert(bar.Hit(cell.Right(), cell.y) == -1);
            assert(NativeDigit(i) == (i + 1) % 10);
            assert(NativeSpellKey(i) == (i < 3 ? 0 : i - 2));
        }
        assert(!FunctionHudVisible(-1, 0) && !FunctionHudVisible(-1, 7));
        assert(!FunctionHudVisible(100, 0) && !FunctionHudVisible(100, -1));
        assert(FunctionHudVisible(100, 1) && FunctionHudVisible(100, 20));
        for (int n = 0; n <= 10; ++n) for (int f = 0; f <= 10; ++f) {
            const auto compact = PlaceCompactHotbar(viewport.width, viewport.height, n, f);
            if (n + f == 0) { assert(compact.cellSize == 0); continue; }
            assert(compact.cellSize >= 32 && compact.cellSize <= 96);
            for (int i = 0; i < n; ++i) {
                const auto cell = compact.native[i];
                assert(cell.x >= 0 && cell.Right() <= viewport.width && cell.Bottom() < viewport.height);
                if (i) assert(cell.x - compact.native[i - 1].Right() == compact.gap);
            }
            for (int i = 0; i < f; ++i) {
                const auto cell = compact.function[i];
                assert(cell.x >= 0 && cell.Right() <= viewport.width && cell.Bottom() < viewport.height);
                if (i) assert(cell.x - compact.function[i - 1].Right() == compact.gap);
            }
            if (n && f) {
                if (compact.stacked) assert(compact.native[0].Bottom() + compact.gap == compact.function[0].y);
                else assert(compact.function[0].x - compact.native[n-1].Right() == 4 * compact.gap
                            && compact.native[0].y == compact.function[0].y);
            }
            if (viewport.width == 1920) assert(!compact.stacked && compact.cellSize == 64);
        }

        const int padding = std::clamp(viewport.height / 80, 8, 16);
        const auto help = PlaceHelpCard(viewport.width, viewport.height, padding, 24, 16);
        assert(help.frame.x >= padding && help.frame.Right() <= viewport.width - padding);
        assert(help.frame.y >= padding && help.frame.Bottom() + padding <= bar.bounds.y);
        assert(help.close.Right() == help.frame.Right() - padding && help.close.Bottom() < help.body.y);
        assert(help.body.Bottom() < help.version.y && help.version.Bottom() + padding == help.frame.Bottom());
        assert(help.body.height == help.rows * 24 && help.rows > 0);
        assert(viewport.height == 360 ? help.rows < 16 : help.rows == 16);
    }
    PointerMotion shortClick(100, 100);
    shortClick.Extend(102, 96);
    shortClick.Extend(98, 104);
    assert(!shortClick.MovedBy(6, 6));

    PointerMotion roundTrip(100, 100);
    roundTrip.Extend(94, 100);
    roundTrip.Extend(100, 100);
    assert(roundTrip.MovedBy(6, 6));
    assert(!roundTrip.MovedBy(7, 6));

    PointerMotion vertical(100, 100);
    vertical.Extend(101, 107);
    vertical.Extend(100, 100);
    assert(vertical.MovedBy(9, 6));
    assert(!vertical.MovedBy(9, 8));

    static_assert(static_cast<int>(Category::Magic) == 5 && static_cast<int>(Category::Sale) == 10);
    assert(NextCategory(Category::Magic) == Category::Jewelry);
    assert(NextCategory(Category::Jewelry) == Category::Potions);
    assert(NextCategory(Category::Sale) == Category::Recent);
    assert(PairTabBandHeight(205, 26) == 52);
    assert(PairTabBandHeight(483, 33) == 33);
    for (const bool hero : {true, false}) {
        for (const auto viewport : {Box{0, 0, 565, 33}, Box{0, 0, 414, 26}, Box{0, 0, 205, 26}}) {
            const int width = viewport.width, rowHeight = viewport.height;
            auto layout = FitCategoryTabs(width, rowHeight, hero);
            assert(layout.height == rowHeight);
            layout.MoveBy(12, 70);
            int covered = 0;
            for (const auto category : CategoryDisplayOrder) {
                const auto cell = layout.cells[static_cast<int>(category)];
                if (!hero && (category == Category::Recent || category == Category::Sale)) {
                    assert(cell.width == 0);
                    continue;
                }
                const int count = hero ? 12 : 10;
                assert(cell.x == 12 + covered && cell.y == 70 && cell.height == rowHeight);
                assert(cell.width >= width / count && cell.width <= (width + count - 1) / count);
                covered += cell.width;
                assert(layout.Hit(cell.x, cell.y) == category);
                assert(layout.Hit(cell.Right() - 1, cell.Bottom() - 1) == category);
            }
            const auto jewelry = layout.cells[static_cast<int>(Category::Jewelry)];
            assert(jewelry.x == layout.cells[static_cast<int>(Category::Magic)].Right());
            assert(jewelry.Right() == layout.cells[static_cast<int>(Category::Potions)].x);
            assert(layout.Hit(12, 70) == (hero ? Category::Recent : Category::All));
            assert(layout.Hit(11 + width, 70) == (hero ? Category::Sale : Category::Other));
            assert(covered == width);
            assert(!layout.Hit(12 + width, 70));
            assert(!layout.Hit(12, 70 + layout.height));
        }
    }

    const auto nearPointer = PlaceTooltip(viewport, 650, 400, 330, 160, 16);
    assert(nearPointer.x == 666 && nearPointer.y == 416);
    const auto nearEdges = PlaceTooltip(viewport, 1915, 1075, 330, 160, 16);
    assert(nearEdges.Right() == 1899 && nearEdges.Bottom() == 1059);
    const auto tall = PlaceTooltip(viewport, 1800, 500, 480, 800, 16);
    assert(tall.Right() == 1784 && tall.y == viewport.y && tall.Bottom() <= viewport.Bottom());

    const Box slider{100, 110, 201, 20};
    assert(QuantityAt(slider, 50, 21) == 1);
    assert(QuantityAt(slider, 200, 21) == 11);
    assert(QuantityAt(slider, 400, 21) == 21);
    assert(QuantityPosition(slider, 11, 21) == 200);
    assert(QuantityPosition(slider, 1, 1) == 100);
    const auto sliderHitArea = QuantitySliderHitArea(slider);
    const auto firstThumb = QuantityThumb(slider, QuantityPosition(slider, 1, 21));
    const auto lastThumb = QuantityThumb(slider, QuantityPosition(slider, 21, 21));
    assert(!slider.Hit(firstThumb.x, firstThumb.y));
    assert(!slider.Hit(lastThumb.Right() - 1, lastThumb.Bottom() - 1));
    assert(sliderHitArea.Hit(firstThumb.x, firstThumb.y));
    assert(sliderHitArea.Hit(lastThumb.Right() - 1, lastThumb.Bottom() - 1));
    assert(sliderHitArea.Hit(firstThumb.x - 1, firstThumb.y));
    assert(sliderHitArea.Hit(lastThumb.Right(), lastThumb.y));
    assert(QuantityAt(slider, firstThumb.x, 21) == 1);
    assert(QuantityAt(slider, lastThumb.Right() - 1, 21) == 21);
    assert(!sliderHitArea.Hit(slider.x, slider.y - 1));
    assert(!sliderHitArea.Hit(slider.x, slider.Bottom()));
    assert(QuantityFromText("15", 20) == 15);
    assert(QuantityFromText("100", 20) == 20);
    assert(QuantityFromText("0", 20) == 1);
    assert(QuantityFromText("9999999999", INT_MAX) == INT_MAX);

    assert(InventoryTrade::SalePrice(100, .3f) == 30);
    assert(InventoryTrade::SalePrice(10, .25f) == 2);
    assert(InventoryTrade::SalePrice(14, .25f) == 4);
    assert(InventoryTrade::SalePrice(1, .1f) == 1);
    assert(InventoryTrade::SalePrice(0, .3f) == 0);
    assert(InventoryTrade::SalePrice(100, std::numeric_limits<float>::infinity()) == 0);
    assert(InventoryTrade::SalePrice(SHRT_MAX, 1.f) == SHRT_MAX);
    assert(InventoryTrade::SalePrice(SHRT_MAX + 1, 1.f) == 0);
    assert(InventoryTrade::Affordable(10, 9, 35) == 3);
    assert(InventoryTrade::Affordable(10, 9, 8) == 0);
    assert(InventoryTrade::Affordable(3, 9, INT_MAX) == 3);
    assert(InventoryTrade::Affordable(10, 0, 0) == 10);

    const int wornArmor[]{0, 30, 30, 5, 0, 0, 20, 0};
    const int tiesArmor[]{0, 25, 25, 5, 0, 15, 15, 0};
    const int betterArmor[]{0, 25, 25, 5, 0, 16, 15, 0};
    const int largeProtection[]{INT_MAX, INT_MAX};
    assert(InventoryTrade::ProtectionTotal(wornArmor) == 85);
    assert(InventoryTrade::ProtectionTotal(tiesArmor) == InventoryTrade::ProtectionTotal(wornArmor));
    assert(InventoryTrade::ProtectionTotal(betterArmor) > InventoryTrade::ProtectionTotal(wornArmor));
    assert(InventoryTrade::ProtectionTotal(largeProtection) == std::int64_t{INT_MAX} * 2);

    using InventoryTrade::CompareProtection;
    using InventoryTrade::ProtectionOrder;
    using InventoryTrade::RepeatsProtection;
    const int boatswain[]{0, 70, 70, 10, 0, 10, 70, 0};
    const int dragonHunter[]{0, 85, 85, 35, 0, 15, 85, 0};
    assert(InventoryTrade::ProtectionTotal(boatswain) == 230);
    assert(InventoryTrade::ProtectionTotal(dragonHunter) == 305);
    assert(CompareProtection(dragonHunter, boatswain) == ProtectionOrder::Higher);
    assert(CompareProtection(boatswain, dragonHunter) == ProtectionOrder::Lower);
    assert(CompareProtection(wornArmor, tiesArmor) == ProtectionOrder::Equal);
    assert(RepeatsProtection("  Защита от оружия: ", 85, dragonHunter[2], "Защита от оружия"));
    assert(RepeatsProtection("Защита от стрел:", 85, dragonHunter[6], "Защита от стрел"));
    assert(RepeatsProtection("Защита от огня:", 35, dragonHunter[3], "Защита от огня"));
    assert(RepeatsProtection("Защита от магии:", 10, boatswain[5], "Защита от магии"));
    assert(RepeatsProtection("Schutz vor Waffen:", 85, dragonHunter[2], "Schutz vor Waffen"));
    assert(!RepeatsProtection("Защита от оружия:", 90, dragonHunter[2], "Защита от оружия"));
    assert(!RepeatsProtection("Требуется сила:", 85, dragonHunter[2], "Защита от оружия"));
    assert(!RepeatsProtection(":", 85, dragonHunter[2], ""));
}
