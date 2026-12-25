#pragma once

oCViewDialogTrade* ActiveTrade() {
    if (!player || !ogame || !screen || !screen->GetFont() || screen->psizex < 480 || screen->psizey < 360
        || zCMenu::GetActive() || !player->inventory2.IsOpen()) return nullptr;
    auto& info = oCInformationManager::GetInformationManager();
    auto* dialog = info.DlgTrade;
    if (info.Mode != oCInformationManager::INFO_MGR_MODE_TRADE || info.Player != player || !dialog
        || !dialog->IsActive() || dialog->HasFinished() || dialog->NpcRight != player || !dialog->NpcLeft
        || !dialog->DlgInventoryPlayer || dialog->DlgInventoryPlayer->Inventory != &player->inventory2
        || !dialog->DlgInventoryNpc) return nullptr;
    auto* stock = dialog->DlgInventoryNpc->StealContainer;
    if (!stock || !stock->IsOpen() || !stock->contents || !stock->rndWorld
        || !player->inventory2.contents || !player->inventory2.rndWorld) return nullptr;
    return dialog;
}

oCItemContainer* ActiveLoot() {
    if (!player || !ogame || !screen || !screen->GetFont() || screen->psizex < 480 || screen->psizey < 360
        || zCMenu::GetActive()) return nullptr;
    auto& inv = player->inventory2;
    if (!inv.IsOpen() || inv.IsPassive() || inv.GetMode() != INV_MODE_DEFAULT || !inv.contents || !inv.rndWorld) return nullptr;

    oCItemContainer* loot = nullptr;
    for (auto* node = oCItemContainer::contList.GetNextInList(); node; node = node->GetNextInList()) {
        auto* other = node->GetData();
        if (!other || other == &inv || !other->IsOpen()) continue;
        const int mode = other->GetMode();
        const bool supported = mode == INV_MODE_CONTAINER || mode == INV_MODE_PLUNDER
            || (mode == INV_MODE_STEAL && other == oCNpc::stealcontainer);
        if (loot || !supported
            || other->IsPassive() || !other->contents || !other->rndWorld) return nullptr;
        loot = other;
    }
    if (!loot || (!loot->IsActive() && !inv.IsActive())) return nullptr;
    return loot;
}

struct InventoryPair {
    oCItemContainer* other = nullptr;
    oCNpcInventory* hero = nullptr;
    oCViewDialogTrade* shop = nullptr;

    bool Matches(const InventoryPair& pair) const { return other == pair.other && hero == pair.hero && shop == pair.shop; }
    bool IsLoot() const { return other && !shop; }
    bool Contains(const oCItemContainer* container) const { return container == other || container == hero; }
    bool IsTheft() const { return IsLoot() && other->GetMode() == INV_MODE_STEAL; }
    bool CanTakeAll() const {
        if (!IsLoot()) return false;
        const int mode = other->GetMode();
        return mode == INV_MODE_CONTAINER || mode == INV_MODE_PLUNDER;
    }
    oCItemContainer& Side(int index) const { return index == 0 ? *other : *hero; }
    bool IsActive() const {
        if (!other || !player || hero != &player->inventory2) return false;
        return shop ? ActiveTrade() == shop && shop->DlgInventoryNpc->StealContainer == other
                    : ActiveLoot() == other;
    }
    bool CanOverlay() const {
        if (!IsActive() || !CanOverlayHeroInventory(*hero)) return false;
        // A regular chest has a separate backup pointer while native CATINV
        // owns a filtered list. Fail closed even in a transient category zero.
        if (other->GetMode() == INV_MODE_CONTAINER && NativeInventoryCategory().has_value()) {
            // Ikarus stores this runtime pointer in a const-flagged symbol.
            auto* backup = NativeInt("_CATINV_BACKUPLIST", true);
            if (backup && backup->ele == 1 && NativeValue(*backup) != 0) return false;
        }
        return true;
    }
};

InventoryPair CurrentInventoryPair() {
    if (auto* shop = ActiveTrade()) {
        return {shop->DlgInventoryNpc->StealContainer, &player->inventory2, shop};
    }
    if (auto* loot = ActiveLoot()) return {loot, &player->inventory2, nullptr};
    return {};
}

void TakeFromNpc(oCItemContainer& source, oCItem* expected);

class TradePanel {
    struct Slot { oCItem* item; int price; Entry entry; bool upgrade; };
    struct Lot {
        oCItem* item;
        int instance, amount, price;
        Box flightOrigin{};
        std::int64_t received = 0;
    };
    struct Side {
        Grid grid;
        InventoryLayout::FittedTabs tabs;
        Box scrollbar, searchBox, searchClear;
        std::optional<InventoryPosition> beforeSearch;
        std::vector<Slot> items;
        std::array<int, CategoryCount> counts{};
        Category category = Category::All;
        int firstRow = 0;
    };
    struct Choice { int side, index; };
    struct Deal {
        bool buy, bulk, reserved;
        std::vector<Lot> lots;
        int amount = 1;
        std::size_t current = 0;
        std::int64_t moved = 0, gold = 0;
        bool started = false;
        bool dragging = false, typing = false, replaceText = false;
        std::string digits;
        int flightWidth = 0, flightHeight = 0;
    };
    struct FlyingTransfer {
        Box origin;
        int viewportWidth, viewportHeight;
        std::int64_t amount;
        std::optional<std::uint64_t> started;
    };

