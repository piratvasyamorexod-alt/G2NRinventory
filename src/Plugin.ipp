#pragma once

#include "inventory_layout.hpp"
#include "inventory_history.hpp"
#include "inventory_search.hpp"
#include "inventory_search_input.hpp"
#include "inventory_archive.hpp"
#include "inventory_native_rules.hpp"
#include "inventory_input_router.hpp"
#include "inventory_trade_rules.hpp"
#include "mouse_win32.hpp"

#include <array>
#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <intrin.h>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace GOTHIC_NAMESPACE {
namespace {

using InventoryLayout::Box;
using InventoryLayout::Category;
using InventoryLayout::Entry;
using InventoryLayout::Grid;

constexpr unsigned long Bronze = 0xFFDDB67D;
constexpr unsigned long Paper = 0xFFF0DFBB;
constexpr unsigned long Bright = 0xFFFFEAC4;
constexpr unsigned long Rule = 0xFF655740;
constexpr unsigned long Equipped = 0xFFB7C98E;
constexpr unsigned long Missing = 0xFFFFB797;
constexpr int CategoryCount = static_cast<int>(Category::Count);

#include "inventory_native.hpp"
#include "inventory_native_category.hpp"
#include "inventory_tracking.hpp"
#include "inventory_armor.hpp"

Category Classify(const oCItem& item) {
    if (item.flags & ITM_FLAG_SHIELD) return Category::Armor;
    if (item.flags & (ITM_FLAG_RING | ITM_FLAG_AMULET)) return Category::Jewelry;
    if (item.mainflag & (ITM_CAT_NF | ITM_CAT_FF)) return Category::Weapons;
    if (item.mainflag & ITM_CAT_ARMOR) return Category::Armor;
    if (item.mainflag & ITM_CAT_MUN) return Category::Ammo;
    if (item.mainflag & ITM_CAT_POTION) return Category::Potions;
    if (item.mainflag & (ITM_CAT_RUNE | ITM_CAT_MAGIC)) return Category::Magic;
    if (item.mainflag & ITM_CAT_FOOD) return Category::Supplies;
    if (item.mainflag & ITM_CAT_DOCS) return Category::Documents;
    return Category::Other;
}

bool MissingRequirements(const oCItem& item) {
    constexpr auto equipment = ITM_CAT_NF | ITM_CAT_FF | ITM_CAT_ARMOR | ITM_CAT_RUNE;
    constexpr auto accessories = ITM_FLAG_SHIELD | ITM_FLAG_RING | ITM_FLAG_AMULET | ITM_FLAG_BELT;
    if ((item.flags & ITM_FLAG_ACTIVE) || !(item.mainflag & equipment || item.flags & accessories)) return false;
    if (item.mag_circle > 0 && player->GetTalentSkill(oCNpcTalent::NPC_TAL_MAGE) < item.mag_circle) return true;
    for (int i = 0; i < ITM_COND_MAX; ++i) {
        const int attribute = item.cond_atr[i];
        if (attribute > 0 && attribute < NPC_ATR_MAX && player->GetAttribute(attribute) < item.cond_value[i]) return true;
    }
    return false;
}

int WeaponDamage(oCItem& item) {
    return item.damageTotal > 0 ? item.damageTotal : (std::max)(0, item.GetFullDamage());
}

struct EquippedGear {
    std::optional<int> melee, ranged;
    const oCItem* armor;
    const oCItem* helmet;

    static const oCItem* WornArmor(oCNpc& npc) {
        const auto* equipped = npc.GetEquippedArmor();
        const auto isWorn = [](const oCItem* item) {
            return item && (item->flags & ITM_FLAG_ACTIVE) && IsBodyArmor(*item);
        };
        if (isWorn(equipped)) return equipped;
        for (auto* node = npc.inventory2.inventory.GetNextInList(); node; node = node->GetNextInList()) {
            if (const auto* item = node->GetData(); isWorn(item)) return item;
        }
        return equipped && IsBodyArmor(*equipped) ? equipped : nullptr;
    }

    explicit EquippedGear(oCNpc& npc) : armor(WornArmor(npc)), helmet(EquippedHelmet(npc)) {
        if (auto* weapon = npc.GetEquippedMeleeWeapon()) melee = WeaponDamage(*weapon);
        if (auto* weapon = npc.GetEquippedRangedWeapon()) ranged = WeaponDamage(*weapon);
    }

    bool IsUpgrade(const oCItem& item, Category category, int damage) const {
        if (item.flags & ITM_FLAG_ACTIVE) return false;
        if (category == Category::Weapons) {
            const auto& equipped = item.mainflag & ITM_CAT_NF ? melee : ranged;
            return equipped && damage > *equipped;
        }
        const auto* worn = IsHelmet(item) ? helmet : IsBodyArmor(item) ? armor : nullptr;
        return worn && &item != worn
            && InventoryTrade::CompareProtection(item.protection, worn->protection) == InventoryTrade::ProtectionOrder::Higher;
    }
};

bool PersonalInventoryContext(const oCItemContainer* container) {
    if (!player || container != &player->inventory2 || !screen || !screen->GetFont()
        || screen->psizex < 480 || screen->psizey < 360 || zCMenu::GetActive()) return false;
    auto& inv = player->inventory2;
    if (!inv.IsOpen() || !inv.IsActive() || inv.IsPassive() || inv.GetMode() != INV_MODE_DEFAULT
        || !inv.contents || !inv.rndWorld) return false;
    const auto& containers = oCItemContainer::contList;
    for (auto* node = containers.GetNextInList(); node; node = node->GetNextInList()) {
        auto* other = node->GetData();
        if (other && other != &inv && other->IsOpen()) return false;
    }
    return true;
}

bool PersonalInventory(const oCItemContainer* container) {
    return PersonalInventoryContext(container) && CanOverlayHeroInventory(player->inventory2);
}

int QuantityDigit(int key) {
    constexpr std::array<int, 10> numpad{KEY_NUMPAD0, KEY_NUMPAD1, KEY_NUMPAD2, KEY_NUMPAD3,
        KEY_NUMPAD4, KEY_NUMPAD5, KEY_NUMPAD6, KEY_NUMPAD7, KEY_NUMPAD8, KEY_NUMPAD9};
    if (key >= KEY_1 && key <= KEY_0) return (key - KEY_1 + 1) % 10;
    const auto it = std::find(numpad.begin(), numpad.end(), key);
    return it != numpad.end() ? static_cast<int>(it - numpad.begin()) : -1;
}

void EditQuantityDigits(std::string& digits, bool& replaceText, int key) {
    const int digit = QuantityDigit(key);
    if (digit < 0 && key != KEY_BACK && key != KEY_DELETE) return;
    if (std::exchange(replaceText, false) || key == KEY_DELETE) digits.clear();
    else if (key == KEY_BACK && !digits.empty()) digits.pop_back();
    if (digit >= 0 && digits.size() < 10) digits.push_back(static_cast<char>('0' + digit));
}

void Place(zCView& view, Box box) {
    view.pposx = box.x;
    view.pposy = box.y;
    view.psizex = box.width;
    view.psizey = box.height;
}

zCOLOR Ink(unsigned long value) {
    zCOLOR color;
    color.dword = value;
    return color;
}

void InitSprite(zCView& view, const char* name, int alpha = 255) {
    view.InsertBack(zSTRING(name));
    view.SetAlphaBlendFunc(zRND_ALPHA_FUNC_BLEND);
    view.SetTransparency(alpha);
}

bool DrawItemPreview(oCItem& item, zCWorld* world, zCView& view) {
    // The renderer loads preview textures. Only inspect readiness here.
    if (hiddenHelmet == &item) item.showVisual = helmetWasVisible;
    item.RenderItem(world, &view, 0.0f);
    if (hiddenHelmet == &item) item.showVisual = false;
    auto* visual = item.GetVisual();
    if (!visual) return false;

    zCProgMeshProto* mesh = nullptr;
    auto* type = visual->_GetClassDef();
    if (zCObject::CheckInheritance(zCProgMeshProto::classDef, type)) {
        mesh = static_cast<zCProgMeshProto*>(visual);
    } else if (zCObject::CheckInheritance(zCMorphMesh::classDef, type)) {
        mesh = static_cast<zCMorphMesh*>(visual)->morphMesh;
    }
    if (!mesh || !mesh->subMeshList || mesh->numSubMeshes <= 0) return true;
    for (int i = 0; i < mesh->numSubMeshes; ++i) {
        auto* material = mesh->subMeshList[i].material;
        auto* texture = material ? material->GetAniTexture() : nullptr;
        if (!texture || texture->cacheState == zRES_CACHED_IN) return true;
    }
    return false;
}

#include "inventory_hotbar.hpp"

struct DamageLabel { const wchar_t* ru; const char* en; };
constexpr std::array<DamageLabel, oEDamageIndex_MAX> DamageLabels{{
    {L"Барьер", "Barrier"}, {L"Дробящий", "Blunt"}, {L"Рубящий", "Edge"}, {L"Огонь", "Fire"},
    {L"Отбрасывание", "Fly"}, {L"Магия", "Magic"}, {L"Колющий", "Point"}, {L"Падение", "Fall"}
}};

struct ProtectionLabel {
    const char* symbol;
    const wchar_t* ru;
    const char* en;
};
constexpr std::array<ProtectionLabel, oEDamageIndex_MAX> ProtectionLabels{{
    {"NAME_PROT_BARRIER", L"Защита от барьера", "Protection against barrier"},
    {"NAME_PROT_BLUNT", L"Защита от дробящего урона", "Protection against blunt damage"},
    {"NAME_PROT_EDGE", L"Защита от оружия", "Protection against weapons"},
    {"NAME_PROT_FIRE", L"Защита от огня", "Protection against fire"},
    {"NAME_PROT_FLY", L"Защита от отбрасывания", "Protection against knockback"},
    {"NAME_PROT_MAGIC", L"Защита от магии", "Protection against magic"},
    {"NAME_PROT_POINT", L"Защита от стрел", "Protection against arrows"},
    {"NAME_PROT_FALL", L"Защита от падения", "Protection against falling"},
}};

std::string ScriptProtectionLabel(const char* name) {
    auto* symbol = parser ? parser->GetSymbol(name) : nullptr;
    if (!symbol || symbol->type != zPAR_TYPE_STRING || symbol->ele != 1
        || symbol->HasFlag(zPAR_FLAG_CLASSVAR) || !symbol->HasFlag(zPAR_FLAG_CONST)) return {};
    zSTRING text;
    symbol->GetValue(text, 0);
    return text.ToChar();
}
constexpr std::array<DamageLabel, NPC_ATR_MAX> AttributeLabels{{
    {L"Здоровье", "Health"}, {L"Макс. здоровье", "Max health"}, {L"Мана", "Mana"}, {L"Макс. мана", "Max mana"},
    {L"Сила", "Strength"}, {L"Ловкость", "Dexterity"}, {L"Регенерация здоровья", "Health regeneration"},
    {L"Регенерация маны", "Mana regeneration"}
}};
constexpr std::array<DamageLabel, CategoryCount> CategoryLabels{{
    {L"Последнее", "Recent"}, {L"Все", "All"}, {L"Оружие", "Weapons"}, {L"Броня", "Armor"}, {L"Снаряды", "Ammo"},
    {L"Магия", "Magic"}, {L"Зелья", "Potions"}, {L"Еда", "Food"}, {L"Записи", "Notes"},
    {L"Разное", "Other"}, {L"На продажу", "For sale"}, {L"Бижутерия", "Jewelry"}
}};
constexpr std::array<const char*, CategoryCount> CategoryTextures{
    "G2NRI_TAB_RECENT.TGA", "G2NRI_TAB_ALL.TGA", "G2NRI_TAB_WEAPONS.TGA", "G2NRI_TAB_ARMOR.TGA",
    "G2NRI_TAB_AMMO.TGA", "G2NRI_TAB_MAGIC.TGA", "G2NRI_TAB_POTIONS.TGA", "G2NRI_TAB_SUPPLIES.TGA",
    "G2NRI_TAB_DOCUMENTS.TGA", "G2NRI_TAB_OTHER.TGA", "G2NRI_TAB_SALE.TGA", "G2NRI_TAB_JEWELRY.TGA"
};

struct InventoryPosition {
    Category category = Category::Recent;
    int firstRow = 0;
};
InventoryPosition lastInventoryPosition;

int CategoryTabHeight() { return std::clamp(screen->psizey / 32, 26, 40); }

enum class Command { None, Use, OpenAll, Close, ArmorFull, ArmorOnly, ArmorSkin, HelmetReset };

void BeginSearchKeyboard();
void EndSearchKeyboard();

class InventoryPanel {
    friend class TradePanel;
    zCView panel{0, 0, 8192, 8192};
    zCView textView{0, 0, 8192, 8192};
    zCView tooltipText{0, 0, 8192, 8192};
    zCView quantityText{0, 0, 8192, 8192};
    zCView solid{0, 0, 8, 8};
    zCView preview{0, 0, 8, 8};
    zCView cursor{0, 0, 8, 8};
    zCView goldIcon{0, 0, 8, 8};
    zCView lockedMarker{0, 0, 8, 8};
    zCView unreadMarker{0, 0, 8, 8};
    zCView equippedMarker{0, 0, 8, 8};
    zCView upgradeMarker{0, 0, 8, 8};
    std::array<zCView, CategoryCount> tabIcons;
    Box bounds, close, listBar, helpClose, searchBox, searchClear;
    InventoryLayout::FittedTabs tabs;
    Grid grid;
    std::vector<Entry> entries;
    std::vector<oCItem*> nativeItems;
    std::array<int, CategoryCount> counts{};
    std::int64_t wallet = 0;
    Category category = lastInventoryPosition.category;
    int inset = 0, lineHeight = 0, firstRow = lastInventoryPosition.firstRow;
    int selected = -1;
    oCItem* selectedItem = nullptr;
    int selectedInstance = -1;
    oCItem* tooltipItem = nullptr;
    int tooltipInstance = -1, tooltipTop = 0, tooltipMaxTop = 0;
    bool useSelection = false, cyrillic = true;
    std::string searchText;
    bool searchFocused = false;
    std::optional<InventoryPosition> beforeSearch;
    bool helpOpen = false;
    int helpTop = 0, helpLast = 0;

