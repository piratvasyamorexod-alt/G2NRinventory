"""Guard confirmed flat transfer flights and the inventory mesh pass."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
trade = (root / "src/inventory_trade.hpp").read_text(encoding="utf-8")
hero = (root / "src/Plugin.ipp").read_text(encoding="utf-8")
flight = trade.split("    void DrawTransferFlights() {", 1)[1].split("\n    }", 1)[0]
for token in ("RenderItem", "DrawItemPreview", "ui.preview", "rndWorld", "zrenderer",
              "SetLightingSwell", "DrawItems", "ClrPrintwin"):
    assert token not in flight, f"Purchase flight touched the inventory render pass via {token}"
assert "if (flights.empty()) return;" in flight, "Idle frames entered the flight pass"
assert "if (!pair.IsActive()) return;" in flight, "Closed container drew flights"
assert "if (!flight.started) flight.started = now;" in flight, "A batch lost its shared start time"
assert "deal->buy && (pair.shop || pair.CanTakeAll())" in trade, "An unsupported transfer got origins"
assert trade.count("flights.push_back(") == 1, "Duplicate transfer flight enqueue"
finish = trade.split("    void Finish(TransferResult result) {", 1)[1].split("\n    }", 1)[0]
assert "ShowTransferFlight(result, lot.received, lot.flightOrigin)" in finish
assert "lot.received += moved;" in trade
assert "DrawMissingVisualName" not in trade + hero, "Item names leaked back into grid cells"

draw = trade.split("    void Draw(std::optional<POINT> point) {", 1)[1]
assert draw.count("DrawItemPreview(") == 1, "Only the grid may draw item models"
assert draw.count("ui.textView.DrawItems()") == 2, "Extra trade text flush"
assert draw.index("DrawItemPreview(") < draw.index("DrawTransferFlights();") < draw.index("DrawDeal(point)")
assert "if (deal || !flights.empty())" not in draw, "A flight changed the modal text pass"

take_all = trade.split("    void BeginTakeAll() {", 1)[1].split("\n    }", 1)[0]
assert take_all.index("if (lots.empty()) return;") < take_all.index("Confirm();")
assert "CanTakeAll()" in trade and "mode == INV_MODE_CONTAINER || mode == INV_MODE_PLUNDER" in trade
transfer = trade.split("    int TransferOne(Lot& lot) {", 1)[1].split("\n    }", 1)[0]
assert transfer.index("TakeFromNpc(source, selected)") < transfer.index("lot.received += moved;")
assert transfer.index("source.TransferItem(") < transfer.index("lot.received += moved;")
assert transfer.index("shop->OnTransferRight(1)") < transfer.index("lot.received += moved;")
assert transfer.index("if (moved <= 0) return 0;") < transfer.index("lot.received += moved;")

def function(source, prefix):
    return source.split(prefix, 1)[1].split("\n}", 1)[0]

tracking = (root / "src/inventory_tracking.hpp").read_text(encoding="utf-8")
hotbar = (root / "src/inventory_hotbar.hpp").read_text(encoding="utf-8")
native = (root / "src/inventory_native.hpp").read_text(encoding="utf-8")
assert "GetStateEffectFunc" not in function(tracking, "bool ReadableDocument(")
assert "GetStateEffectFunc" not in function(hotbar, "HotbarAction ActionFor(")
assert hotbar.count("->GetStateEffectFunc(") == 1
assert function(hotbar, "bool ConsumeInstantly(").index("if (!consumed) return false;") < function(hotbar, "bool ConsumeInstantly(").index("->GetStateEffectFunc(")
assert "NativeValue(*states, item.nutrition)" in tracking
assert "NativeReadStates" in tracking and "UNREADDOCUMENTSLABELENABLED" in tracking
assert "change->second.inserted = true;" in tracking
assert "Refresh();" in trade and "if (!pair.CanOverlay()) return;" in take_all
assert "source.GetSelectedItem() != selected" in transfer
assert "NativeTransferReceipt receipt" in transfer and "receipt.received" in transfer
assert "CanOverlayHeroInventory(inv) && inv.GetNumItemsInPackString() == 0" in hero
assert "AcquireNativeCategoryLease(inv, pair.other, fromInputPoll)" in hero
assert "AcquireNativeCategoryLease(inv, nullptr, true)" in hero
category = (root / "src/inventory_native_category.hpp").read_text(encoding="utf-8")
assert "SIGNATURE_OF(&zCParser::SaveGlobalVars)" in category
assert "ReleaseNativeCategoryLease();" in function(hero, "bool CloseSession(")
assert category.index("WriteNativeModes(*api, {});") < category.index("UpdateNativeCategories(*api);")
assert "!CategoryVmIdle()" in category and "!fromInputPoll" in category
assert "SIGNATURE_OF(&zCParser::DoStack)" not in category
assert "currentHandler || frame[1] == stockHandler" in category
assert "SetContents(" not in category and "zoptions" not in category
assert "CallFunc(" not in native and "SetValue(" not in native
assert "ExistingRecipeProduct(recipe->product)" in hero

mouse = (root / "src/mouse_win32.hpp").read_text(encoding="utf-8")
capture = hero.split("    bool PrepareMouse() {", 1)[1].split("\npublic:", 1)[0]
assert "ReleaseInventoryDirectInput(*zinput, enabled);" in capture
assert "if (enabled)" not in capture
assert "mouseHandoff.TakeReturned" in capture
assert capture.index("ReleaseInventoryDirectInput(*zinput, enabled);") < capture.index("cursor.Enter(")
assert "mouseHandoff.End(zinput)" in hero
assert "slots[8]" in mouse and "SUCCEEDED(" in mouse
assert "center && GetCursorPos(&initial) && !PtInRect(&client, initial)" in mouse

assert hero.count("key = NormalizePairInventoryKey(key, session->trade);") == 2
assert hero.count("InventorySearchBlocksKey(key) || !session->HasFocus()") == 2
assert "key >= MIN_MOUSE_BTNS_AND_CODES && key < MAX_MOUSE_BTNS_AND_CODES" in hero
assert "BoundPairKey(zinput->GetFirstBindedLogicalKey(key), loot)" in hero
assert "case zLOGICKEY_ACTION: return PairKey::Confirm;" in hero
assert "case zLOGICKEY_STRAFERIGHT: return PairKey::Right;" in hero
assert "panel.IsEditingQuantity()" in hero
assert "bool IsEditingQuantity() const { return deal && !deal->started && deal->typing; }" in trade
assert "nativeCategoryLease && !categoryReleasePending" in hero
assert "if (InventoryInput::OwnsNativeCategoryShortcut(ownsNativeLease, shift, true)) return TRUE;" in hero

# Rendering may query packed stock, but must never trigger Add/Insert hooks.
hotbar_draw = hotbar.split("    void Draw(oCNpcInventory& inv,", 1)[1]
for forbidden in (".IsIn(", "UnpackAllItems", "Materialize", "CreateFromPackString"):
    assert forbidden not in hotbar_draw, f"Hotbar rendering mutated stock through {forbidden}"
assert "inv.GetPackedItemInfo(symbol->name, 0, amount, metadata)" in function(hotbar, "int PackedHotbarAmount(")
assert hotbar.count("inv.UnpackAllItems();") == 1
assert "inv.UnpackAllItems();" in function(hotbar, "void UnpackHotbarStock(")
assert "UnpackHotbarStock(inv)" in function(hotbar, "void UseHotbar(")
assert "NativeInventoryLocked(&npc)" in function(hotbar, "bool ConsumeInstantly(")
assert "NativeInventoryLocked(npc)" in function(hotbar, "void UseHotbar(")
assert "NativeInventoryLocked(player)" in function(hero, "void UseSelected(")
assert "NativeInventoryLocked(player)" in function(hero, "int __fastcall HotbarKey(oCGame* game,")
assert "CallFunc" not in function(native, "bool NativeInventoryLocked(")
armor = (root / "src/inventory_armor.hpp").read_text(encoding="utf-8")
helmet = function(armor, "void SyncHelmetAppearance(")
assert helmet.index("IsNativeHeadProp(helmetSlot)") < helmet.index("->SetNodeVisual(")
assert "RestoreHelmetVisual();" in helmet

# Keep the world HUD and hotkey gated by the same scene context; no VM call.
hotbar_context = function(hotbar, "bool HotbarInWorld(")
assert "player->IsInGlobalCutscene()" in hotbar_context
assert "NativeHotbarScene()" in hotbar_context
assert "HotbarInWorld()" in function(hero, "void __fastcall DrawHotbarHud(oCGame* game,")
assert "HotbarInWorld()" in function(hero, "int __fastcall HotbarKey(oCGame* game,")
native_scene = function(native, "bool NativeHotbarScene(")
assert "OCGAME__UPDATEPLAYERSTATUS_REPLACECHECKINGGLOBALCUTSCENE" in native_scene
assert "zCCSCamera::playing <= 0" in native_scene
assert "CallFunc" not in native_scene and "->SetValue" not in native_scene

# Autoshow after native polling, never by constructing an item in Draw or Load.
warm = function(hero, "void RefreshPackedHotbarPreviews(")
assert "IsPlainHotbarPack(inv, pack)" in warm and "NativeUnpackReadyForPreview(inv)" in warm
assert "CategoryVmIdle()" in warm and "packedPreviewLoadDepth" in warm
assert "inv.contents != &inv.inventory" in warm and "NativeInventoryLocked(player)" in warm
assert "UnpackHotbarStock(inv)" in warm and "NeedsPackedPreview(" in warm
assert "RefreshPackedHotbarPreviews()" not in hotbar_draw
poll = function(hero, "void __cdecl PollInventory() {")
assert poll.index("PollHook();") < poll.index("RefreshPackedHotbarPreviews();")
assert hero.count("RefreshPackedHotbarPreviews();") == 1
guard = function(hotbar, "bool NativeUnpackReadyForPreview(")
assert "open->GetNextInList()" in guard and "NativeValue(*backup) != 0" in guard
assert "0x00710F4D" in guard and "0x00710F6C" in guard
assert "VisitPlainPack" in function(hotbar, "bool IsPlainHotbarPack(")
assert "GetBaseClass(symbol)" in function(hotbar, "bool IsPlainHotbarPack(")
assert "CallFunc" not in warm + guard and ".IsIn(" not in warm + guard
assert "const PackedPreviewLoadScope loading;" in function(tracking, "void __fastcall LoadHistory(oCGame* game,")
assert "const PackedPreviewLoadScope loading;" in function(tracking, "void __fastcall NewGame(oCGame* game,")

# Native numeric slots reflect the live spell book; never change input or stock.
native_slots = function(hotbar, "std::array<NativeHotbarSlot, HotbarSlots> ReadNativeHotbar(")
assert "npc.GetEquippedMeleeWeapon()" in native_slots and "npc.GetEquippedRangedWeapon()" in native_slots
assert "book->GetSelectedSpell()" in native_slots and "book->GetSpellByKey(InventoryLayout::NativeSpellKey(i))" in native_slots
assert "book->GetSpellItem(spell)" in native_slots and "npc.mag_book" in native_slots
for forbidden in ("Register(", "DeRegister(", "NextRegisterAt(", "SetFrontSpell(", "HandleEvent(", "SetKey(", "Unpack", "CallFunc("):
    assert forbidden not in native_slots
assert "DrawCompact(inv, stock, packed, bindings)" in hotbar_draw
assert "if (!editing)" in hotbar_draw
compact = hotbar.split("    void DrawCompact(", 1)[1].split("\n    }\n\npublic:", 1)[0]
assert "InventoryLayout::FunctionHudVisible(bindings[i], stock[i].amount)" in compact
assert "native[i].item->amount > 0" in compact
assert "SetHotbar(" not in compact
assert "stock[i].amount += (std::min)(packed[i], INT_MAX - stock[i].amount);" in hotbar_draw
assert "PlaceCompactHotbar(" in compact and "Place(panel" not in compact
assert "std::nullopt, nullptr, false" in function(hero, "void __fastcall DrawHotbarHud(oCGame* game,")
assert "cursor.KeepVisible(window);" in capture
assert hero.count("session->FinishCursorDraw(started);") == 2
assert "KeepCursorVisible();" in hero.split("void FinishCursorDraw(", 1)[1].split("\n    }", 1)[0]
assert "const auto point = Position();" in hero.split("void FinishCursorDraw(", 1)[1].split("\n    }", 1)[0]
assert "ui.DrawCursor(" not in trade
assert "G2NRinventory-cursor.log" in hero
assert "visibility.Reveal(show);" in mouse and "visibility.Release(" in mouse
assert "CURSOR_SUPPRESSED" in mouse

# Key/amount remain inside the larger icon cells, with no extra label band.
assert "Text(cell, std::to_string(InventoryLayout::NativeDigit(i))" in compact
assert 'Text(cell, "F" + std::to_string(i + 1)' in compact
assert "previewBox(cell)" in compact