    InventoryPanel& ui;
    InventoryPair pair;
    std::array<Side, 2> sides;
    InventorySearch::PairQueries queries;
    int searchSide = -1;
    InventoryLayout::PairHeader header{};
    Box bulkButton, footer, card, confirm, cancel, number, slider;
    int currency = -1;
    std::int64_t wallet = 0;
    std::vector<Lot> marked;
    std::optional<Deal> deal;
    std::optional<Choice> keyboard;
    std::string status;
    std::vector<FlyingTransfer> flights;

    void ChangeSearch(int i, std::string next) {
        auto& side = sides[i];
        const bool wasActive = queries.Active(i);
        if (!queries.Set(i, std::move(next))) return;
        const bool active = queries.Active(i);
        if (!wasActive && active) {
            side.beforeSearch = InventoryPosition{side.category, side.firstRow};
            side.category = Category::All;
        }
        side.firstRow = 0;
        if (!active && side.beforeSearch) {
            side.category = side.beforeSearch->category;
            side.firstRow = side.beforeSearch->firstRow;
            side.beforeSearch.reset();
        }
        if (keyboard && keyboard->side == i) keyboard.reset();
        ui.tooltipTop = 0;
        Refresh();
    }

    int SellPrice(oCViewDialogTrade& dialog, oCItem& item) const {
        if (item.GetInstance() == currency || (item.flags & ITM_FLAG_ACTIVE)) return 0;
        return InventoryTrade::SalePrice(item.GetValue(), dialog.DlgInventoryNpc->ValueMultiplier);
    }

    int TransferLimit(const Slot& slot, bool toHero) const {
        if (pair.IsLoot()) {
            if (pair.IsTheft()) return toHero ? 1 : 0;
            return pair.Side(toHero ? 0 : 1).CanTransferMoreThanOneItem() ? slot.entry.quantity : 1;
        }
        return InventoryTrade::Affordable(slot.entry.quantity, slot.price, toHero ? wallet : INT_MAX - wallet);
    }

    const Slot* Item(Choice choice) const {
        const auto& items = sides[choice.side].items;
        return choice.index >= 0 && choice.index < static_cast<int>(items.size()) ? &items[choice.index] : nullptr;
    }

    std::optional<Choice> Hit(POINT point) const {
        for (int i = 0; i < 2; ++i) {
            const auto& side = sides[i];
            const int index = side.grid.ItemAt(point.x, point.y, side.firstRow, static_cast<int>(side.items.size()));
            if (index >= 0) return Choice{i, index};
        }
        return std::nullopt;
    }

    void Begin(Choice choice) {
        const auto* slot = Item(choice);
        if (!slot) return;
        keyboard = choice;
        const bool buy = choice.side == 0;
        const bool loot = pair.IsLoot();
        if (!buy && pair.IsTheft()) return;
        if (loot && !buy && (slot->item->flags & ITM_FLAG_ACTIVE)) {
            status = ui.Label(L"Предмет экипирован", "Item is equipped");
            return;
        }
        if (!loot && !buy && slot->price <= 0) {
            status = ui.Label(L"Предмет не продаётся", "Item cannot be sold");
            return;
        }
        const int limit = TransferLimit(*slot, buy);
        if (limit <= 0) {
            status = buy ? ui.Label(L"Не хватает золота", "Not enough gold") : ui.Label(L"Достигнут предел золота", "Gold limit reached");
            return;
        }
        const bool reserved = !buy && sides[choice.side].category == Category::Sale;
        deal.emplace(Deal{buy, false, reserved, {{slot->item, slot->item->GetInstance(), limit, slot->price}}});
        status.clear();
        if (loot && limit == 1) Confirm();
    }

    void BeginTakeAll() {
        if (!pair.CanOverlay()) return;
        std::vector<Lot> lots;
        for (auto* node = pair.other->contents->GetNextInList(); node; node = node->GetNextInList()) {
            auto* item = node->GetData();
            if (item && item->amount > 0) lots.push_back({item, item->GetInstance(), item->amount, 0});
        }
        if (lots.empty()) return;

        deal.emplace(Deal{true, true, false, std::move(lots)});
        status.clear();
        Confirm();
    }

    void CaptureTransferOrigins() {
        // Snapshot the source before any transfer can shrink or reorder the list.
        Layout();
        deal->flightWidth = screen->psizex;
        deal->flightHeight = screen->psizey;
        const auto& side = sides[0];
        std::map<const oCItem*, Lot*> byItem;
        for (auto& lot : deal->lots) byItem.emplace(lot.item, &lot);

        const int first = deal->bulk ? 0 : side.firstRow * side.grid.columns;
        const int end = deal->bulk ? static_cast<int>(side.items.size())
            : (std::min)(static_cast<int>(side.items.size()), first + side.grid.columns * side.grid.rows);
        for (int index = first; index < end; ++index) {
            const auto& slot = side.items[index];
            const auto found = byItem.find(slot.item);
            if (found != byItem.end() && slot.item->GetInstance() == found->second->instance) {
                found->second->flightOrigin = InventoryTrade::TransferFlightOrigin(
                    side.grid, side.firstRow, index, deal->bulk);
            }
        }
        if (deal->bulk) {
            int hidden = 0;
            for (auto& lot : deal->lots) {
                if (lot.flightOrigin.width == 0) {
                    lot.flightOrigin = InventoryTrade::TransferFlightOrigin(side.grid, side.firstRow, -1, true, hidden++);
                }
            }
        }
    }