    struct QuantityEdit {
        oCItem* item;
        int instance, maximum, amount;
        POINT anchor;
        bool returning;
        bool typing = false, replaceText = false, dragging = false;
        std::string digits;
    };
    std::optional<QuantityEdit> quantity;

    struct ItemMenu {
        POINT anchor;
        oCItem* item;
        int instance;
        bool package;
    };
    std::optional<ItemMenu> itemMenu;

    struct MenuOption {
        std::string label;
        Command command = Command::None;
        bool enabled = true;
    };

    using MenuOptions = std::array<MenuOption, 4>;

    MenuOptions ItemOptions() const {
        if (itemMenu->package) {
            return {{{Label(L"Открыть", "Open"), Command::Use},
                     {Label(L"Открыть все", "Open all"), Command::OpenAll, Amount(selected) > 1},
                     {}}};
        }
        if (IsHelmet(*itemMenu->item)) {
            const auto* equipped = EquippedHelmet(*player);
            const bool wearing = equipped == itemMenu->item;
            const bool hasLook = history.GetHelmetLook().has_value();
            return {{{wearing ? Label(L"Снять шлем", "Remove helmet") : Label(L"Надеть полностью", "Equip normally"),
                      Command::ArmorFull},
                     {Label(L"Надеть как броню", "Equip for stats"), Command::ArmorOnly},
                     {Label(L"Надеть как скин", "Use as appearance"), Command::ArmorSkin,
                      InventoryHistory::ValidHelmetLook(itemMenu->item->file.ToChar())},
                     hasLook ? MenuOption{Label(L"Сбросить скин", "Reset appearance"), Command::HelmetReset} : MenuOption{}}};
        }
        return {{{Label(L"Надеть полностью", "Equip normally"), Command::ArmorFull},
                 {Label(L"Надеть как броню", "Equip as armor"), Command::ArmorOnly},
                 {Label(L"Надеть как скин", "Use as appearance"), Command::ArmorSkin, !itemMenu->item->visual_change.IsEmpty()}}};
    }

    Box ItemMenuBounds(const MenuOptions& options) {
        constexpr int pad = 8;
        int width = 0, rows = 0;
        for (const auto& option : options) {
            if (option.command == Command::None) break;
            width = (std::max)(width, Width(option.label) + 4 * pad);
            ++rows;
        }
        const int bottom = InventoryLayout::PlaceHotbar(screen->psizex, screen->psizey).bounds.y;
        const Box viewport{2, 2, screen->psizex - 4, bottom - 4};
        return InventoryLayout::PlaceTooltip(viewport, itemMenu->anchor.x, itemMenu->anchor.y,
            (std::min)(width, viewport.width), (std::min)(viewport.height, 2 * pad + rows * (lineHeight + 4)), 12);
    }

    Box ItemMenuRow(Box menu, int index) const {
        const int height = lineHeight + 4;
        return {menu.x + 4, menu.y + 8 + index * height, menu.width - 8, height};
    }

    void DrawItemMenu(std::optional<POINT> point) {
        const auto options = ItemOptions();
        const auto menu = ItemMenuBounds(options);
        Place(tooltipText, menu);
        tooltipText.ClrPrintwin();
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Fill(menu, 0xFF202318);
        Frame(menu, Rule);
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            const auto& option = options[i];
            if (option.command == Command::None) break;
            const auto row = ItemMenuRow(menu, i);
            const bool hovered = option.enabled && point && row.Hit(point->x, point->y);
            if (hovered) Fill(row, 0xFF35351F);
            DrawText(tooltipText, row.x + 8, row.y + 2, option.label, row.width - 16,
                hovered ? Bright : option.enabled ? Paper : Rule);
        }
        zrenderer->SetAlphaBlendSource(alpha);
        tooltipText.DrawItems();
    }

