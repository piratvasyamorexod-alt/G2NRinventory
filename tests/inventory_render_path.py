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

# The entry uses the actual DirectInput mouse once per acquisition and preserves
# the native close and reacquire path.
entry = hero.split("    bool PrepareMouse() {", 1)[1].split("\npublic:", 1)[0]
assert entry.count("ReleaseMouseForInventory();") == 1
assert entry.index("if (!active)") < entry.index("zinput->SetDeviceEnabled(zINPUT_MOUSE, FALSE);")
assert entry.index("zinput->SetDeviceEnabled(zINPUT_MOUSE, FALSE);") < entry.index("ReleaseMouseForInventory();")
close = hero.split("void __fastcall CloseInventory(oCNpcInventory* inv, void* edx) {", 1)[1].split("\n}", 1)[0]
assert close.index("CloseSession(false)") < close.index("ApplyMouseAcquisition();")