    void Confirm() {
        if (!deal || deal->started) return;
        if (!deal->bulk) {
            if (deal->typing && deal->digits.empty()) return;
            auto& lot = deal->lots.front();
            lot.amount = Quantity();
        }
        if (deal->buy && (pair.shop || pair.CanTakeAll())) CaptureTransferOrigins();
        deal->started = true;
    }

    int Quantity() const {
        return deal->typing ? InventoryLayout::QuantityFromText(deal->digits, deal->lots.front().amount) : deal->amount;
    }

    int TransferOne(Lot& lot) {
        if (!pair.CanOverlay()) return 0;
        auto& inv = *pair.hero;
        auto& source = pair.Side(deal->buy ? 0 : 1);
        int index = 0;
        oCItem* selected = nullptr;
        const int reserved = history.ForSale(lot.instance);
        int unassigned = reserved;
        for (auto* node = source.contents->GetNextInList(); node; node = node->GetNextInList(), ++index) {
            auto* item = node->GetData();
            if (!item || item->amount <= 0 || item->GetInstance() != lot.instance) continue;
            const int held = deal->buy || (item->flags & ITM_FLAG_ACTIVE) ? 0 : InventoryLayout::AllocateSale(item->amount, unassigned);
            if (item != lot.item) continue;
            if (deal->reserved ? held <= 0 : item->amount <= held) return 0;
            selected = item;
            break;
        }
        if (!selected || (pair.shop && lot.instance == currency)) return 0;
        // Keep this exact stack alive through native selection and transfer.
        // OnSection may rebuild merchant lists and a script may replace the item.
        selected->AddRef();
        const auto release = [](oCItem* item) { item->Release(); };
        const std::unique_ptr<oCItem, decltype(release)> keepSelected(selected, release);
        std::int64_t gold = 0;
        if (auto* shop = pair.shop) {
            const int price = deal->buy ? (std::max)(0, selected->GetValue()) : SellPrice(*shop, *selected);
            if (price != lot.price || (!deal->buy && price <= 0)) return 0;
            gold = CanonicalCount(inv, currency);
            if (deal->buy ? gold < price : gold + price > INT_MAX) return 0;
            const auto section = deal->buy ? oCViewDialogTrade::TRADE_SECTION_LEFT_INVENTORY
                                           : oCViewDialogTrade::TRADE_SECTION_RIGHT_INVENTORY;
            if (shop->SectionTrade != section) {
                shop->OnSection(section);
                if (!pair.CanOverlay()) return 0;
                index = 0;
                auto* node = source.contents->GetNextInList();
                for (; node && node->GetData() != selected; node = node->GetNextInList()) ++index;
                if (!node || selected->GetInstance() != lot.instance || selected->amount <= 0) return 0;
            }
        }
        source.selectedItem = index;
        source.CheckSelectedItem();
        if (source.GetSelectedItem() != selected) return 0;
        const auto before = CanonicalCount(inv, lot.instance);
        const int sourceBefore = selected->amount;
        NativeTransferReceipt receipt(deal->buy && NativeItemReplacement() ? &inv : nullptr, lot.instance);
        if (auto* shop = pair.shop) {
            if (deal->buy) shop->OnTransferRight(1);
            else shop->OnTransferLeft(1);
        } else if (deal->buy && source.GetMode() != INV_MODE_CONTAINER) {
            TakeFromNpc(source, selected);
        } else {
            auto& destination = pair.Side(deal->buy ? 1 : 0);
            int sourceX = 0, destinationX = 0, y = 0;
            source.GetPosition(sourceX, y);
            destination.GetPosition(destinationX, y);
            if (sourceX == destinationX || (!deal->buy && (selected->flags & ITM_FLAG_ACTIVE))) return 0;
            source.TransferItem(destinationX < sourceX ? -1 : 1, 1);
        }
        if (!player || &player->inventory2 != &inv) return 0;
        const auto difference = std::int64_t(CanonicalCount(inv, lot.instance)) - before;
        int sourceDecrease = 0;
        if (deal->buy && pair.CanOverlay()) {
            int remaining = 0;
            for (auto* node = source.contents->GetNextInList(); node; node = node->GetNextInList()) {
                auto* item = node->GetData();
                if (item == selected && item->GetInstance() == lot.instance) {
                    remaining = (std::max)(0, item->amount);
                    break;
                }
            }
            sourceDecrease = sourceBefore - remaining;
        }
        const int moved = InventoryNative::ConfirmOne(deal->buy, difference, sourceDecrease, receipt.received);
        if (moved <= 0) return 0;
        if (deal->reserved) {
            history.SetForSale(lot.instance, reserved - (std::min)(reserved, moved));
        }
        deal->moved += moved;
        lot.received += moved;
        if (pair.shop) deal->gold += CanonicalCount(inv, currency) - gold;
        return moved;
    }

    using TransferResult = InventoryTrade::TransferResult;