    Command ClickItemMenu(POINT point) {
        const auto options = ItemOptions();
        const auto menu = ItemMenuBounds(options);
        auto result = Command::None;
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            const auto& option = options[i];
            if (option.command == Command::None) break;
            if (option.enabled && ItemMenuRow(menu, i).Hit(point.x, point.y)) result = option.command;
        }
        itemMenu.reset();
        return result;
    }

    struct QuantityBoxes { Box card, number, slider, confirm, cancel; };

    QuantityBoxes QuantityLayout() const {
        const int pad = 10, row = lineHeight + 6;
        const int width = std::clamp(bounds.width * 3 / 5, 240, 345);
        const Box viewport{2, 2, screen->psizex - 4, screen->psizey - 4};
        const Box card = InventoryLayout::PlaceTooltip(viewport, quantity->anchor.x, quantity->anchor.y,
                                                        width, 2 * pad + 5 * row, 14);
        const int body = width - 2 * pad, left = card.x + pad, top = card.y + pad;
        return {card, {left, top + 2 * row, body, row}, {left + 6, top + 3 * row, body - 12, row},
                {left, top + 4 * row, body / 2 - 3, row},
                {left + body / 2 + 3, top + 4 * row, body - body / 2 - 3, row}};
    }

    void MoveToSale(int instance, int amount, bool returning) {
        const int previous = history.ForSale(instance);
        history.SetForSale(instance, returning ? previous - amount
            : previous + (std::min)(amount, INT_MAX - previous));
    }

    void ConfirmQuantity() {
        const auto& edit = *quantity;
        if (edit.typing && edit.digits.empty()) return;
        const int amount = edit.typing ? InventoryLayout::QuantityFromText(edit.digits, edit.maximum) : edit.amount;
        MoveToSale(edit.instance, amount, edit.returning);
        quantity.reset();
    }

    std::string Label(const wchar_t* ru, const char* en) const {
        if (!cyrillic) return en;
        const int bytes = WideCharToMultiByte(1251, 0, ru, -1, nullptr, 0, nullptr, nullptr);
        if (bytes <= 1) return en;
        std::string result(bytes, '\0');
        WideCharToMultiByte(1251, 0, ru, -1, result.data(), bytes, nullptr, nullptr);
        result.pop_back();
        return result;
    }

    static void Normalize(std::string& text) {
        std::replace(text.begin(), text.end(), '\xA8', '\xC5');
        std::replace(text.begin(), text.end(), '\xB8', '\xE5');
    }

    int Width(const std::string& text) { return panel.GetFont()->GetFontX(zSTRING(text.c_str())); }

    std::string HelpLabel() const { return Label(L"F1 - Помощь", "F1 - Help"); }

    Box HelpButton(const std::string& label) {
        return {bounds.x + inset, bounds.Bottom() - inset - lineHeight,
                (std::min)(Width(label) + 12, bounds.width - 2 * inset), lineHeight};
    }

    void DrawText(zCView& view, int x, int y, std::string text, int width, unsigned long ink, bool right = false) {
        if (text.empty() || width <= 0) return;
        if (cyrillic) Normalize(text);
        if (Width(text) > width) {
            const int dots = Width("...");
            if (dots > width) return;
            while (!text.empty() && Width(text) + dots > width) text.pop_back();
            text += "...";
        }
        if (right) x += width - Width(text);
        const zSTRING value(text.c_str());
        auto color = Ink(ink);
        auto shadow = Ink(0xFF0A0907);
        view.CreateText(view.anx(x - view.pposx), view.any(y - view.pposy), value, 0, color, FALSE, TRUE);
        view.CreateText(view.anx(x - view.pposx + 1), view.any(y - view.pposy + 1), value, 0, shadow, FALSE, TRUE);
    }

    void Text(int x, int y, std::string text, int width, unsigned long ink = Paper, bool right = false) {
        DrawText(textView, x, y, std::move(text), width, ink, right);
    }

    void Fill(Box box, unsigned long color) {
        if (box.width <= 0 || box.height <= 0) return;
        Place(solid, box);
        solid.SetColor(Ink(color));
        solid.Blit();
    }

    void Frame(Box box, unsigned long color) {
        Fill({box.x, box.y, box.width, 1}, color);
        Fill({box.x, box.Bottom() - 1, box.width, 1}, color);
        Fill({box.x, box.y + 1, 1, box.height - 2}, color);
        Fill({box.Right() - 1, box.y + 1, 1, box.height - 2}, color);
    }

    void DrawCloseButton(Box area, std::optional<POINT> point) {
        const auto ink = point && area.Hit(point->x, point->y) ? Bright : Bronze;
        const int size = std::clamp(area.height * 2 / 3, 8, 20);
        const int stroke = size >= 11 ? 2 : 1;
        const int x = area.x + (area.width - size) / 2;
        const int y = area.y + (area.height - size) / 2;
        const int diagonal = size - stroke;
        for (int i = 0; i <= diagonal; ++i) {
            Fill({x + i, y + i, stroke, stroke}, ink);
            Fill({x + diagonal - i, y + i, stroke, stroke}, ink);
        }
    }

    void DrawSearchField(Box searchBox, Box searchClear, const std::string& searchText, bool searchFocused, std::optional<POINT> point) {
        const auto hovered = point && searchBox.Hit(point->x, point->y);
        Fill(searchBox, 0xFF141710);
        Frame(searchBox, searchFocused || hovered ? Bronze : Rule);
        if (!searchText.empty()) {
            Fill({searchClear.x, searchClear.y + 2, 1, searchClear.height - 4}, Rule);
            DrawCloseButton(searchClear, point);
        }
        const int room = (searchText.empty() ? searchBox.Right() : searchClear.x) - searchBox.x - 12;
        auto visible = searchText.empty() && !searchFocused ? Label(L"Поиск предметов (Ctrl+F)", "Find items (Ctrl+F)")
                                                        : searchText;
        if (searchFocused) {
            if (cyrillic) Normalize(visible);
            visible += '|';
            while (visible.size() > 1 && Width(visible) > room) visible.erase(0, 1);
        }
        Text(searchBox.x + 6, searchBox.y + (searchBox.height - lineHeight) / 2,
             std::move(visible), room, searchText.empty() && !searchFocused ? Bronze : Bright);
    }

    void DrawSearch(std::optional<POINT> point) {
        DrawSearchField(searchBox, searchClear, searchText, searchFocused, point);
    }

    void ChangeSearch(std::string next, oCNpcInventory& inv) {
        if (next == searchText) return;
        const auto previous = InventorySearch::Trim(searchText);
        const auto query = InventorySearch::Trim(next);
        if (previous != query) {
            if (previous.empty() && !query.empty()) beforeSearch = InventoryPosition{category, firstRow};
            firstRow = tooltipTop = 0;
            if (previous.empty() && !query.empty()) {
                category = Category::All;
            } else if (query.empty() && beforeSearch) {
                category = beforeSearch->category;
                firstRow = beforeSearch->firstRow;
            }
            selected = -1;
            selectedItem = nullptr;
            useSelection = false;
        }
        searchText = std::move(next);
        if (InventorySearch::Trim(searchText).empty()) beforeSearch.reset();
        Refresh(inv);
    }

    void DrawMarker(zCView& sprite, int x, int y, int size) {
        if (!sprite.backTex) return;
        Place(sprite, {x, y, size, size});
        sprite.Blit();
    }

    static int MarkerSize(Box cell) { return std::clamp(cell.width / 3, 13, 24); }

    void DrawItemMarkers(oCItem& item, Box cell, bool upgrade) {
        const int size = MarkerSize(cell);
        const bool equipped = (item.flags & ITM_FLAG_ACTIVE) != 0;
        if (equipped) DrawMarker(equippedMarker, cell.x + 2, cell.y + 2, size);
        if (upgrade) {
            const int x = cell.x + (equipped ? size + 3 : 2);
            const int arrowSize = equipped ? (std::min)(size, cell.width - 2 * size - 5) : size;
            if (arrowSize > 0) DrawMarker(upgradeMarker, x, cell.y + 2, arrowSize);
        }
        if (MissingRequirements(item)) DrawMarker(lockedMarker, cell.Right() - size - 2, cell.y + 2, size);
        else if (UnreadDocumentMarkersEnabled() && ReadableDocument(item) && !WasDocumentRead(item))
            DrawMarker(unreadMarker, cell.Right() - size - 2, cell.y + 2, size);
    }

    void DrawTabs(const InventoryLayout::FittedTabs& layout, Category current,
                  const std::array<int, CategoryCount>& available, std::optional<POINT> point) {
        for (int i = 0; i < CategoryCount; ++i) {
            const auto cell = layout.cells[i];
            if (cell.width <= 0) continue;
            const bool active = static_cast<Category>(i) == current;
            const bool hovered = point && cell.Hit(point->x, point->y);
            if (active || hovered) Fill({cell.x + 2, cell.y + 1, cell.width - 4, cell.height - 3}, 0xFF292D1E);
            if (active) Fill({cell.x + 3, cell.Bottom() - 2, cell.width - 6, 2}, Bronze);
            const int size = (std::min)(cell.width - 4, cell.height - 3);
            if (size <= 0) continue;
            auto& icon = tabIcons[i];
            icon.SetTransparency(active || hovered || available[i] ? 255 : 170);
            DrawMarker(icon, cell.x + (cell.width - size) / 2, cell.y + (cell.height - size) / 2 - 1, size);
        }
    }

    bool DrawTabTooltip(const InventoryLayout::FittedTabs& layout, POINT point) {
        const auto hovered = layout.Hit(point.x, point.y);
        if (!hovered) return false;
        const auto& label = CategoryLabels[static_cast<int>(*hovered)];
        const auto name = Label(label.ru, label.en);
        constexpr int pad = 7;
        const Box card = InventoryLayout::PlaceTooltip({1, 1, screen->psizex - 2, screen->psizey - 2},
            point.x, point.y, Width(name) + 2 * pad, lineHeight + 2 * pad, 13);
        Place(tooltipText, card);
        tooltipText.ClrPrintwin();
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Fill(card, 0xFF202318);
        Frame(card, Rule);
        zrenderer->SetAlphaBlendSource(alpha);
        DrawText(tooltipText, card.x + pad, card.y + pad, name, card.width - 2 * pad, Bright);
        tooltipText.DrawItems();
        return true;
    }

    void ScrollBar(Box bar, int visible, int count, int top) {
        if (count <= visible || bar.height <= 0 || visible <= 0) return;
        const int thumb = std::clamp(bar.height * visible / count, (std::min)(12, bar.height), bar.height);
        const int y = bar.y + (bar.height - thumb) * top / (count - visible);
        Fill({bar.x + bar.width / 2, bar.y, 1, bar.height}, Rule);
        Fill({bar.x + bar.width / 2 - 1, y, 3, thumb}, Bronze);
    }

    int ItemAt(POINT p) const { return grid.ItemAt(p.x, p.y, firstRow, static_cast<int>(entries.size())); }

    void SetSelection(int index, bool reveal) {
        const int count = static_cast<int>(entries.size());
        if (count <= 0) {
            selected = -1;
            selectedItem = nullptr;
            selectedInstance = -1;
            return;
        }
        selected = std::clamp(index, 0, count - 1);
        selectedItem = Item(selected);
        selectedInstance = selectedItem->GetInstance();
        if (reveal) {
            const int row = selected / grid.columns;
            firstRow = std::clamp(firstRow, (std::max)(0, row - grid.rows + 1), row);
        }
    }

    struct Line { std::string text; unsigned long ink; };

    void Wrap(std::vector<Line>& lines, std::string_view source, int width, unsigned long ink) {
        std::string line;
        for (std::size_t start = 0; start < source.size();) {
            const auto end = source.find_first_of(" \t\r\n", start);
            const auto word = source.substr(start, end == std::string_view::npos ? source.size() - start : end - start);
            if (!word.empty()) {
                const auto next = line.empty() ? std::string(word) : line + " " + std::string(word);
                if (!line.empty() && Width(next) > width) {
                    lines.push_back({std::move(line), ink});
                    line.assign(word);
                } else {
                    line = next;
                }
            }
            if (end == std::string_view::npos) break;
            if (source[end] == '\n' && !line.empty()) {
                lines.push_back({std::move(line), ink});
                line.clear();
            }
            start = end + 1;
        }
        if (!line.empty()) lines.push_back({std::move(line), ink});
    }

    std::vector<Line> ItemDetails(oCItem& item, int amount, int width, const std::string& tradePrice) {
        std::vector<Line> lines;
        const auto wrap = [&](std::string text, unsigned long ink = Paper) {
            if (cyrillic) Normalize(text);
            Wrap(lines, text, width, ink);
        };
        const auto add = [&](const wchar_t* ru, const char* en, int value, unsigned long ink = Paper) {
            wrap(Label(ru, en) + "  " + std::to_string(value), ink);
        };
        const std::string name = item.name.ToChar();
        const auto recipe = NativeRecipeTooltip(item);
        const auto title = recipe ? name + recipe->knownSuffix : name;
        const auto* product = recipe && recipe->firstProductLine < ITM_TEXT_MAX
            ? ExistingRecipeProduct(recipe->product) : nullptr;
        wrap(title, Bright);
        if (!tradePrice.empty()) wrap(tradePrice, Bronze);
        if (item.flags & ITM_FLAG_ACTIVE) {
            wrap(Label(L"Экипировано", "Equipped"), Equipped);
        }
        if (ReadableDocument(item)) {
            if (WasDocumentRead(item)) wrap(Label(L"Прочитано", "Read"), Paper);
            else wrap(Label(L"Не прочитано", "Unread"), Bronze);
        }
        const bool weapon = Classify(item) == Category::Weapons;
        const int damage = weapon ? WeaponDamage(item) : 0;
        if (weapon) {
            const auto parts = std::count_if(std::begin(item.damage), std::end(item.damage), [](int value) { return value != 0; });
            std::string total = Label(L"Урон", "Damage") + "  " + std::to_string(damage);
            for (int i = 0; i < oEDamageIndex_MAX; ++i) {
                if (parts == 1 && damage != 0 && item.damage[i] == damage) {
                    total += " (" + Label(DamageLabels[i].ru, DamageLabels[i].en) + ")";
                }
            }
            wrap(std::move(total));
            for (int i = 0; i < oEDamageIndex_MAX; ++i) {
                if (item.damage[i] && (parts != 1 || item.damage[i] != damage)) {
                    add(DamageLabels[i].ru, DamageLabels[i].en, item.damage[i]);
                }
            }
            if (item.mainflag & ITM_CAT_NF && item.range > 0) add(L"Дальность удара", "Melee reach", item.range);
        }
        const oCItem* worn = nullptr;
        if (!(item.flags & ITM_FLAG_ACTIVE)) {
            if (IsHelmet(item)) worn = EquippedHelmet(*player);
            else if (IsBodyArmor(item)) worn = EquippedGear::WornArmor(*player);
        }
        if (worn == &item) worn = nullptr;
        std::array<bool, oEDamageIndex_MAX> shownProtection{};
        for (int i = 0; i < oEDamageIndex_MAX; ++i) {
            const auto protection = item.protection[i];
            const auto delta = worn ? static_cast<std::int64_t>(protection) - worn->protection[i] : 0;
            if (!protection && !delta) continue;
            auto line = Label(DamageLabels[i].ru, DamageLabels[i].en) + "  " + std::to_string(protection);
            if (delta != 0) {
                line += delta > 0 ? " (+" : " (";
                line += std::to_string(delta) + ")";
            }
            wrap(std::move(line), delta > 0 ? Equipped : delta < 0 ? Missing : Paper);
            shownProtection[i] = true;
        }
        for (int i = 0; i < ITM_COND_MAX; ++i) {
            const int attribute = item.cond_atr[i], required = item.cond_value[i];
            if (required <= 0 || attribute <= 0 || attribute >= NPC_ATR_MAX) continue;
            const auto& label = AttributeLabels[attribute];
            const int current = player->GetAttribute(attribute);
            wrap(Label(L"Требуется", "Requires") + "  " + Label(label.ru, label.en) + " " + std::to_string(required),
                 current < required ? Missing : Paper);
        }
        if (item.mag_circle > 0) {
            const int circle = player->GetTalentSkill(oCNpcTalent::NPC_TAL_MAGE);
            add(L"Круг магии", "Circle of magic", item.mag_circle, circle < item.mag_circle ? Missing : Paper);
        }
        for (int i = 0; i < ITM_COND_MAX; ++i) {
            const int attribute = item.change_atr[i], change = item.change_value[i];
            if (!change || attribute < 0 || attribute >= NPC_ATR_MAX) continue;
            const auto& label = AttributeLabels[attribute];
            wrap(Label(label.ru, label.en) + (change > 0 ? "  +" : "  ") + std::to_string(change));
        }
        const std::string description = item.GetDescription().ToChar();
        if (description != name && description != title) wrap(description);
        const auto hasRequirement = [&](int attribute, int value) {
            for (int i = 0; i < ITM_COND_MAX; ++i) {
                if (item.cond_atr[i] == attribute && item.cond_value[i] == value) return true;
            }
            return false;
        };
        const auto repeatsProtection = [&](std::string_view label, int value) {
            using InventoryTrade::RepeatsProtection;
            for (int i = 0; i < oEDamageIndex_MAX; ++i) {
                if (!shownProtection[i] || value != item.protection[i]) continue;
                const auto& caption = ProtectionLabels[i];
                const auto matches = [&](const std::string& name) {
                    return RepeatsProtection(label, value, item.protection[i], name);
                };
                if (matches(Label(DamageLabels[i].ru, DamageLabels[i].en))
                    || matches(Label(caption.ru, caption.en))
                    || matches(ScriptProtectionLabel(caption.symbol))) return true;
            }
            return false;
        };
        for (int i = 0; i < ITM_TEXT_MAX; ++i) {
            const bool useProduct = product && i >= recipe->firstProductLine && i < ITM_TEXT_MAX - 1;
            const std::string text = useProduct ? product->text[i].ToChar() : item.GetText(i).ToChar();
            if (text.empty() || text == name || text == title || text == description) continue;
            const int value = useProduct ? product->count[i] : item.GetCount(i);
            const auto label = InventoryTrade::StatLabel(text);
            if (repeatsProtection(label, value)) continue;
            if (value > 0 && ((weapon && value == damage && label == Label(L"Урон", "Damage"))
                || (value == item.value && (label == Label(L"Цена", "Value") || label == "Price"))
                || (hasRequirement(NPC_ATR_STRENGTH, value) && label == Label(L"Необходимо силы", "Strength required"))
                || (hasRequirement(NPC_ATR_DEXTERITY, value) && label == Label(L"Необходимо ловкости", "Dexterity required")))) continue;
            wrap(value != 0 ? text + "  " + std::to_string(value) : text);
        }
        if (tradePrice.empty() && item.value > 0) {
            if (amount > 1) add(L"Цена за штуку", "Value per item", item.value);
            else add(L"Цена", "Value", item.value);
        }
        if (item.weight > 0) add(L"Вес", "Weight", item.weight);
        return lines;
    }

    void DrawTooltip(oCItem* item, int amount, std::optional<POINT> point, const std::string& tradePrice = {}) {
        const int instance = item ? item->GetInstance() : -1;
        if (tooltipItem != item || tooltipInstance != instance) {
            tooltipItem = item;
            tooltipInstance = instance;
            tooltipTop = tooltipMaxTop = 0;
        }
        if (!item || !point) return;
        const int gap = std::clamp(screen->psizey / 64, 10, 24);
        const int pad = std::clamp(screen->psizey / 110, 6, 12);
        const int cardWidth = (std::min)(std::clamp(screen->psizex * 2 / 5, 260, 480), screen->psizex / 2 - gap - 2);
        const int maxWidth = cardWidth - 2 * pad;
        const int maxRows = (screen->psizey * 3 / 4 - 2 * pad) / lineHeight;
        const auto lines = ItemDetails(*item, amount, maxWidth, tradePrice);
        if (lines.empty() || maxRows < 3) return;
        int width = 0;
        for (const auto& line : lines) width = (std::max)(width, Width(line.text));
        const int count = static_cast<int>(lines.size());
        const bool scrolls = count > maxRows;
        const int rows = scrolls ? maxRows - 1 : count;
        const auto scrollHint = scrolls ? Label(L"Shift + колесо", "Shift + wheel") : std::string{};
        if (scrolls) width = (std::max)(width, Width(scrollHint));
        width = (std::min)(width, maxWidth);
        tooltipMaxTop = count - rows;
        tooltipTop = std::clamp(tooltipTop, 0, tooltipMaxTop);

        const Box card = InventoryLayout::PlaceTooltip({1, 1, screen->psizex - 2, screen->psizey - 2},
            point->x, point->y, width + 2 * pad, (rows + scrolls) * lineHeight + 2 * pad, gap);
        Place(tooltipText, card);
        tooltipText.ClrPrintwin();
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Fill(card, Rule);
        Fill({card.x + 1, card.y + 1, card.width - 2, card.height - 2}, 0xFF202318);
        zrenderer->SetAlphaBlendSource(alpha);
        for (int row = 0; row < rows; ++row) {
            const auto& line = lines[tooltipTop + row];
            DrawText(tooltipText, card.x + pad, card.y + pad + row * lineHeight, line.text, width, line.ink);
        }
        if (scrolls) {
            DrawText(tooltipText, card.x + pad, card.y + pad + rows * lineHeight, scrollHint, width, Bronze);
        }
        tooltipText.DrawItems();
    }

    void DrawQuantitySlider(Box slider, int amount, int maximum) {
        const int center = slider.y + slider.height / 2;
        const int position = InventoryLayout::QuantityPosition(slider, amount, maximum);
        Fill({slider.x, center - 2, slider.width, 4}, Rule);
        Fill({slider.x, center - 2, position - slider.x + 1, 4}, Bronze);
        Fill(InventoryLayout::QuantityThumb(slider, position), Bright);
    }

    void DrawQuantity(std::optional<POINT> point) {
        const auto& edit = *quantity;
        const auto [card, number, slider, confirm, cancel] = QuantityLayout();
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Fill(card, 0xFF202318);
        Frame(card, Bronze);
        const auto hit = [&](Box box) { return point && box.Hit(point->x, point->y); };
        Fill(number, 0xFF141710);
        Frame(number, edit.typing || hit(number) ? Bronze : Rule);
        const int amount = edit.typing ? InventoryLayout::QuantityFromText(edit.digits, edit.maximum) : edit.amount;
        DrawQuantitySlider(slider, amount, edit.maximum);
        Fill(confirm, 0xFF35351F);
        Frame(confirm, hit(confirm) ? Bright : Bronze);
        Frame(cancel, hit(cancel) ? Bright : Rule);
        zrenderer->SetAlphaBlendSource(alpha);

        Place(quantityText, card);
        quantityText.ClrPrintwin();
        const auto write = [&](Box area, const std::string& label, unsigned long ink, bool center = false) {
            const int x = area.x + (center ? (std::max)(4, (area.width - Width(label)) / 2) : 4);
            DrawText(quantityText, x, area.y + (area.height - lineHeight) / 2,
                     label, area.Right() - x - 4, ink);
        };
        const int row = number.height;
        write({number.x, number.y - 2 * row, number.width, row},
              edit.returning ? Label(L"Вернуть в инвентарь", "Return to inventory") : Label(L"Отложить на продажу", "Set aside for sale"), Bronze);
        write({number.x, number.y - row, number.width, row}, edit.item->name.ToChar(), Paper);
        const auto current = edit.typing ? edit.digits + "|" : std::to_string(amount);
        write(number, current + " / " + std::to_string(edit.maximum), Bright, true);
        write(confirm, edit.returning ? Label(L"Вернуть", "Return") : Label(L"Отложить", "Set aside"), Bright, true);
        write(cancel, Label(L"Отмена", "Cancel"), Paper, true);
        quantityText.DrawItems();
    }

