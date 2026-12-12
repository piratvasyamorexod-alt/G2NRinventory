"""Guard the separation between flat purchase flights and the inventory mesh pass."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
trade = (root / "src/inventory_trade.hpp").read_text(encoding="utf-8")
hero = (root / "src/Plugin.ipp").read_text(encoding="utf-8")
flight = trade.split("    void DrawPurchaseFlights() {", 1)[1].split("\n    }", 1)[0]
for token in ("RenderItem", "DrawItemPreview", "ui.preview", "rndWorld", "zrenderer",
              "SetLightingSwell", "DrawItems", "ClrPrintwin"):
    assert token not in flight, f"Purchase flight touched the inventory render pass via {token}"
assert "!pair.shop || flights.empty()" in flight, "Loot or idle trade entered the flight pass"
assert "DrawMissingVisualName" not in trade + hero, "Item names leaked back into grid cells"

draw = trade.split("    void Draw(std::optional<POINT> point) {", 1)[1]
assert draw.count("DrawItemPreview(") == 1, "Only the grid may draw item models"
assert draw.count("ui.textView.DrawItems()") == 2, "Extra trade text flush"
assert draw.index("DrawItemPreview(") < draw.index("DrawPurchaseFlights();") < draw.index("DrawDeal(point)")
assert "if (deal || !flights.empty())" not in draw, "A flight changed the modal text pass"