    void Finish(TransferResult result) {
        if (!deal->moved) {
            status = pair.IsLoot() ? ui.Label(L"Предметы не перенесены", "No items transferred")
                                   : ui.Label(L"Обмен не состоялся", "No items transferred");
        } else {
            status = pair.IsLoot() ? TransferLabel(L"Взято", "Taken", L"Положено", "Stored")
                                  : TransferLabel(L"Куплено", "Bought", L"Продано", "Sold");
            status += "  " + std::to_string(deal->moved);
            if (pair.shop) status += std::string("    ") + (deal->gold >= 0 ? "+" : "") + std::to_string(deal->gold);
            if (result != TransferResult::Completed) status += ui.Label(L"  Частично", "  Partial");
        }
        if (deal->flightWidth && deal->moved && pair.IsActive()) {
            // A completed batch queues each received stack once, for the same first draw.
            for (const auto& lot : deal->lots) {
                if (InventoryTrade::ShowTransferFlight(result, lot.received, lot.flightOrigin)) {
                    flights.push_back({lot.flightOrigin, deal->flightWidth, deal->flightHeight,
                        lot.received, std::nullopt});
                }
            }
        }
        deal.reset();
    }

    void DrawTransferFlights() {
        if (flights.empty()) return;
        const auto now = GetTickCount64();
        const Box viewport{0, 0, screen->psizex, screen->psizey};
        flights.erase(std::remove_if(flights.begin(), flights.end(), [&](const FlyingTransfer& flight) {
            return (flight.started && now - *flight.started >= InventoryTrade::TransferFlightMs)
                || flight.viewportWidth != viewport.width || flight.viewportHeight != viewport.height;
        }), flights.end());
        if (!pair.IsActive()) return;

        // This pass uses the flat UI only. Draw() flushes the amount with its usual text pass.
        for (auto& flight : flights) {
            if (!flight.started) flight.started = now;
            const auto at = InventoryTrade::SampleTransferFlight(flight.origin, sides[1].grid.area, viewport,
                now - *flight.started);
            if (!at || at->width < 10 || at->height < 10) continue;
            ui.Fill(*at, 0xFF292D1E);
            ui.Frame(*at, Bronze);
            const auto count = "x" + std::to_string(flight.amount);
            const int width = at->width - 6;
            if (at->height >= ui.lineHeight + 4 && ui.Width(count) <= width) {
                ui.Text(at->x + 3, at->Bottom() - ui.lineHeight - 2, count, width, Bright, true);
            }
        }
    }

    std::string TransferLabel(const wchar_t* toRu, const char* toEn, const wchar_t* fromRu, const char* fromEn) {
        return deal->buy ? ui.Label(toRu, toEn) : ui.Label(fromRu, fromEn);
    }

    void Control(Box area, const std::string& label, std::optional<POINT> point, bool enabled = true) {
        const bool hover = enabled && point && area.Hit(point->x, point->y);
        ui.Fill(area, hover ? 0xFF35351F : 0xFF202318);
        ui.Frame(area, hover ? Bright : enabled ? Bronze : Rule);
        const int x = area.x + (std::max)(5, (area.width - ui.Width(label)) / 2);
        ui.Text(x, area.y + (area.height - ui.lineHeight) / 2, label, area.Right() - x - 4, enabled ? Paper : Bronze);
    }

    std::string BulkActionLabel() const {
        auto label = pair.shop ? ui.Label(L"Продать отложенное", "Sell set-aside items")
                               : ui.Label(L"Взять всё", "Take all");
        if (ui.cyrillic) InventoryPanel::Normalize(label);
        return label;
    }

    void DrawDeal(std::optional<POINT> point) {
        ui.Fill(card, 0xFF181C15);
        ui.Frame(card, Bronze);
        const int x = card.x + 14, w = card.width - 28, h = ui.lineHeight;
        const auto title = deal->bulk ? BulkActionLabel()
            : pair.IsLoot() ? TransferLabel(L"Взять", "Take", L"Положить", "Store")
                            : TransferLabel(L"Купить", "Buy", L"Продать", "Sell");
        ui.Text(x, card.y + 10, title, w, Bronze);
        if (deal->started) {
            const auto progress = deal->bulk && pair.IsLoot() ? ui.Label(L"Взято", "Taken")
                                                              : ui.Label(L"Обменено", "Transferred");
            ui.Text(x, card.y + 10 + 2 * h, progress + "  " + std::to_string(deal->moved), w);
            Control(cancel, ui.Label(L"Остановить", "Stop"), point);
            return;
        }
        std::int64_t total = 0, amount = 0;
        if (deal->bulk) {
            for (const auto& lot : deal->lots) {
                amount += lot.amount;
                total += std::int64_t(lot.amount) * lot.price;
            }
            ui.Text(x, card.y + 10 + h, ui.Label(L"Предметов", "Items") + "  " + std::to_string(amount), w);
        } else {
            const auto& lot = deal->lots.front();
            const int selected = Quantity();
            total = std::int64_t(selected) * lot.price;
            ui.Text(x, card.y + 10 + h, lot.item->name.ToChar(), w);
            const auto count = (deal->typing ? deal->digits + "|" : std::to_string(selected)) + " / " + std::to_string(lot.amount);
            if (lot.amount > 1) Control(number, count, point);
            else ui.Text(x, number.y, count, w);
            if (lot.amount > 1) ui.DrawQuantitySlider(slider, selected, lot.amount);
        }
        if (pair.shop) ui.Text(x, card.y + 13 + 4 * h, ui.Label(L"Золото", "Gold") + "  " + (deal->buy ? "-" : "+") + std::to_string(total), w, Bright);
        Control(confirm, ui.Label(L"Подтвердить", "Confirm"), point);
        Control(cancel, ui.Label(L"Отмена", "Cancel"), point);
    }

public:
    explicit TradePanel(InventoryPanel& view) : ui(view) {}