public:
    bool IsHelpOpen() const { return helpOpen; }
    bool IsSearchFocused() const { return searchFocused; }
    void BlurSearch() {
        if (std::exchange(searchFocused, false)) EndSearchKeyboard();
    }

    void FocusSearch(oCNpcInventory& inv) {
        if (!std::exchange(searchFocused, true)) BeginSearchKeyboard();
        inv.SetHandleEventTop();
    }

    static std::string EditedSearchText(int key, std::string next) {
        if (key == KEY_BACK) {
            if (!next.empty()) next.pop_back();
        } else if (key == KEY_DELETE) {
            next.clear();
        } else {
            // HandleEvent receives a DirectInput scan code, not a character.
            // Translate on the game thread using the active Windows keyboard layout.
            if (key <= 0 || key >= 0x80) return next;
            BYTE state[256]{};
            if (!GetKeyboardState(state)) return next;
            if ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU)) & 0x8000) return next;
            if (GetAsyncKeyState(VK_SHIFT) & 0x8000) state[VK_SHIFT] |= 0x80;
            else state[VK_SHIFT] &= 0x7F;
            const auto layout = GetKeyboardLayout(0);
            const auto scan = static_cast<UINT>(key);
            const auto vk = MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, layout);
            if (!vk) return next;
            wchar_t letters[8]{};
            // Don't alter the game's Windows dead-key buffer.
            const int count = ToUnicodeEx(vk, scan, state, letters, 8, 4, layout);
            for (int i = 0; i < count && i < 8 && next.size() < 64; ++i) {
                if (letters[i] < L' ' || letters[i] == 0x7F) continue;
                char byte = 0;
                BOOL substituted = FALSE;
                if (WideCharToMultiByte(1251, WC_NO_BEST_FIT_CHARS, &letters[i], 1, &byte, 1, nullptr, &substituted)
                    && !substituted) next.push_back(byte);
            }
        }
        return next;
    }

    void EditSearch(int key, oCNpcInventory& inv) {
        ChangeSearch(EditedSearchText(key, searchText), inv);
    }

    void ToggleHelp() {
        BlurSearch();
        helpOpen = !helpOpen;
        helpClose = {};
        helpTop = helpLast = 0;
    }

    void ScrollHelp(int lines) { helpTop = std::clamp(helpTop + lines, 0, helpLast); }

    void DrawHelp(std::optional<POINT> point) {
        if (!helpOpen) return;
        const int padding = std::clamp(screen->psizey / 80, 8, 16);
        constexpr int scrollWidth = 9;
        const int textWidth = InventoryLayout::HelpCardWidth(screen->psizex, padding) - 2 * padding - scrollWidth;
        std::vector<Line> lines;
        const auto add = [&](const wchar_t* ru, const char* en) {
            auto text = Label(ru, en);
            if (cyrillic) Normalize(text);
            Wrap(lines, text, textWidth, Paper);
        };
        add(L"ЛКМ или Enter - использовать. Наведение - свойства предмета.",
            "Click or Enter to use. Hover to see item details.");
        add(L"Колесо листает вещи. Shift + колесо листает длинную подсказку.",
            "Wheel scrolls items. Shift + wheel scrolls long tooltips.");
        add(L"Ctrl+F или щелчок по строке - поиск по имени. Enter или Esc - выйти из строки. Delete - очистить.",
            "Ctrl+F or click the field to search by name. Enter or Esc leaves the field. Delete clears it.");
        add(L"Щелчок по вкладке или Tab меняет категорию. Стрелки выбирают предмет.",
            "Click a tab or press Tab to change category. Arrows select an item.");
        add(L"Shift + ЛКМ откладывает вещь на продажу или возвращает её из вкладки «На продажу».",
            "Shift + click sets items aside for sale or returns them from the For sale tab.");
        add(L"Перетащите предмет на слот F1-F10. ПКМ очищает слот. В игре F1-F10 используют предмет.",
            "Drag an item to an F1-F10 slot. Right-click to clear it. In game, F1-F10 use the item.");
        add(L"ЛКМ по доспеху открывает выбор брони и внешнего вида. Упаковку можно открыть одну или все сразу.",
            "Click armor to choose its stats or appearance. Open one loot package or the whole stack.");
        add(L"В сундуке или при обыске кнопка «Взять всё» собирает добычу.",
            "Use Take all in a chest or loot window to collect all items.");

        const auto card = InventoryLayout::PlaceHelpCard(screen->psizex, screen->psizey, padding, lineHeight,
            static_cast<int>(lines.size()));
        helpClose = card.close;
        helpLast = static_cast<int>(lines.size()) - card.rows;
        helpTop = std::clamp(helpTop, 0, helpLast);
        Place(tooltipText, card.frame);
        tooltipText.ClrPrintwin();
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Fill(card.frame, 0xFF202318);
        Frame(card.frame, Bronze);
        DrawCloseButton(helpClose, point);
        Fill({card.body.x, card.version.y - padding / 2, card.version.width, 1}, Rule);
        ScrollBar({card.body.Right() - scrollWidth, card.body.y, scrollWidth, card.body.height},
            card.rows, static_cast<int>(lines.size()), helpTop);
        zrenderer->SetAlphaBlendSource(alpha);

        DrawText(tooltipText, card.body.x, helpClose.y, Label(L"Помощь по инвентарю", "Inventory help"),
            helpClose.x - card.body.x - padding, Bright);
        for (int row = 0; row < card.rows; ++row) {
            const auto& line = lines[helpTop + row];
            DrawText(tooltipText, card.body.x, card.body.y + row * lineHeight, line.text, textWidth, line.ink);
        }
        DrawText(tooltipText, card.version.x, card.version.y,
            Label(L"Версия инвентаря ", "Inventory version ") + G2NRI_VERSION, card.version.width, Bronze);
        tooltipText.DrawItems();
    }

    enum class CursorPaint { None, System, Fallback };
    CursorPaint DrawCursor(std::optional<POINT> point) {
        if (!point) return CursorPaint::None;
        CURSORINFO info{};
        info.cbSize = sizeof(info);
        if (GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING) && info.hCursor) return CursorPaint::System;
        if (!cursor.backTex) return CursorPaint::None;
        const int size = std::clamp(screen->psizey / 42, 16, 48);
        const auto alpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        Place(cursor, {static_cast<int>(point->x), static_cast<int>(point->y), size, size});
        cursor.Blit();
        zrenderer->SetAlphaBlendSource(alpha);
        return CursorPaint::Fallback;
    }

    InventoryPanel() {
        InitSprite(panel, "G2NRI_PANEL.TGA", 248);
        InitSprite(solid, "G2NRI_SOLID.TGA");
        InitSprite(cursor, "G2NRI_CURSOR.TGA");
        InitSprite(goldIcon, "G2NRI_COIN.TGA");
        InitSprite(lockedMarker, "G2NRI_LOCKED.TGA");
        InitSprite(unreadMarker, "G2NRI_UNREAD.TGA");
        InitSprite(equippedMarker, "G2NRI_EQUIPPED.TGA");
        InitSprite(upgradeMarker, "G2NRI_UPGRADE.TGA");
        for (int i = 0; i < CategoryCount; ++i) InitSprite(tabIcons[i], CategoryTextures[i]);
    }

    bool Ready() const { return panel.backTex && solid.backTex; }

    oCItem* Item(int index) const {
        return index >= 0 && index < static_cast<int>(entries.size()) ? nativeItems[entries[index].nativeIndex] : nullptr;
    }

    int Amount(int index) const { return Item(index) ? entries[index].quantity : 0; }

    oCItem* PressSource(POINT point) const {
        return helpOpen || itemMenu || quantity || category == Category::Sale ? nullptr : Item(ItemAt(point));
    }

    bool IsPickingQuantity() const { return quantity.has_value(); }
    bool IsItemMenuOpen() const { return itemMenu.has_value(); }
    void CancelItemMenu() { itemMenu.reset(); }
    oCItem* SelectedItem() const { return Item(selected); }
    int SelectedAmount() const { return Amount(selected); }

    bool SelectNative(oCNpcInventory& inv) const {
        if (category == Category::Sale || quantity || !Item(selected)) return false;
        inv.selectedItem = entries[selected].nativeIndex;
        inv.CheckSelectedItem();
        return inv.GetSelectedItem() == Item(selected);
    }

    void Layout() {
        panel.SetFont(screen->GetFont());
        textView.SetFont(screen->GetFont());
        tooltipText.SetFont(screen->GetFont());
        quantityText.SetFont(screen->GetFont());
        inset = std::clamp(screen->psizey / 80, 8, 20);
        lineHeight = (std::max)(12, panel.GetFont()->GetFontY()) + 4;
        const int margin = std::clamp(screen->psizex / 72, 10, 36);
        const int target = std::clamp(screen->psizey / 14, 42, 128);
        const int gap = std::clamp(screen->psizey / 360, 2, 5);
        const int scrollWidth = (std::max)(8, inset / 2);
        const int width = (std::max)(430, 7 * (target + gap) - gap + 2 * inset + scrollWidth);
        const int w = (std::min)(screen->psizex - 2 * margin, width);
        tabs = InventoryLayout::FitCategoryTabs(w - 2 * inset, CategoryTabHeight(), true);
        const int searchHeight = lineHeight + 6;
        const int bodyTop = inset + lineHeight + 5 + searchHeight + 5 + tabs.height + 7;
        const int footerSpace = inset + lineHeight + 11;
        const int hotbarTop = InventoryLayout::PlaceHotbar(screen->psizex, screen->psizey).bounds.y - gap - 3;
        const int available = (std::min)(screen->psizey * 77 / 100, hotbarTop - inset);
        grid = InventoryLayout::MakeGrid({inset, bodyTop, w - 2 * inset - scrollWidth,
                                          available - bodyTop - footerSpace}, target, gap);
        const int h = grid.area.Bottom() + footerSpace;
        bounds = InventoryLayout::PlacePanel(screen->psizex, screen->psizey, w, h, margin);
        bounds.y = (std::max)(inset, (std::min)(bounds.y, hotbarTop - h));
        Place(panel, bounds);
        Place(textView, bounds);
        grid.area.x += bounds.x;
        grid.area.y += bounds.y;
        const int top = bounds.y + inset;
        const int closeWidth = lineHeight + 8;
        close = {bounds.Right() - inset - closeWidth, top, closeWidth, lineHeight};
        searchBox = {bounds.x + inset, close.Bottom() + 5, w - 2 * inset, searchHeight};
        searchClear = {searchBox.Right() - searchHeight, searchBox.y, searchHeight, searchHeight};
        tabs.MoveBy(bounds.x + inset, searchBox.Bottom() + 5);
        listBar = {grid.area.Right(), grid.area.y, scrollWidth, grid.area.height};
    }

    void Refresh(oCNpcInventory& inv) {
        nativeItems.clear();
        entries.clear();
        counts.fill(0);
        wallet = 0;
        const int currency = oCItemContainer::GetCurrencyInstance();
        std::array<bool, InventoryHistory::History::MaximumRecent> recentSeen{};
        std::map<int, int> remainingSale, ownedForSale;
        bool foundCyrillic = false;
        const auto query = InventorySearch::Trim(searchText);
        for (auto* node = inv.contents->GetNextInList(); node; node = node->GetNextInList()) {
            auto* item = node->GetData();
            const int index = static_cast<int>(nativeItems.size());
            nativeItems.push_back(item);
            if (!item || item->amount <= 0) continue;
            const auto categoryOfItem = Classify(*item);
            const int instance = item->GetInstance();
            if (currency >= 0 && instance == currency) wallet += item->amount;
            const int reserved = history.ForSale(instance);
            int forSale = 0;
            if (reserved > 0 && !(item->flags & ITM_FLAG_ACTIVE)) {
                auto& owned = ownedForSale[instance];
                owned += (std::min)(item->amount, INT_MAX - owned);
                auto& remaining = remainingSale.try_emplace(instance, reserved).first->second;
                forSale = InventoryLayout::AllocateSale(item->amount, remaining);
            }
            if (forSale > 0) ++counts[static_cast<int>(Category::Sale)];
            const int available = item->amount - forSale;
            const int rank = history.Rank(instance);
            const bool recent = available > 0 && rank >= 0 && !std::exchange(recentSeen[rank], true);
            if (available > 0) {
                ++counts[static_cast<int>(Category::All)];
                ++counts[static_cast<int>(categoryOfItem)];
                if (recent) ++counts[static_cast<int>(Category::Recent)];
            }
            if (!foundCyrillic) {
                const std::string_view name(item->name.ToChar());
                foundCyrillic = std::any_of(name.begin(), name.end(), [](unsigned char c) { return c >= 0xC0; });
            }
            const bool matches = category == Category::All || category == categoryOfItem || (category == Category::Recent && recent);
            const int amount = category == Category::Sale ? forSale : matches ? available : 0;
            if (amount > 0 && (query.empty() || InventorySearch::Matches(item->name.ToChar(), query))) {
                entries.push_back({index, categoryOfItem, categoryOfItem == Category::Weapons ? WeaponDamage(*item) : 0, rank, amount});
            }
        }
        if (history.HasSale() && CanOverlayHeroInventory(inv) && inv.GetNumItemsInPackString() == 0)
            history.ReconcileSale(ownedForSale);
        if (!nativeItems.empty()) cyrillic = foundCyrillic;
        InventoryLayout::Sort(entries, category);
        firstRow = std::clamp(firstRow, 0, grid.LastRow(static_cast<int>(entries.size())));
        int match = -1;
        if (selectedItem) {
            const auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) {
                return nativeItems[e.nativeIndex] == selectedItem && selectedItem->GetInstance() == selectedInstance;
            });
            if (it != entries.end()) match = static_cast<int>(it - entries.begin());
        }
        SetSelection(match >= 0 ? match : selected >= 0 ? selected : firstRow * grid.columns, false);
        if (itemMenu && (Item(selected) != itemMenu->item || itemMenu->item->GetInstance() != itemMenu->instance)) {
            itemMenu.reset();
        }
        if (useSelection) SelectNative(inv);
        if (quantity) {
            const auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& entry) {
                auto* item = nativeItems[entry.nativeIndex];
                return item == quantity->item && item->GetInstance() == quantity->instance
                    && !(item->flags & ITM_FLAG_ACTIVE);
            });
            if (it == entries.end()) quantity.reset();
            else {
                quantity->maximum = it->quantity;
                quantity->amount = (std::min)(quantity->amount, quantity->maximum);
            }
        }
    }

    void ChangeCategory(Category next, oCNpcInventory& inv) {
        if (next == category) return;
        category = next;
        firstRow = tooltipTop = 0;
        selected = -1;
        selectedItem = nullptr;
        useSelection = true;
        Refresh(inv);
    }

    void CycleCategory(oCNpcInventory& inv) { ChangeCategory(InventoryLayout::NextCategory(category), inv); }

    void RememberPosition() const { lastInventoryPosition = beforeSearch.value_or(InventoryPosition{category, firstRow}); }

    void MoveSelection(int dx, int dy, oCNpcInventory& inv) {
        useSelection = true;
        SetSelection((std::max)(0, selected) + dx + dy * grid.columns, true);
        SelectNative(inv);
    }

    void Scroll(POINT p, int wheel) {
        if (helpOpen) {
            ScrollHelp(-3 * wheel);
            return;
        }
        if (itemMenu || quantity || !wheel || !bounds.Hit(p.x, p.y)) return;
        if (tooltipMaxTop > 0 && (GetKeyState(VK_SHIFT) & 0x8000)) {
            auto* item = Item(ItemAt(p));
            if (item && item == tooltipItem && item->GetInstance() == tooltipInstance) {
                tooltipTop = std::clamp(tooltipTop - 3 * wheel, 0, tooltipMaxTop);
                return;
            }
        }
        firstRow = std::clamp(firstRow - wheel, 0, grid.LastRow(static_cast<int>(entries.size())));
    }

    bool QuantityKey(int key, oCNpcInventory& inv) {
        if (!quantity) return false;
        Refresh(inv);
        if (!quantity) return true;
        if (key == KEY_ESCAPE) quantity.reset();
        else if (key == KEY_RETURN || key == KEY_NUMPADENTER) ConfirmQuantity();
        else if (quantity->typing) EditQuantityDigits(quantity->digits, quantity->replaceText, key);
        return true;
    }

    void DragQuantity(std::optional<POINT> point, bool down) {
        if (!quantity || !quantity->dragging) return;
        if (point) quantity->amount = InventoryLayout::QuantityAt(QuantityLayout().slider, point->x, quantity->maximum);
        if (!down || !point) quantity->dragging = false;
    }

    Command Click(POINT p, bool shift, oCNpcInventory& inv) {
        if (helpOpen) {
            if (helpClose.Hit(p.x, p.y)) ToggleHelp();
            return Command::None;
        }
        if (itemMenu) return ClickItemMenu(p);
        if (quantity) {
            const auto [card, number, slider, confirm, cancel] = QuantityLayout();
            if (confirm.Hit(p.x, p.y)) ConfirmQuantity();
            else if (cancel.Hit(p.x, p.y)) quantity.reset();
            else if (number.Hit(p.x, p.y)) {
                if (!quantity->typing) quantity->digits = std::to_string(quantity->amount);
                quantity->typing = quantity->replaceText = true;
            } else if (InventoryLayout::QuantitySliderHitArea(slider).Hit(p.x, p.y)) {
                quantity->typing = false;
                quantity->dragging = true;
                DragQuantity(p, true);
            }
            return Command::None;
        }
        if (close.Hit(p.x, p.y)) return Command::Close;
        if (searchBox.Hit(p.x, p.y)) {
            if (!searchText.empty() && searchClear.Hit(p.x, p.y)) ChangeSearch({}, inv);
            FocusSearch(inv);
            return Command::None;
        }
        BlurSearch();
        if (HelpButton(HelpLabel()).Hit(p.x, p.y)) {
            ToggleHelp();
            inv.SetHandleEventTop();
            return Command::None;
        }
        if (const auto tab = tabs.Hit(p.x, p.y)) {
            ChangeCategory(*tab, inv);
            return Command::None;
        }
        if (listBar.Hit(p.x, p.y)) {
            const int last = grid.LastRow(static_cast<int>(entries.size()));
            if (last > 0) firstRow = std::clamp(MulDiv(p.y - listBar.y, last, (std::max)(1, listBar.height - 1)), 0, last);
            return Command::None;
        }
        const int index = ItemAt(p);
        auto* item = Item(index);
        if (!item) return Command::None;
        useSelection = true;
        SetSelection(index, false);
        const bool returning = category == Category::Sale;
        if (!shift) {
            if (returning) return Command::None;
            const bool package = IsOpenablePackage(*item);
            if (!package && !IsBodyArmor(*item) && !IsHelmet(*item)) return Command::Use;
            itemMenu.emplace(ItemMenu{p, item, item->GetInstance(), package});
            inv.SetHandleEventTop();
            return Command::None;
        }
        if (item->flags & ITM_FLAG_ACTIVE) return Command::None;
        const int instance = item->GetInstance(), amount = Amount(index);
        if (amount == 1) MoveToSale(instance, amount, returning);
        else if (amount > 1) {
            quantity.emplace(QuantityEdit{item, instance, amount, amount, p, returning});
            inv.SetHandleEventTop();
        }
        return Command::None;
    }

    void Draw(oCNpcInventory& inv, std::optional<POINT> point, bool dragging) {
        Layout();
        Refresh(inv);
        if (helpOpen) point.reset();
        textView.ClrPrintwin();
        const int hover = point ? ItemAt(*point) : -1;
        const auto previousAlpha = zrenderer->GetAlphaBlendSource();
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        panel.Blit();
        const int left = bounds.x + inset;
        const int coinSize = std::clamp(lineHeight - 4, 14, 24);
        DrawMarker(goldIcon, left, close.y + (close.height - coinSize) / 2, coinSize);
        const int amountX = left + coinSize + 6;
        Text(amountX, close.y, InventoryLayout::FormatGold(wallet), close.x - amountX, Bright);
        DrawCloseButton(close, point);
        Fill({left, close.Bottom() + 1, bounds.width - 2 * inset, 1}, Rule);
        const auto uiPoint = itemMenu || quantity || dragging ? std::nullopt : point;
        DrawSearch(uiPoint);
        DrawTabs(tabs, category, counts, uiPoint);
        Fill({left, grid.area.y - 3, bounds.width - 2 * inset, 1}, Rule);
        const int first = firstRow * grid.columns, slots = grid.columns * grid.rows;
        for (int slot = 0; slot < slots; ++slot) {
            const int index = first + slot;
            const auto cell = grid.Cell(slot);
            auto* item = Item(index);
            const bool equipped = item && (item->flags & ITM_FLAG_ACTIVE);
            Fill(cell, equipped ? 0xFF292D1E : 0xFF1D2018);
            Frame(cell, index == hover ? Bright : index == selected && useSelection ? Bronze : Rule);
            if (!item) continue;
            const int amount = Amount(index);
            if (amount > 1) {
                Text(cell.x + 3, cell.Bottom() - lineHeight, std::to_string(amount), cell.width - 7, Bright, true);
            }
        }
        if (entries.empty() && !InventorySearch::Trim(searchText).empty()) {
            const auto message = Label(L"Ничего не найдено", "No items found");
            Text(grid.area.x, grid.area.y + 6, message, grid.area.width - 6, Bronze);
        }
        ScrollBar(listBar, grid.rows, (static_cast<int>(entries.size()) + grid.columns - 1) / grid.columns, firstRow);
        const auto helpLabel = HelpLabel();
        const auto helpButton = HelpButton(helpLabel);
        const bool helpHover = !itemMenu && !quantity && !dragging && point && helpButton.Hit(point->x, point->y);
        Fill({left, helpButton.y - 5, bounds.width - 2 * inset, 1}, Rule);
        if (helpHover) Fill(helpButton, 0xFF35351F);
        Frame(helpButton, helpHover ? Bright : Rule);
        Text(helpButton.x + 6, helpButton.y, helpLabel, helpButton.width - 12, helpHover ? Bright : Bronze);
        zrenderer->SetAlphaBlendSource(previousAlpha);

        oCItem::SetLightingSwell(FALSE);
        for (int slot = 0; slot < slots; ++slot) {
            auto* item = Item(first + slot);
            if (!item) continue;
            const auto cell = grid.Cell(slot);
            Place(preview, {cell.x + 3, cell.y + 4, cell.width - 6, cell.height - 9});
            DrawItemPreview(*item, inv.rndWorld, preview);
        }
        oCItem::SetLightingSwell(TRUE);
        zrenderer->SetAlphaBlendSource(zRND_ALPHA_SOURCE_MATERIAL);
        const EquippedGear gear(*player);
        for (int slot = 0; slot < slots; ++slot) {
            const int index = first + slot;
            if (auto* item = Item(index)) {
                const auto& entry = entries[index];
                const bool upgrade = gear.IsUpgrade(*item, entry.category, entry.damage);
                DrawItemMarkers(*item, grid.Cell(slot), upgrade);
            }
        }
        zrenderer->SetAlphaBlendSource(previousAlpha);
        textView.DrawItems();
        if (helpOpen) return;
        if (itemMenu) DrawItemMenu(point);
        else if (quantity) DrawQuantity(point);
        else if (dragging || (point && DrawTabTooltip(tabs, *point))) DrawTooltip(nullptr, 0, std::nullopt);
        else DrawTooltip(Item(hover), Amount(hover), point);
    }
};