    bool Open(InventoryPair containers) {
        pair = containers;
        if (pair.shop) currency = oCItemContainer::GetCurrencyInstance();
        return ui.Ready() && (pair.IsLoot() || currency >= 0);
    }

    const InventoryPair& Pair() const { return pair; }

    bool IsSearchFocused() const { return searchSide >= 0; }
    void BlurSearch() {
        if (std::exchange(searchSide, -1) >= 0) EndSearchKeyboard();
    }
    void FocusSearch(int i) {
        if (!pair.shop || deal) return;
        if (std::exchange(searchSide, i) < 0) BeginSearchKeyboard();
    }
    bool FocusSelectedSearch() {
        if (!pair.shop || deal) return false;
        FocusSearch(keyboard ? keyboard->side : 0);
        return true;
    }
    void EditSearch(int key) {
        if (IsSearchFocused() && !deal && pair.CanOverlay())
            ChangeSearch(searchSide, InventoryPanel::EditedSearchText(key, queries.Text(searchSide)));
    }

    void Layout() {
        ui.panel.SetFont(screen->GetFont());
        ui.textView.SetFont(screen->GetFont());
        ui.tooltipText.SetFont(screen->GetFont());
        const int h = ui.lineHeight = (std::max)(12, ui.panel.GetFont()->GetFontY()) + 4;
        const int gap = std::clamp(screen->psizey / 360, 2, 5);
        const int pad = std::clamp(screen->psizey / 80, 8, 20);
        const bool takeAll = pair.CanTakeAll();
        const int target = std::clamp(screen->psizey / 15, 40, 108);
        const int preferredPane = 13 * (target + gap) / 2;
        const int width = (std::min)(screen->psizex * 94 / 100, 2 * preferredPane + 5 * pad);
        const int pane = (width - 5 * pad) / 2;
        sides[0].tabs = InventoryLayout::FitCategoryTabs(pane, CategoryTabHeight(), false);
        sides[1].tabs = InventoryLayout::FitCategoryTabs(pane, CategoryTabHeight(), true);
        const int tabsHeight = InventoryLayout::PairTabBandHeight(pane, CategoryTabHeight());
        const int searchHeight = pair.shop ? h + 6 : 0;
        const int searchBand = pair.shop ? searchHeight + 5 : 0;
        const int chrome = 4 * h + 4 * pad + tabsHeight + gap + searchBand;
        auto grid = InventoryLayout::MakeGrid({0, 0, pane, screen->psizey * 78 / 100 - chrome}, target, gap);
        const int panelX = (screen->psizex - width) / 2;
        const int x = panelX + pad;
        const int contentWidth = width - 2 * pad;
        const int buttonWidth = (std::min)(contentWidth / 2, ui.Width(BulkActionLabel()) + 21);
        header = InventoryLayout::PlacePairHeader({panelX, 0, width, 0}, pad, h, grid.area.width,
            takeAll ? std::optional<int>{buttonWidth} : std::nullopt, pair.shop != nullptr);
        const int height = grid.area.height + chrome + (pair.shop ? header.extraHeight : 0);
        ui.bounds = {panelX, (screen->psizey - height) / 2, width, height};
        header.MoveDown(ui.bounds.y);
        Place(ui.panel, ui.bounds);
        Place(ui.textView, ui.bounds);
        const int tabsTop = header.tabsTop + searchBand;
        for (int i = 0; i < 2; ++i) {
            grid.area.x = x + i * (pane + 3 * pad);
            grid.area.y = tabsTop + tabsHeight + gap;
            sides[i].grid = grid;
            sides[i].searchBox = {grid.area.x, header.tabsTop, grid.area.width, searchHeight};
            sides[i].searchClear = {sides[i].searchBox.Right() - searchHeight, header.tabsTop, searchHeight, searchHeight};
            sides[i].tabs.MoveBy(grid.area.x, tabsTop + (tabsHeight - sides[i].tabs.height) / 2);
            sides[i].firstRow = std::clamp(sides[i].firstRow, 0, grid.LastRow(static_cast<int>(sides[i].items.size())));
            sides[i].scrollbar = {grid.area.Right() + 1, grid.area.y, pad, grid.area.height};
        }
        const int footerHeight = 2 * h - (takeAll ? header.extraHeight : 0);
        footer = {x, ui.bounds.Bottom() - footerHeight - pad, contentWidth, footerHeight};
        bulkButton = takeAll ? header.takeAll
                             : Box{footer.Right() - buttonWidth, footer.y + 4, buttonWidth, h + 8};
        const int cardWidth = (std::min)(width - 2 * pad, (std::max)(300, 13 * h));
        const int cardHeight = (pair.shop ? 6 : 5) * h + 30;
        card = {(screen->psizex - cardWidth) / 2, (screen->psizey - cardHeight) / 2, cardWidth, cardHeight};
        number = {card.x + 14, card.y + 10 + 2 * h, card.width - 28, h};
        slider = {card.x + 20, card.y + 10 + 3 * h, card.width - 40, h};
        const int w = (card.width - 35) / 2;
        confirm = {card.x + 14, card.Bottom() - h - 13, w, h + 5};
        cancel = {confirm.Right() + 7, confirm.y, w, confirm.height};
    }

    void Refresh() {
        marked.clear();
        if (!pair.CanOverlay()) return;
        wallet = pair.shop ? CanonicalCount(*pair.hero, currency) : 0;
        const EquippedGear gear(*player);
        std::map<int, int> reserved;
        std::array<bool, InventoryHistory::History::MaximumRecent> recentSeen{};
        const auto hasCyrillic = [](std::string_view name) {
            return std::any_of(name.begin(), name.end(), [](unsigned char c) { return c >= 0xC0; });
        };
        const auto sourceName = pair.shop ? pair.shop->NpcLeft->name[0] : pair.other->GetName();
        bool cyrillic = hasCyrillic(sourceName.ToChar());
        for (int i = 0; i < 2; ++i) {
            auto& side = sides[i];
            const bool hero = i == 1;
            side.items.clear();
            side.counts.fill(0);
            for (auto* node = pair.Side(i).contents->GetNextInList(); node; node = node->GetNextInList()) {
                auto* item = node->GetData();
                if (!item || item->amount <= 0) continue;
                if (!cyrillic) cyrillic = hasCyrillic(item->name.ToChar());
                const int instance = item->GetInstance();
                if (pair.shop && instance == currency) continue;
                const int price = !pair.shop ? 0 : hero ? SellPrice(*pair.shop, *item) : (std::max)(0, item->GetValue());
                int held = 0;
                if (hero && !(item->flags & ITM_FLAG_ACTIVE)) {
                    const int queued = history.ForSale(instance);
                    if (queued > 0) {
                        auto& remaining = reserved.try_emplace(instance, queued).first->second;
                        held = InventoryLayout::AllocateSale(item->amount, remaining);
                        if (held > 0 && price > 0) marked.push_back({item, instance, held, price});
                    }
                }
                const int available = item->amount - held;
                const auto kind = Classify(*item);
                const int rank = hero ? history.Rank(instance) : -1;
                const bool recent = available > 0 && rank >= 0 && !std::exchange(recentSeen[rank], true);
                if (held > 0) ++side.counts[static_cast<int>(Category::Sale)];
                if (available > 0) {
                    ++side.counts[static_cast<int>(Category::All)];
                    ++side.counts[static_cast<int>(kind)];
                    if (recent) ++side.counts[static_cast<int>(Category::Recent)];
                }
                const bool matches = side.category == Category::All || side.category == kind
                    || (side.category == Category::Recent && recent);
                const int amount = side.category == Category::Sale ? held : matches ? available : 0;
                if (amount > 0 && queries.Match(i, item->name.ToChar())) {
                    const int damage = kind == Category::Weapons ? WeaponDamage(*item) : 0;
                    const bool upgrade = (!hero || kind == Category::Armor) && gear.IsUpgrade(*item, kind, damage);
                    side.items.push_back({item, price, {0, kind, damage, rank, amount}, upgrade});
                }
            }
            std::stable_sort(side.items.begin(), side.items.end(), [&](const Slot& a, const Slot& b) {
                return InventoryLayout::ComesBefore(a.entry, b.entry, side.category);
            });
            side.firstRow = std::clamp(side.firstRow, 0, side.grid.LastRow(static_cast<int>(side.items.size())));
        }
        ui.cyrillic = cyrillic;
        if (deal && !deal->started && !deal->bulk) {
            auto& lot = deal->lots.front();
            const auto& slots = sides[deal->buy ? 0 : 1].items;
            const auto match = std::find_if(slots.begin(), slots.end(), [&](const Slot& slot) {
                return slot.item == lot.item && slot.item->GetInstance() == lot.instance;
            });
            const int limit = match == slots.end() || match->price != lot.price ? 0 : TransferLimit(*match, deal->buy);
            if (limit < Quantity()) {
                deal.reset();
                status = pair.IsLoot() ? ui.Label(L"Предмет изменился", "Item changed")
                                       : ui.Label(L"Условия обмена изменились", "Trade terms changed");
            } else lot.amount = limit;
        }
    }

    void Pump() {
        if (!deal || !deal->started) return;
        constexpr int transfersPerFrame = 12;
        for (int i = 0; i < transfersPerFrame && deal->current < deal->lots.size(); ++i) {
            auto& lot = deal->lots[deal->current];
            if (const int moved = TransferOne(lot)) lot.amount -= moved;
            else if (!deal->bulk) { Finish(TransferResult::Interrupted); return; }
            else { ++deal->current; continue; }
            if (lot.amount == 0) ++deal->current;
        }
        if (deal->current == deal->lots.size()) {
            const bool remaining = std::any_of(deal->lots.begin(), deal->lots.end(), [](const Lot& lot) { return lot.amount > 0; });
            Finish(remaining ? TransferResult::Interrupted : TransferResult::Completed);
        }
    }

    bool HasConfirmation() const { return deal.has_value(); }
    bool IsEditingQuantity() const { return deal && !deal->started && deal->typing; }