#include "inventory_trade.hpp"

void ApplyMouseAcquisition() {
    reinterpret_cast<int(__cdecl*)()>(0x004D3D30)();
}

void ReleaseInventoryDirectInput(zCInput& input, bool disableEngineMouse) {
    if (disableEngineMouse) input.SetDeviceEnabled(zINPUT_MOUSE, FALSE);
    if (GetGameVersion() != Engine_G2A) return;
    // Gothic II Addon report-version DirectInput mouse, also used by the
    // native SetAcquireMouse helper and the charstats/choice cursor owners.
    if (!InventoryMouse::UnacquireDirectInput(reinterpret_cast<void***>(0x008D1D70))) {
        ApplyMouseAcquisition();
    }
}

class InventorySession {
    InventoryMouse::MouseEvents events;
    InventoryMouse::InventoryPointer cursor;
    HWND window = InventoryMouse::WindowRoot(hWndApp);
    RECT client{};
    bool active = false, listening = false, center = true;
    InventoryMouse::DeviceHandoff<zCInput> mouseHandoff;
    bool leftHeld = false, rightHeld = false;
    struct Press {
        oCItem* item;
        int instance;
        InventoryLayout::PointerMotion motion;
        bool dragging = false;
    };
    std::optional<Press> pressedItem;

    struct CursorStats {
        unsigned system = 0, fallback = 0, none = 0, paused = 0;
        ULONGLONG totalMs = 0, maxMs = 0;
    } stats;

    void FlushCursorStats() {
        static unsigned sessions = 0;
        const auto count = stats.system + stats.fallback + stats.none;
        if (count && sessions < 32) {
            ++sessions;
            wchar_t executable[MAX_PATH]{};
            const DWORD size = GetModuleFileNameW(nullptr, executable, MAX_PATH);
            if (size && size < MAX_PATH) {
                try {
                    const auto path = std::filesystem::path(executable).parent_path() / L"G2NRinventory-cursor.log";
                    std::ofstream log(path, std::ios::app);
                    if (log) log << "Inventory " << G2NRI_VERSION << " frames=" << count
                                 << " system=" << stats.system << " fallback=" << stats.fallback
                                 << " none=" << stats.none << " paused=" << stats.paused
                                 << " avg_draw_ms=" << (static_cast<double>(stats.totalMs) / count)
                                 << " max_draw_ms=" << stats.maxMs << '\n';
                } catch (...) {} // diagnostic only; never prevent release
            }
        }
        stats = {};
    }

    bool ReleaseMouse(bool reacquire = true) {
        if (!std::exchange(active, false)) return false;
        cursor.Leave();
        FlushCursorStats();
        if (!mouseHandoff.End(zinput) || !zinput || zinput->GetDeviceEnabled(zINPUT_MOUSE)) return false;
        zinput->SetDeviceEnabled(zINPUT_MOUSE, TRUE);
        if (reacquire) ApplyMouseAcquisition();
        return true;
    }

    std::optional<POINT> ScreenPoint(std::optional<POINT> position) const {
        if (!position || !PtInRect(&client, *position)) return std::nullopt;
        return POINT{MulDiv(position->x - client.left, screen->psizex, client.right - client.left),
                     MulDiv(position->y - client.top, screen->psizey, client.bottom - client.top)};
    }