    bool Click(POINT point) {
        if (deal) {
            if (cancel.Hit(point.x, point.y)) return Back();
            if (!deal->started && confirm.Hit(point.x, point.y)) Confirm();
            else if (!deal->started && !deal->bulk && deal->lots.front().amount > 1) {
                if (number.Hit(point.x, point.y)) {
                    if (!deal->typing) deal->digits = std::to_string(deal->amount);
                    deal->typing = deal->replaceText = true;
                } else if (InventoryLayout::QuantitySliderHitArea(slider).Hit(point.x, point.y)) {
                    deal->typing = false;
                    deal->dragging = true;
                    DragQuantity(point, true);
                }
            }
            return false;
        }
        if (pair.shop) {
            for (int i = 0; i < 2; ++i) {
                auto& side = sides[i];
                if (!side.searchBox.Hit(point.x, point.y)) continue;
                if (!queries.Text(i).empty() && side.searchClear.Hit(point.x, point.y)) ChangeSearch(i, {});
                FocusSearch(i);
                return false;
            }
        }
        BlurSearch();
        if (header.close.Hit(point.x, point.y)) return Back();
        for (int i = 0; i < 2; ++i) {
            auto& side = sides[i];
            if (const auto category = side.tabs.Hit(point.x, point.y)) {
                if (side.category != *category) {
                    side.category = *category;
                    side.firstRow = 0;
                    keyboard = Choice{i, 0};
                    Refresh();
                }
                return false;
            }
        }
        if (pair.CanTakeAll() && bulkButton.Hit(point.x, point.y)) {
            BeginTakeAll();
            return false;
        }
        if (pair.shop && bulkButton.Hit(point.x, point.y) && !marked.empty()) {
            deal.emplace(Deal{false, true, true, marked});
            status.clear();
        } else if (auto choice = Hit(point)) Begin(*choice);
        else for (auto& side : sides) {
            if (!side.scrollbar.Hit(point.x, point.y)) continue;
            const int last = side.grid.LastRow(static_cast<int>(side.items.size()));
            side.firstRow = MulDiv(point.y - side.scrollbar.y, last, (std::max)(1, side.scrollbar.height - 1));
        }
        return false;
    }

    bool Back() {
        if (IsSearchFocused()) { BlurSearch(); return false; }
        if (!deal) {
            flights.clear();
            return true;
        }
        if (deal->started) Finish(TransferResult::Cancelled);
        else deal.reset();
        return false;
    }

    void DragQuantity(std::optional<POINT> point, bool down) {
        if (!deal || deal->started || !deal->dragging) return;
        if (point) deal->amount = InventoryLayout::QuantityAt(slider, point->x, deal->lots.front().amount);
        if (!down || !point) deal->dragging = false;
    }

    void Scroll(POINT point, int wheel) {
        if (deal) return;
        if (ui.tooltipMaxTop > 0 && (GetKeyState(VK_SHIFT) & 0x8000)) {
            if (const auto choice = Hit(point)) {
                auto* item = Item(*choice)->item;
                if (item == ui.tooltipItem && item->GetInstance() == ui.tooltipInstance) {
                    ui.tooltipTop = std::clamp(ui.tooltipTop - 3 * wheel, 0, ui.tooltipMaxTop);
                    return;
                }
            }
        }
        for (auto& side : sides) {
            if (!side.grid.area.Hit(point.x, point.y) && !side.scrollbar.Hit(point.x, point.y)) continue;
            side.firstRow = std::clamp(side.firstRow - wheel, 0, side.grid.LastRow(static_cast<int>(side.items.size())));
        }
    }

    bool Key(int key) {
        if (key == KEY_ESCAPE) return Back();
        if (deal) {
            if (key == KEY_RETURN || key == KEY_NUMPADENTER) Confirm();
            else if (!deal->started && !deal->bulk) {
                if (deal->typing) EditQuantityDigits(deal->digits, deal->replaceText, key);
                else if (key == KEY_LEFT && deal->amount > 1) --deal->amount;
                else if (key == KEY_RIGHT && deal->amount < deal->lots.front().amount) ++deal->amount;
            }
            return false;
        }
        if (key == KEY_R && pair.CanTakeAll()) {
            BeginTakeAll();
            return false;
        }
        if (key == KEY_RETURN || key == KEY_NUMPADENTER) {
            if (keyboard) Begin(*keyboard);
            return false;
        }
        if (key != KEY_TAB && key != KEY_LEFT && key != KEY_RIGHT && key != KEY_UP && key != KEY_DOWN) return false;
        auto choice = keyboard.value_or(Choice{0, 0});
        if (key == KEY_TAB) choice = {1 - choice.side, 0};
        auto& side = sides[choice.side];
        if (side.items.empty()) { keyboard = choice; return false; }
        const int step = key == KEY_LEFT ? -1 : key == KEY_RIGHT ? 1 : key == KEY_UP ? -side.grid.columns : key == KEY_DOWN ? side.grid.columns : 0;
        choice.index = std::clamp(choice.index + step, 0, static_cast<int>(side.items.size()) - 1);
        const int row = choice.index / side.grid.columns;
        side.firstRow = std::clamp(side.firstRow, (std::max)(0, row - side.grid.rows + 1), row);
        keyboard = choice;
        return false;
    }

    void Draw(std::optional<POINT> point) {
        Refresh();
        Layout();
        ui.textView.ClrPrintwin();
        const auto hover = point && !deal ? Hit(*point) : std::nullopt;
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        ui.panel.Blit();
        const auto close = header.close;
        const int left = footer.x, top = close.y, h = ui.lineHeight;
        const bool takeAll = pair.CanTakeAll();
        int walletReserve = 0;
        if (pair.shop) {
            const auto walletLabel = ui.Label(L"Золото", "Gold") + "  " + std::to_string(wallet);
            walletReserve = ui.Width(walletLabel) + 12;
            ui.Text(close.x - walletReserve, top, walletLabel, walletReserve - 8, Bright, true);
        } else if (!takeAll) {
            ui.Text(left, top, ui.Label(L"КРАЖА", "STEAL"), footer.width / 2, Bronze);
        }
        ui.DrawCloseButton(close, deal ? std::nullopt : point);
        ui.Fill({left, header.ruleY, footer.width, 1}, Rule);
        if (takeAll) {
            const bool enabled = !deal && sides[0].counts[static_cast<int>(Category::All)] > 0;
            Control(bulkButton, BulkActionLabel(), deal ? std::nullopt : point, enabled);
        }
        for (int i = 0; i < 2; ++i) {
            const auto& side = sides[i];
            const auto title = pair.shop
                ? std::string((i == 1 ? player : pair.shop->NpcLeft)->name[0].ToChar())
                : i == 1 ? ui.Label(L"Вещи героя", "Your items") : std::string(pair.other->GetName().ToChar());
            const auto label = header.Title(side.grid.area, h, i == 1, walletReserve);
            ui.Text(label.x, label.y, title, label.width, Bronze);
            ui.Fill({side.grid.area.x, side.grid.area.y - 2, side.grid.area.width, 1}, Rule);
            if (pair.shop) ui.DrawSearchField(side.searchBox, side.searchClear, queries.Text(i),
                searchSide == i, deal ? std::nullopt : point);
            ui.DrawTabs(side.tabs, side.category, side.counts, deal ? std::nullopt : point);
            const int slots = side.grid.columns * side.grid.rows, first = side.firstRow * side.grid.columns;
            for (int slot = 0; slot < slots; ++slot) {
                const auto cell = side.grid.Cell(slot);
                const int index = first + slot;
                const bool hot = hover && hover->side == i && hover->index == index;
                const bool selected = keyboard && keyboard->side == i && keyboard->index == index && Item(*keyboard);
                const auto* entry = Item({i, index});
                const bool equipped = entry && (entry->item->flags & ITM_FLAG_ACTIVE);
                ui.Fill(cell, equipped ? 0xFF292D1E : 0xFF1D2018);
                ui.Frame(cell, hot ? Bright : selected ? Bronze : Rule);
                if (entry && entry->entry.quantity > 1) ui.Text(cell.x + 3, cell.Bottom() - h,
                    std::to_string(entry->entry.quantity), cell.width - 7, Bright, true);
            }
            if (pair.shop && queries.Active(i) && side.items.empty()) {
                ui.Text(side.grid.area.x + 5, side.grid.area.y + 5,
                    ui.Label(L"Ничего не найдено", "No items found"), side.grid.area.width - 10, Bronze);
            }
            ui.ScrollBar(side.scrollbar, side.grid.rows,
                         (static_cast<int>(side.items.size()) + side.grid.columns - 1) / side.grid.columns, side.firstRow);
        }
        ui.Fill({left, footer.y, footer.width, 1}, Rule);
        auto footerText = status;
        if (footerText.empty()) {
            if (pair.shop) footerText = ui.Label(L"ЛКМ  Купить или продать", "Click  Buy or sell");
            else if (pair.IsTheft()) footerText = ui.Label(L"ЛКМ  Взять", "Click  Take");
        }
        ui.Text(left, footer.y + 8, footerText,
                pair.shop ? bulkButton.x - left - 10 : footer.width, Bronze);
        if (pair.shop) Control(bulkButton, BulkActionLabel(), deal ? std::nullopt : point, !marked.empty());
        zrenderer->SetAlphaBlendSource(alpha);

        oCItem::SetLightingSwell(FALSE);
        for (int i = 0; i < 2; ++i) {
            const auto& side = sides[i];
            const int slots = side.grid.columns * side.grid.rows, first = side.firstRow * side.grid.columns;
            for (int slot = 0; slot < slots; ++slot) {
                const auto* entry = Item({i, first + slot});
                if (!entry) continue;
                const auto cell = side.grid.Cell(slot);
                Place(ui.preview, {cell.x + 3, cell.y + 4, cell.width - 6, cell.height - 9});
                DrawItemPreview(*entry->item, pair.Side(i).rndWorld, ui.preview);
            }
        }
        oCItem::SetLightingSwell(TRUE);
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        for (int i = 0; i < 2; ++i) {
            const auto& side = sides[i];
            const int slots = side.grid.columns * side.grid.rows, first = side.firstRow * side.grid.columns;
            for (int slot = 0; slot < slots; ++slot) {
                if (const auto* entry = Item({i, first + slot})) {
                    ui.DrawItemMarkers(*entry->item, side.grid.Cell(slot), entry->upgrade);
                }
            }
        }
        DrawTransferFlights();
        zrenderer->SetAlphaBlendSource(alpha);
        if (deal) {
            zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
            ui.textView.DrawItems();
            ui.textView.ClrPrintwin();
            DrawDeal(point);
            zrenderer->SetAlphaBlendSource(alpha);
        }
        ui.textView.DrawItems();
        if (hover) {
            const auto* entry = Item(*hover);
            const auto price = !pair.shop ? std::string{}
                : hover->side == 1 && entry->price <= 0 ? ui.Label(L"Предмет не продаётся", "Item cannot be sold")
                : (hover->side == 0 ? ui.Label(L"Покупка за штуку", "Buy per item") : ui.Label(L"Продажа за штуку", "Sell per item"))
                    + "  " + std::to_string(entry->price);
            ui.DrawTooltip(entry->item, entry->entry.quantity, point, price);
        } else {
            ui.DrawTooltip(nullptr, 0, std::nullopt);
            if (point && !deal && !ui.DrawTabTooltip(sides[0].tabs, *point)) ui.DrawTabTooltip(sides[1].tabs, *point);
        }
    }
};