    std::optional<POINT> ClickPoint(std::optional<POINT> event, int button, bool& held) const {
        // Use one input path for the press. Sampling a press that already arrived via the hook can fire it twice.
        if (listening) return ScreenPoint(event);
        const bool down = (GetAsyncKeyState(button) & 0x8000) != 0;
        const bool edge = down && !held;
        held = down;
        return edge ? Position() : std::nullopt;
    }

    bool PrepareMouse() {
        const bool focused = InventoryMouse::HasFocus(window);
        if (events.TakeFocusLoss() || !focused) {
            ReleaseMouse(focused);
            // The focus message already discarded old events. If focus is
            // back, any newly buffered clicks belong to the active window.
            if (!focused) events.Discard();
            panel.BlurSearch();
            trade.BlurSearch();
            panel.DragQuantity(std::nullopt, false);
            trade.DragQuantity(std::nullopt, false);
            pressedItem.reset();
        }
        if (active && !mouseHandoff.IsCurrent(zinput)) ReleaseMouse(false);
        if (!zinput || !focused || !InventoryMouse::ClientBounds(window, client)) {
            return false;
        }
        if (!active) {
            listening = events.Restart(window);
            const bool enabled = zinput->GetDeviceEnabled(zINPUT_MOUSE) != 0;
            mouseHandoff.Begin(zinput, enabled);
            // The engine/wrapper may still own the physical device even
            // when zINPUT_MOUSE is already logically disabled.
            ReleaseInventoryDirectInput(*zinput, enabled);
            cursor.Enter(window, client, std::exchange(center, false));
            leftHeld = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            rightHeld = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            active = true;
        } else if (mouseHandoff.TakeReturned(zinput, zinput->GetDeviceEnabled(zINPUT_MOUSE) != 0)) {
            // PollHook runs before this. Handle a native/menu hand-off
            // back to the game while this inventory remains on top.
            ReleaseInventoryDirectInput(*zinput, true);
        }
        cursor.KeepVisible(window);
        return true;
    }

public:
    InventoryPanel panel;
    TradePanel trade{panel};
    bool closeLootRequested = false;

    struct PackageOpening {
        oCItem* item;
        int instance, remaining;
    };
    std::optional<PackageOpening> opening;

    ~InventorySession() { StopMouse(); }

    bool StopMouse(bool reacquire = true) {
        events.Stop();
        return ReleaseMouse(reacquire);
    }

    bool HasFocus() const { return InventoryMouse::HasFocus(window); }

    void KeepCursorVisible() {
        if (active && HasFocus() && mouseHandoff.IsCurrent(zinput)) cursor.KeepVisible(window);
    }

    void FinishCursorDraw(ULONGLONG started) {
        KeepCursorVisible();
        const auto point = Position(); // refresh after expensive model draws
        if (!point) return;
        const auto paint = panel.DrawCursor(point);
        if (paint == InventoryPanel::CursorPaint::System) ++stats.system;
        else if (paint == InventoryPanel::CursorPaint::Fallback) ++stats.fallback;
        else ++stats.none;
        if (ogame && ogame->IsOnPause()) ++stats.paused;
        const auto elapsed = GetTickCount64() - started;
        stats.totalMs += elapsed;
        stats.maxMs = (std::max)(stats.maxMs, elapsed);
    }

    std::optional<POINT> Position() const {
        POINT point{};
        if (!active || !HasFocus() || !GetCursorPos(&point)) return std::nullopt;
        return ScreenPoint(point);
    }

    bool IsDragging() const { return pressedItem && pressedItem->dragging; }

    void ToggleHelp() {
        pressedItem.reset();
        panel.DragQuantity(std::nullopt, false);
        panel.ToggleHelp();
    }

    oCItem* DraggedItem(oCNpcInventory& inv) const {
        if (!IsDragging()) return nullptr;
        for (auto* node = inv.inventory.GetNextInList(); node; node = node->GetNextInList()) {
            auto* item = node->GetData();
            if (item == pressedItem->item && item->GetInstance() == pressedItem->instance && item->amount > 0) return item;
        }
        return nullptr;
    }

    bool PollPair() {
        if (!PrepareMouse()) return false;
        const auto input = events.Take();
        if (ClickPoint(input.rightClick, VK_RBUTTON, rightHeld)) return trade.Back();
        const auto click = ClickPoint(input.leftClick, VK_LBUTTON, leftHeld);
        const auto wheel = ScreenPoint(input.wheelPosition);
        if (click || (wheel && input.wheel)) {
            const bool wasConfirming = trade.HasConfirmation();
            trade.Refresh();
            trade.Layout();
            if (wasConfirming && !trade.HasConfirmation()) return false;
            if (click && trade.Click(*click)) return true;
            if (wheel && input.wheel) trade.Scroll(*wheel, input.wheel);
        }
        trade.DragQuantity(Position(), (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
        trade.Pump();
        return false;
    }

    Command Poll(oCNpcInventory& inv) {
        if (!PrepareMouse()) return Command::None;
        const auto input = events.Take();
        if (const auto right = ClickPoint(input.rightClick, VK_RBUTTON, rightHeld)) {
            if (std::exchange(pressedItem, std::nullopt)) return Command::None;
            if (panel.IsHelpOpen()) {
                panel.ToggleHelp();
                return Command::None;
            }
            if (panel.IsItemMenuOpen()) {
                panel.CancelItemMenu();
                return Command::None;
            }
            if (panel.IsSearchFocused()) {
                panel.BlurSearch();
                return Command::None;
            }
            if (!panel.IsPickingQuantity()) {
                const int slot = InventoryLayout::PlaceHotbar(screen->psizex, screen->psizey).Hit(right->x, right->y);
                if (slot >= 0) {
                    history.SetHotbar(slot, -1);
                    return Command::None;
                }
            }
            if (!panel.QuantityKey(KEY_ESCAPE, inv)) return Command::Close;
            return Command::None;
        }
        const auto wheel = ScreenPoint(input.wheelPosition);
        const auto point = Position();
        const bool held = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool wasHeld = std::exchange(leftHeld, held);
        const auto click = listening ? ScreenPoint(input.leftClick) : held && !wasHeld ? point : std::nullopt;
        const bool released = listening ? input.leftRelease.has_value() : wasHeld && !held;
        const auto pointer = listening && released ? ScreenPoint(input.leftRelease) : point;
        panel.DragQuantity(point, held);
        if (click || (pressedItem && released) || (wheel && input.wheel)) {
            const bool wasChoosingAction = panel.IsItemMenuOpen();
            panel.Layout();
            panel.Refresh(inv);
            if (wasChoosingAction && !panel.IsItemMenuOpen()) return Command::None;
        }
        const bool shift = input.leftClick ? input.leftShift : (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        if (click) {
            pressedItem.reset();
            if (!shift) {
                if (auto* item = panel.PressSource(*click)) {
                    panel.BlurSearch();
                    pressedItem = Press{item, item->GetInstance(), {click->x, click->y}};
                }
            }
            if (!pressedItem) return panel.Click(*click, shift, inv);
        }
        if (pressedItem) {
            const int threshold = std::clamp(screen->psizey / 160, 4, 9);
            if (input.leftMotion) {
                const int thresholdX = (std::max)(1, MulDiv(threshold, client.right - client.left, screen->psizex));
                const int thresholdY = (std::max)(1, MulDiv(threshold, client.bottom - client.top, screen->psizey));
                pressedItem->dragging |= input.leftMotion->MovedBy(thresholdX, thresholdY);
            }
            if (pointer && (held || released)) {
                pressedItem->motion.Extend(pointer->x, pointer->y);
                pressedItem->dragging |= pressedItem->motion.MovedBy(threshold, threshold);
            }
            if (!released) return Command::None;
            auto* dragged = DraggedItem(inv);
            const auto started = *std::exchange(pressedItem, std::nullopt);
            if (!pointer) return Command::None;
            if (started.dragging) {
                const int slot = InventoryLayout::PlaceHotbar(screen->psizex, screen->psizey).Hit(pointer->x, pointer->y);
                if (slot >= 0 && dragged && StockFor(inv, started.instance).item) {
                    history.SetHotbar(slot, started.instance);
                }
            } else if (auto* item = panel.PressSource(*pointer); item == started.item && item->GetInstance() == started.instance) {
                return panel.Click(*pointer, false, inv);
            }
            return Command::None;
        }
        if (wheel && input.wheel) panel.Scroll(*wheel, input.wheel);
        return Command::None;
    }
};

// Release engine objects on the game thread, before the renderer and input
// are destroyed. DLL static destructors can run after both are gone.
InventorySession* session = nullptr;
HotbarPanel* hotbar = nullptr;
bool shuttingDown = false;
bool endingGameSession = false;
bool inMainMenu = false;
bool closingInventory = false;
std::array<bool, HotbarSlots> functionHeld{};

struct PackedHotbarEpoch {
    oCNpcInventory* owner = nullptr;
    zCWorld* world = nullptr;
    zCParser* scripts = nullptr;
    std::string packed;
    std::array<int, HotbarSlots> bindings{};
    InventoryNative::PackedPreviewDelay delay;
};

PackedHotbarEpoch packedHotbarEpoch;

bool AppearanceAvailable() {
    return !shuttingDown && !endingGameSession && (!gameMan || !gameMan->exitGame);
}

bool InventoryAvailable() {
    return AppearanceAvailable() && !inMainMenu && !closingInventory && !rebuildingNativeCategories;
}

bool CloseSession(bool reacquire = true) {
    std::unique_ptr<InventorySession> closing(std::exchange(session, nullptr));
    bool restoreMouse = false;
    if (closing) {
        closing->panel.BlurSearch();
        closing->trade.BlurSearch();
        if (!closing->trade.Pair().other) closing->panel.RememberPosition();
        restoreMouse = closing->StopMouse(reacquire);
    }
    ReleaseNativeCategoryLease();
    return restoreMouse;
}

bool PreparePairSession(const InventoryPair& pair, bool fromInputPoll = false) {
    if (session && session->trade.Pair().Matches(pair) && pair.CanOverlay()) return true;
    CloseSession();
    if (!pair.IsActive()) return false;
    auto next = std::make_unique<InventorySession>();
    if (!next->trade.Open(pair)) return false;
    auto& inv = *pair.hero;
    if (!AcquireNativeCategoryLease(inv, pair.other, fromInputPoll) || !pair.CanOverlay()) {
        ReleaseNativeCategoryLease();
        return false;
    }
    if (inv.GetNumItemsInPackString() > 0) inv.UnpackAllItems();
    if (!pair.CanOverlay()) { ReleaseNativeCategoryLease(); return false; }
    next->trade.Refresh();
    next->trade.Layout();
    session = next.release();
    return true;
}

HotbarPanel& GetHotbar() {
    if (!hotbar) hotbar = new HotbarPanel();
    return *hotbar;
}

void ReleaseInventoryUi(bool reacquireMouse = false) {
    CloseSession(reacquireMouse);
    delete std::exchange(hotbar, nullptr);
    packedHotbarEpoch = {};
    functionHeld.fill(false);
}

void ResetInventoryUiForWorld() { ReleaseInventoryUi(); }

void BeginInventoryShutdown() {
    if (std::exchange(shuttingDown, true)) return;
    RestoreHelmetVisual();
    ReleaseInventoryUi();
}

int __fastcall InventoryKey(oCNpcInventory*, void*, int);
auto KeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpcInventory::HandleEvent), &InventoryKey, Union::HookType::Hook_Detours);

bool IsLootInput(oCItemContainer* container) {
    if (!session) return false;
    const auto& pair = session->trade.Pair();
    return pair.IsLoot() && pair.Contains(container) && pair.CanOverlay();
}

bool InventorySearchBlocksKey(int key);

InventoryInput::PairKey BoundPairKey(unsigned short logical, bool loot) {
    using InventoryInput::PairKey;
    switch (logical) {
    case zLOGICKEY_LEFT:
    case zLOGICKEY_STRAFELEFT: return PairKey::Left;
    case zLOGICKEY_RIGHT:
    case zLOGICKEY_STRAFERIGHT: return PairKey::Right;
    case zLOGICKEY_UP: return PairKey::Up;
    case zLOGICKEY_DOWN: return PairKey::Down;
    case zLOGICKEY_ACTION: return PairKey::Confirm;
    case zLOGICKEY_END:
    case zLOGICKEY_INVENTORY: return loot ? PairKey::Close : PairKey::AsIs;
    default: return PairKey::AsIs;
    }
}

int NormalizePairInventoryKey(int key, const TradePanel& panel) {
    if (!zinput) return key;
    using InventoryInput::PairKey;
    const bool loot = panel.Pair().IsLoot();
    const bool mouse = key >= MIN_MOUSE_BTNS_AND_CODES && key < MAX_MOUSE_BTNS_AND_CODES;
    const bool dedicated = key == KEY_ESCAPE || key == KEY_TAB || key == KEY_RETURN || key == KEY_NUMPADENTER
        || key == KEY_LEFT || key == KEY_RIGHT || key == KEY_UP || key == KEY_DOWN
        || (key == KEY_R && panel.Pair().CanTakeAll());
    const bool typing = panel.IsEditingQuantity();
    const bool textKey = typing && (key == KEY_BACK || key == KEY_DELETE || QuantityDigit(key) >= 0);
    const auto mapped = InventoryInput::RoutePairKey(dedicated, mouse, typing,
        BoundPairKey(zinput->GetFirstBindedLogicalKey(key), loot), textKey);
    switch (mapped) {
    case PairKey::Left: return KEY_LEFT;
    case PairKey::Right: return KEY_RIGHT;
    case PairKey::Up: return KEY_UP;
    case PairKey::Down: return KEY_DOWN;
    case PairKey::Confirm: return KEY_RETURN;
    case PairKey::Close: return KEY_ESCAPE;
    default: return key;
    }
}

int HandleLootKey(int key) {
    if (InventorySearchBlocksKey(key) || !session->HasFocus() || session->closeLootRequested) return TRUE;
    key = NormalizePairInventoryKey(key, session->trade);
    const bool wasConfirming = session->trade.HasConfirmation();
    if (key == KEY_RETURN || key == KEY_NUMPADENTER) session->trade.Refresh();
    if (wasConfirming && !session->trade.HasConfirmation()) return TRUE;
    if (session->trade.Key(key)) session->closeLootRequested = true;
    return TRUE;
}

int __fastcall ChestKey(oCItemContainer*, void*, int);
auto ChestKeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCItemContainer::HandleEvent), &ChestKey, Union::HookType::Hook_Detours);

int __fastcall ChestKey(oCItemContainer* container, void* edx, int key) {
    return IsLootInput(container) ? HandleLootKey(key) : ChestKeyHook(container, edx, key);
}

int __fastcall CorpseKey(oCNpcContainer*, void*, int);
auto CorpseKeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpcContainer::HandleEvent), &CorpseKey, Union::HookType::Hook_Detours);

int __fastcall CorpseKey(oCNpcContainer* container, void* edx, int key) {
    return IsLootInput(container) ? HandleLootKey(key) : CorpseKeyHook(container, edx, key);
}

int __fastcall StealKey(oCStealContainer*, void*, int);
auto StealKeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCStealContainer::HandleEvent), &StealKey, Union::HookType::Hook_Detours);

int __fastcall StealKey(oCStealContainer* container, void* edx, int key) {
    return IsLootInput(container) ? HandleLootKey(key) : StealKeyHook(container, edx, key);
}

void TakeFromNpc(oCItemContainer& source, oCItem* expected) {
    if (!zinput) return;
    if (!source.IsActive()) source.Activate();
    if (source.GetSelectedItem() != expected) return;
    // Each native action takes one item and handles equipped loot or detection.
    source.SetTransferCount(0);
    if (source.GetMode() == INV_MODE_PLUNDER) {
        CorpseKeyHook(static_cast<oCNpcContainer*>(&source), nullptr, MOUSE_BUTTONLEFT);
    } else {
        StealKeyHook(static_cast<oCStealContainer*>(&source), nullptr, MOUSE_BUTTONLEFT);
    }
}

void CloseLoot(oCItemContainer* loot) {
    CloseSession();
    if (!loot || ActiveLoot() != loot) return;
    if (loot->GetMode() == INV_MODE_PLUNDER) {
        player->CloseDeadNpc();
        return;
    }
    if (loot->GetMode() == INV_MODE_STEAL) {
        if (auto* victim = static_cast<oCStealContainer*>(loot)->GetOwner()) {
            victim->StopTheft(player, FALSE);
            return;
        }
    }
    loot->Close();
    player->CloseInventory();
    // Close the chest through the same state change as the engine's End key.
    if (auto* mob = player->GetInteractMob()) {
        auto* message = new oCMobMsg(oCMobMsg::EV_STARTSTATECHANGE, player);
        message->from = mob->GetState();
        message->to = message->from - 1;
        mob->GetEM()->OnMessage(message, player);
    }
}

void UseSelected(oCNpcInventory& inv) {
    if (!session || !zinput || NativeInventoryLocked(player) || !PersonalInventory(&inv)
        || !session->panel.SelectNative(inv)) return;
    auto* input = zinput;
    // The native inventory recognizes its mouse action when the input edge is set.
    constexpr int button = MOUSE_BUTTONLEFT;
    const int pressed = input->KeyPressed(button);
    if (!pressed) input->SetKey(button, TRUE);
    KeyHook(&inv, nullptr, button);
    if (!pressed && zinput == input) {
        input->SetKey(button, FALSE);
        input->KeyToggled(button);
    }
}

void ApplyHelmetCommand(oCItem& selected, Command command) {
    if (!CanStyleHero(player) || NativeInventoryLocked(player) || IsNativeHeadProp(&selected)) return;
    auto* npc = player;
    auto* equipped = EquippedHelmet(*npc);
    if (command == Command::HelmetReset) {
        SelectHelmetLook(std::nullopt);
        return;
    }
    if (command == Command::ArmorSkin) {
        const std::string mesh = selected.file.ToChar();
        if (InventoryHistory::ValidHelmetLook(mesh)) SelectHelmetLook(mesh);
        return;
    }
    if (command == Command::ArmorFull && equipped == &selected) {
        RestoreHelmetVisual();
        npc->UnequipItem(&selected);
        if (player == npc) {
            const auto& look = history.GetHelmetLook();
            if (EquippedHelmet(*npc) != &selected && look && look->empty()) SelectHelmetLook(std::nullopt);
            else SyncHelmetAppearance();
        }
        return;
    }
    if (command != Command::ArmorFull && command != Command::ArmorOnly) return;
    if (equipped != &selected) {
        if (!npc->CanUse(&selected)) { npc->DisplayCannotUse(); return; }
        RestoreHelmetVisual();
        npc->EquipItem(&selected);
    }
    if (player != npc) return;
    const bool selectedEquipped = EquippedHelmet(*npc) == &selected;
    if (selectedEquipped && command == Command::ArmorFull) SelectHelmetLook(std::nullopt);
    else if (selectedEquipped && !history.GetHelmetLook()) SelectHelmetLook(std::string{});
    else SyncHelmetAppearance();
}

void PumpPackageOpening(oCNpcInventory& inv) {
    auto* active = session;
    auto* npc = player;
    if (!active || !active->opening || !active->HasFocus() || !npc || &npc->inventory2 != &inv) return;
    if (NativeInventoryLocked(npc)) {
        active->opening.reset();
        return;
    }

    constexpr int packagesPerFrame = 8;
    for (int i = 0; i < packagesPerFrame && active->opening; ++i) {
        const auto pending = *active->opening;
        const auto stock = StockFor(inv, pending.instance, pending.item);
        if (!stock.item || !IsOpenablePackage(*stock.item)) {
            active->opening.reset();
            return;
        }
        if (--active->opening->remaining == 0) active->opening.reset();
        const bool opened = ConsumeInstantly(*npc, *stock.item);
        if (session != active || player != npc) return;
        if (!opened) {
            active->opening.reset();
            return;
        }
        if (!InventoryAvailable() || !PersonalInventory(&inv)) return;
    }
}

void InventoryHelpKey(oCNpcInventory& inv) {
    if (!session->HasFocus()) return;
    const bool held = (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
    if (std::exchange(functionHeld[0], held)) return;
    session->ToggleHelp();
    if (session->panel.IsHelpOpen()) inv.SetHandleEventTop();
}

InventorySearch::KeyboardCapture searchKeyboard;

bool InventorySearchBlocksKey(int key) { return searchKeyboard.Blocks(key); }

// G2A 2.6 fix. Ikarus MEM_KeyPressed reads this byte table directly, and
// MEM_InsertKeyEvent inserts into this zCArray<int>. A handled event alone
// therefore cannot hide the press from camera controls and scripts.
auto& NativeKeyboardState() {
    return *reinterpret_cast<InventorySearch::KeyboardCapture::KeyState*>(0x008D1678);
}

auto& NativeKeyQueue() {
    return *reinterpret_cast<zCArray<int>*>(0x008D1D50);
}

bool PhysicalSearchKeyDown(int key, unsigned char state) {
    const auto scan = static_cast<UINT>(key < 0x80 ? key : 0xE000 | (key & 0x7F));
    const auto vk = MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, GetKeyboardLayout(0));
    return vk ? (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0 : state != 0;
}

void MaskSearchKeyboard(zCInput_Win32& input, std::vector<int>* textKeys) {
    using InventorySearch::KeyboardCapture;
    const auto held = searchKeyboard.Mask(NativeKeyboardState(), PhysicalSearchKeyDown,
        [&](int key) { input.KeyToggled(key); });
    if (searchKeyboard.Blocks(input.m_iLastKey)
        || (KeyboardCapture::IsKeyboard(input.m_iLastKey) && held[KeyboardCapture::ScanCode(input.m_iLastKey)])) {
        input.m_iLastKey = 0;
    }
    auto& queue = NativeKeyQueue();
    if (queue.parray && queue.numInArray > 0 && queue.numInArray <= queue.numAlloc) {
        queue.numInArray = searchKeyboard.FilterQueue(queue.parray, queue.numInArray, held,
            [&](int key) { if (textKeys) textKeys->push_back(key); });
    }
}

void BeginSearchKeyboard() {
    searchKeyboard.Begin();
    if (zinput) MaskSearchKeyboard(*static_cast<zCInput_Win32*>(zinput), nullptr);
}

void EndSearchKeyboard() {
    searchKeyboard.End([](int key, unsigned char state) {
        return state != 0 || PhysicalSearchKeyDown(key, state);
    });
}

void SearchTextKey(InventoryPanel& panel, oCNpcInventory& inv, int key) {
    if (key == KEY_ESCAPE || key == KEY_RETURN || key == KEY_NUMPADENTER || key == KEY_TAB) {
        panel.BlurSearch();
        searchKeyboard.IgnoreUntilRelease(key);
    } else {
        panel.EditSearch(key, inv);
    }
}

void __fastcall RouteSearchKeyboard(zCInput_Win32*, void*);
auto SearchKeyboardHook = Union::CreateHook(
    SIGNATURE_OF(&zCInput_Win32::ProcessInputEvents), &RouteSearchKeyboard, Union::HookType::Hook_Detours);

void __fastcall RouteSearchKeyboard(zCInput_Win32* input, void* edx) {
    if (input != zinput || !searchKeyboard.IsActive()) {
        SearchKeyboardHook(input, edx);
        return;
    }
    if (session && !InventoryMouse::HasFocus(hWndApp)) {
        session->panel.BlurSearch();
        session->trade.BlurSearch();
    }
    if (session && session->trade.IsSearchFocused() && !session->trade.Pair().CanOverlay())
        session->trade.BlurSearch();

    // Preserve the native keyboard's previous physical state only while its
    // producer runs, then hide it again before callbacks and scripts can poll.
    searchKeyboard.BeforePoll(NativeKeyboardState());
    SearchKeyboardHook(input, edx);
    std::vector<int> textKeys;
    MaskSearchKeyboard(*input, &textKeys);
    for (int key : textKeys) {
        if (!session || !player) break;
        if (session->trade.IsSearchFocused() && session->trade.Pair().CanOverlay()) {
            if (key == KEY_ESCAPE || key == KEY_RETURN || key == KEY_NUMPADENTER || key == KEY_TAB) {
                session->trade.BlurSearch();
                searchKeyboard.IgnoreUntilRelease(key);
            } else session->trade.EditSearch(key);
        } else if (session->panel.IsSearchFocused() && PersonalInventory(&player->inventory2)) {
            SearchTextKey(session->panel, player->inventory2, key);
        } else break;
    }
}

int __fastcall InventoryKey(oCNpcInventory* inv, void* edx, int key) {
    if (searchKeyboard.Blocks(key)) return TRUE;
    if (IsLootInput(inv)) return HandleLootKey(key);
    if (!session || session->trade.Pair().other || !PersonalInventory(inv) || !zinput) return KeyHook(inv, edx, key);
    auto& panel = session->panel;
    if (key == KEY_F1) {
        InventoryHelpKey(*inv);
        return TRUE;
    }
    if (panel.IsHelpOpen()) {
        const auto logical = zinput->GetFirstBindedLogicalKey(key);
        if (key == KEY_ESCAPE || logical == zLOGICKEY_INVENTORY) panel.ToggleHelp();
        else if (key == KEY_UP || key == KEY_DOWN) panel.ScrollHelp(key == KEY_UP ? -1 : 1);
        return TRUE;
    }
    if (panel.IsItemMenuOpen()) {
        if (key == KEY_ESCAPE || zinput->GetFirstBindedLogicalKey(key) == zLOGICKEY_INVENTORY) panel.CancelItemMenu();
        return TRUE;
    }
    if (panel.QuantityKey(key, *inv)) return TRUE;
    if (key == KEY_F && (GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000)) {
        panel.FocusSearch(*inv);
        searchKeyboard.IgnoreUntilRelease(key);
        return TRUE;
    }
    const auto logical = zinput->GetFirstBindedLogicalKey(key);
    if (key == KEY_ESCAPE) {
        player->CloseInventory();
        return TRUE;
    }
    // Native Archolos Home/End + Shift would switch CATINV away from the
    // canonical list behind our lease. Leave those shortcuts alone outside it.
    if (key == KEY_HOME || key == KEY_END) {
        const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0
            || zinput->KeyPressed(KEY_LSHIFT) || zinput->KeyPressed(KEY_RSHIFT);
        const bool ownsNativeLease = nativeCategoryLease && !categoryReleasePending
            && CurrentCategoryApi(nativeCategoryLease->api) && NativeModes(nativeCategoryLease->api).IsAll();
        if (InventoryInput::OwnsNativeCategoryShortcut(ownsNativeLease, shift, true)) return TRUE;
    }
    if (logical == zLOGICKEY_INVENTORY) return KeyHook(inv, edx, key);
    if (key >= MIN_MOUSE_BTNS && key < MAX_MOUSE_BTNS) return TRUE;
    if ((logical == zLOGICKEY_ACTION || logical == zLOGICKEY_SMOVE) && !panel.SelectNative(*inv)) return TRUE;
    switch (key) {
    case KEY_TAB: panel.CycleCategory(*inv); return TRUE;
    case KEY_RETURN:
    case KEY_NUMPADENTER: UseSelected(*inv); return TRUE;
    case KEY_LEFT: panel.MoveSelection(-1, 0, *inv); return TRUE;
    case KEY_RIGHT: panel.MoveSelection(1, 0, *inv); return TRUE;
    case KEY_UP: panel.MoveSelection(0, -1, *inv); return TRUE;
    case KEY_DOWN: panel.MoveSelection(0, 1, *inv); return TRUE;
    default: break;
    }
    switch (logical) {
    case zLOGICKEY_LEFT:
    case zLOGICKEY_STRAFELEFT: panel.MoveSelection(-1, 0, *inv); return TRUE;
    case zLOGICKEY_RIGHT:
    case zLOGICKEY_STRAFERIGHT: panel.MoveSelection(1, 0, *inv); return TRUE;
    case zLOGICKEY_UP: panel.MoveSelection(0, -1, *inv); return TRUE;
    case zLOGICKEY_DOWN: panel.MoveSelection(0, 1, *inv); return TRUE;
    default: return KeyHook(inv, edx, key);
    }
}

int __fastcall TradeKey(oCViewDialogTrade*, void*, int);
auto TradeKeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCViewDialogTrade::HandleEvent), &TradeKey, Union::HookType::Hook_Detours);

int __fastcall TradeKey(oCViewDialogTrade* dialog, void* edx, int key) {
    if (!session || session->trade.Pair().shop != dialog || !session->trade.Pair().CanOverlay())
        return TradeKeyHook(dialog, edx, key);
    if (InventorySearchBlocksKey(key) || !session->HasFocus()) return TRUE;
    if (key == KEY_F && (GetAsyncKeyState(VK_CONTROL) & 0x8000)
        && !(GetAsyncKeyState(VK_MENU) & 0x8000) && session->trade.FocusSelectedSearch()) {
        searchKeyboard.IgnoreUntilRelease(key);
        return TRUE;
    }
    key = NormalizePairInventoryKey(key, session->trade);
    const bool wasConfirming = session->trade.HasConfirmation();
    if (key == KEY_RETURN || key == KEY_NUMPADENTER) session->trade.Refresh();
    if (wasConfirming && !session->trade.HasConfirmation()) return TRUE;
    if (session->trade.Key(key)) dialog->OnKeyEsc();
    return TRUE;
}

void __fastcall DrawInventory(oCItemContainer*, void*);
auto DrawHook = Union::CreateHook(
    SIGNATURE_OF(&oCItemContainer::Draw), &DrawInventory, Union::HookType::Hook_Detours);

void __fastcall DrawInventory(oCItemContainer* container, void* edx) {
    if (!InventoryAvailable()) {
        DrawHook(container, edx);
        return;
    }
    // The first container draw can run in the same frame as Open, before the next input poll.
    const auto pair = CurrentInventoryPair();
    if (session && ((!session->trade.Pair().other && container == (player ? &player->inventory2 : nullptr)
            && !PersonalInventory(container)) || (pair.other && !pair.CanOverlay()))) CloseSession();
    if (pair.other && pair.Contains(container) && PreparePairSession(pair)) {
        if (container == pair.hero) {
            const auto started = GetTickCount64();
            session->trade.Draw(session->Position());
            session->FinishCursorDraw(started);
        }
        return;
    }
    if (session && !session->trade.Pair().other && PersonalInventory(container)) {
        auto& inv = player->inventory2;
        const auto started = GetTickCount64();
        const auto point = session->Position();
        session->panel.Draw(inv, point, session->IsDragging());
        // The renderer can wrap and batch the native container pass. Draw the
        // editable bar here so its previews stay in the same pass as the grid.
        const bool helpOpen = session->panel.IsHelpOpen();
        GetHotbar().Draw(inv, helpOpen ? std::nullopt : point, session->DraggedItem(inv));
        if (helpOpen) session->panel.DrawHelp(point);
        session->FinishCursorDraw(started);
    } else {
        DrawHook(container, edx);
    }
}

void __fastcall DrawHotbarHud(oCGame*, void*);
auto DrawHudHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::UpdatePlayerStatus), &DrawHotbarHud, Union::HookType::Hook_Detours);

void __fastcall DrawHotbarHud(oCGame* game, void* edx) {
    DrawHudHook(game, edx);
    if (InventoryAvailable() && game == ogame && zrenderer && HotbarInWorld()) {
        GetHotbar().Draw(player->inventory2, std::nullopt, nullptr, false);
    }
}

int __fastcall HotbarKey(oCGame*, void*, int);
auto HotbarKeyHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::HandleEvent), &HotbarKey, Union::HookType::Hook_Detours);

int __fastcall HotbarKey(oCGame* game, void* edx, int key) {
    if (game == ogame && searchKeyboard.Blocks(key)) return TRUE;
    if (key == KEY_F1 && InventoryAvailable() && game == ogame && session && player
        && !session->trade.Pair().other && PersonalInventory(&player->inventory2)) {
        if (!session->panel.IsSearchFocused()) InventoryHelpKey(player->inventory2);
        return TRUE;
    }
    if (!InventoryAvailable() || key < KEY_F1 || key > KEY_F10 || game != ogame || history.Hotbar()[key - KEY_F1] < 0
        || ((GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_SHIFT)) & 0x8000)
        || !InventoryMouse::HasFocus(hWndApp) || !HotbarInWorld()) return HotbarKeyHook(game, edx, key);
    const int slot = key - KEY_F1;
    const bool held = (GetAsyncKeyState(VK_F1 + slot) & 0x8000) != 0;
    if (NativeInventoryLocked(player)) {
        functionHeld[slot] = held;
        return HotbarKeyHook(game, edx, key);
    }
    if (!std::exchange(functionHeld[slot], held)) UseHotbar(slot);
    return TRUE;
}

void __fastcall DoneHotbar(oCGame*, void*);
auto DoneHotbarHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::Done), &DoneHotbar, Union::HookType::Hook_Detours);

void __fastcall DoneHotbar(oCGame* game, void* edx) {
    if (game != ogame) {
        DoneHotbarHook(game, edx);
        return;
    }
    const bool previous = std::exchange(endingGameSession, true);
    RestoreHelmetVisual();
    ReleaseInventoryUi();
    DoneHotbarHook(game, edx);
    endingGameSession = previous;
}

void __fastcall InventoryMainMenu(CGameManager*, void*, int);
auto MainMenuHook = Union::CreateHook(
    SIGNATURE_OF(&CGameManager::Menu), &InventoryMainMenu, Union::HookType::Hook_Detours);

void __fastcall InventoryMainMenu(CGameManager* manager, void* edx, int mode) {
    const bool restoreMouse = InventoryAvailable() && InventoryMouse::HasFocus(hWndApp);
    const bool previous = std::exchange(inMainMenu, true);
    // The menu can start teardown before it returns. Release preview worlds and views first.
    ReleaseInventoryUi(restoreMouse);
    MainMenuHook(manager, edx, mode);
    if (manager->exitGame) BeginInventoryShutdown();
    inMainMenu = previous;
}

void __fastcall StopInventory(CGameManager*, void*);
auto StopInventoryHook = Union::CreateHook(
    SIGNATURE_OF(&CGameManager::Done), &StopInventory, Union::HookType::Hook_Detours);

void __fastcall StopInventory(CGameManager* manager, void* edx) {
    BeginInventoryShutdown();
    StopInventoryHook(manager, edx);
}

void __fastcall CloseInventory(oCNpcInventory*, void*);
auto CloseHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpcInventory::Close), &CloseInventory, Union::HookType::Hook_Detours);

void __fastcall CloseInventory(oCNpcInventory* inv, void* edx) {
    if (!player || inv != &player->inventory2 || !session || session->trade.Pair().other) {
        CloseHook(inv, edx);
        return;
    }
    // Keep input and draw hooks from creating another session before the native window closes.
    const bool previous = std::exchange(closingInventory, true);
    auto* input = zinput;
    const bool restoreMouse = CloseSession(false);
    CloseHook(inv, edx);
    closingInventory = previous;
    if (restoreMouse && InventoryAvailable() && player && inv == &player->inventory2
        && zinput == input && input->GetDeviceEnabled(zINPUT_MOUSE)
        && !zCMenu::GetActive() && InventoryMouse::HasFocus(hWndApp)) {
        ApplyMouseAcquisition();
    }
}

void RefreshPackedHotbarPreviews() {
    // Only the ordinary input/game loop after native polling may materialize
    // stored items. Never do this from HUD render, save/load, or another UI.
    if (!InventoryAvailable() || packedPreviewLoadDepth || trackingPaused || helmetVisualPaused
        || session || nativeCategoryLease || categoryReleasePending || !player) {
        packedHotbarEpoch.delay.Defer();
        return;
    }
    auto& inv = player->inventory2;
    const auto& bindings = history.Hotbar();
    const int length = inv.packString.Length();
    if (length <= 0 || static_cast<std::size_t>(length) > InventoryNative::MaxPlainPackBytes
        || std::none_of(bindings.begin(), bindings.end(), [](int id) { return id >= 0; })) {
        if (packedHotbarEpoch.owner) packedHotbarEpoch = {};
        return;
    }
    if (!HotbarInWorld() || ogame->loadNextLevel || !zinput || !parser || !parser->compiled
        || player->GetInteractMob() || player->interactItem || zCCSCamera::playing > 0
        || oCDocumentManager::GetDocumentManager().GetEnableHandleEvent()
        || (zCConsole::cur_console && zCConsole::cur_console->IsVisible())
        || !InventoryMouse::HasFocus(hWndApp) || NativeInventoryLocked(player)) {
        packedHotbarEpoch.delay.Defer();
        return;
    }
    auto* world = player->GetHomeWorld();
    if (world != ogame->GetWorld() || inv.contents != &inv.inventory) {
        packedHotbarEpoch.delay.Defer();
        return;
    }
    const std::string_view pack(inv.packString.ToChar(), static_cast<std::size_t>(length));
    if (packedHotbarEpoch.owner != &inv || packedHotbarEpoch.world != world || packedHotbarEpoch.scripts != parser
        || packedHotbarEpoch.packed != pack || packedHotbarEpoch.bindings != bindings) {
        packedHotbarEpoch = {&inv, world, parser, std::string(pack), bindings, {}};
    }
    if (packedHotbarEpoch.delay.checked) return;
    if (!CategoryVmIdle()) {
        packedHotbarEpoch.delay.Defer();
        return;
    }
    if (!packedHotbarEpoch.delay.CheckOnce(GetTickCount64())) return;
    // Do not unpack unrelated stock merely because it's there. Ideally the
    // bound stack is already materialized, or does not exist in this save.
    for (const int id : bindings) {
        if (id < 0) continue;
        const auto stock = StockFor(inv, id);
        if (stock.item || !InventoryNative::NeedsPackedPreview(id, false, PackedHotbarAmount(inv, id), stock.remainingReservation))
            continue;
        if (NativeUnpackReadyForPreview(inv) && IsPlainHotbarPack(inv, pack)) UnpackHotbarStock(inv);
        return;
    }
}

void __cdecl PollInventory();
auto PollHook = Union::CreateHook(
    reinterpret_cast<void*>(0x007A55C0), &PollInventory, Union::HookType::Hook_Detours);

void __cdecl PollInventory() {
    if (categoryReleasePending) ReleaseNativeCategoryLease();
    if (nativeCategoryLease && !InventoryMouse::HasFocus(hWndApp)) CloseSession(false);
    for (int i = 0; i < HotbarSlots; ++i) if (!(GetAsyncKeyState(VK_F1 + i) & 0x8000)) functionHeld[i] = false;
    PollHook();
    FinalizeNativeStockRefresh();
    RefreshPackedHotbarPreviews();
    if (!InventoryAvailable()) {
        if (AppearanceAvailable()) SyncHelmetAppearance();
        return;
    }
    SyncArmorAppearance();
    SyncHelmetAppearance();
    const auto pair = CurrentInventoryPair();
    if (pair.other) {
        if (!PreparePairSession(pair, true)) return;
        if (session->closeLootRequested || session->PollPair()) {
            if (pair.shop) {
                pair.shop->OnKeyEsc();
                CloseSession();
            } else CloseLoot(pair.other);
        } else if (!pair.IsActive()) {
            CloseSession();
        }
        return;
    }
    if (session && session->trade.Pair().other) CloseSession();
    if (!player || !PersonalInventoryContext(&player->inventory2)) {
        CloseSession();
        return;
    }
    auto& inv = player->inventory2;
    if (session && !PersonalInventory(&inv)) CloseSession();
    if (!session) {
        auto next = std::make_unique<InventorySession>();
        if (!next->panel.Ready() || !AcquireNativeCategoryLease(inv, nullptr, true)) return;
        // The engine owns these stacks. Materialize them once so every category can be listed.
        if (inv.GetNumItemsInPackString() > 0) inv.UnpackAllItems();
        if (!PersonalInventory(&inv)) { ReleaseNativeCategoryLease(); return; }
        next->panel.Layout();
        next->panel.Refresh(inv);
        session = next.release();
    }
    const auto result = session->Poll(inv);
    if (result == Command::Close) {
        player->CloseInventory();
        return;
    }
    if (result == Command::Use) UseSelected(inv);
    else if (result == Command::OpenAll) {
        auto* item = session->panel.SelectedItem();
        const int amount = session->panel.SelectedAmount();
        if (item && amount > 0 && IsOpenablePackage(*item)) {
            session->opening.emplace(InventorySession::PackageOpening{item, item->GetInstance(), amount});
        }
    } else if (result != Command::None) {
        if (auto* armor = session->panel.SelectedItem()) {
            if (IsHelmet(*armor)) ApplyHelmetCommand(*armor, result);
            else {
                const auto action = result == Command::ArmorFull ? ArmorAction::Full
                    : result == Command::ArmorOnly ? ArmorAction::Armor : ArmorAction::Skin;
                ApplyArmorAction(*player, *armor, action);
            }
        }
    }
    PumpPackageOpening(inv);
}

} // namespace
} // namespace GOTHIC_NAMESPACE
