#pragma once

zCPar_Symbol* NativeInt(const char* name, bool constant, unsigned minimumSize = 1) {
    auto* symbol = parser ? parser->GetSymbol(name) : nullptr;
    return symbol && symbol->type == zPAR_TYPE_INT && symbol->ele >= minimumSize
        && !symbol->HasFlag(zPAR_FLAG_CLASSVAR) && (symbol->HasFlag(zPAR_FLAG_CONST) != 0) == constant
        ? symbol : nullptr;
}

zCPar_Symbol* NativeFunction(const char* name, unsigned arity) {
    auto* symbol = parser ? parser->GetSymbol(name) : nullptr;
    return symbol && symbol->type == zPAR_TYPE_FUNC && symbol->ele == arity
        && symbol->HasFlag(zPAR_FLAG_CONST) && !symbol->HasFlag(zPAR_FLAG_EXTERNAL) ? symbol : nullptr;
}

int NativeValue(zCPar_Symbol& symbol, int index = 0) {
    int value = 0;
    symbol.GetValue(value, index);
    return value;
}

bool NativeHotbarScene() {
    // Archolos substitutes its own camera/final-board check inside
    // UpdatePlayerStatus. Its scripted camera is not a ZenGin global cutscene.
    if (!NativeFunction("OCGAME__UPDATEPLAYERSTATUS_REPLACECHECKINGGLOBALCUTSCENE", 0)) return false;
    auto* camera = NativeInt("ISINCAMERA", false);
    auto* finalBoards = NativeInt("ISINFINALBOARDS", false);
    if (!camera || camera->ele != 1 || !finalBoards || finalBoards->ele != 1) return false;
    const int cameraState = NativeValue(*camera), finalState = NativeValue(*finalBoards);
    if (InventoryNative::ScriptedScene(cameraState, finalState, 0, false, false)) return true;

    // The Q306 flag can outlive playback. As in the dialogue overlay, require
    // live engine playback and a tracked native camera, without reading its address.
    if (zCCSCamera::playing <= 0) return false;
    auto* phase = NativeInt("Q306_FUNERAL_HACKCAMERASYSTEM", false);
    auto* tracked = NativeInt("CURRENTTRIGGEREDCAMERAPTR", false);
    return phase && phase->ele == 1 && tracked && tracked->ele == 1
        && InventoryNative::ScriptedScene(0, 0, NativeValue(*phase), true, NativeValue(*tracked) != 0);
}

bool NativeInventoryLocked(const oCNpc* npc) {
    if (!npc || npc != player || !parser) return false;
    auto* fistFight = NativeInt("PLAYERFISTFIGHT", false);
    auto* locked = NativeInt("PLAYERLOCKINVENTORY", false);
    if (!fistFight || fistFight->ele != 1 || !locked || locked->ele != 1
        || (NativeValue(*fistFight) != 1 && NativeValue(*locked) != 1)) return false;
    auto* predicate = NativeFunction("C_CANOPENINVENTORY", 0);
    auto* truth = NativeInt("TRUE", true);
    auto* falsity = NativeInt("FALSE", true);
    if (!predicate || !truth || truth->ele != 1 || NativeValue(*truth) != 1
        || !falsity || falsity->ele != 1 || NativeValue(*falsity) != 0) return false;
    int start = -1;
    predicate->GetStackPos(start, 0);
    const auto size = parser->stack.GetDynSize();
    return start >= 0 && start < size && InventoryNative::RecognizesInventoryLock(parser->stack.stack,
        static_cast<std::size_t>(size), static_cast<std::uint32_t>(start),
        parser->GetIndex(zSTRING("TRUE")), parser->GetIndex(zSTRING("FALSE")),
        parser->GetIndex(zSTRING("PLAYERFISTFIGHT")), parser->GetIndex(zSTRING("PLAYERLOCKINVENTORY")));
}

std::optional<int> NativeInventoryCategory() {
    auto* category = NativeInt("CATINV_ACTIVECATEGORY", false);
    if (!category || category->ele != 1 || !NativeFunction("CATINV_UPDATE", 1) || !NativeFunction("CATINV_RESET", 1))
        return std::nullopt;
    return NativeValue(*category);
}

bool CanOverlayHeroInventory(const oCNpcInventory& inventory) {
    // When the engine/mod owns a filtered list, leave it in control: selectedItem
    // addresses that list, never the canonical inventory. Do not write its mode.
    return InventoryNative::CanOverlay(inventory.contents == &inventory.inventory, NativeInventoryCategory());
}

bool NativeItemReplacement() {
    return NativeFunction("OCNPCINVENTORY__INSERT_HOOK", 0) && NativeFunction("B_ONITEMTAKEN", 1);
}

int CanonicalCount(oCNpcInventory& inv, int instance, bool availableForSale = false) {
    int count = 0;
    for (auto* node = inv.inventory.GetNextInList(); node; node = node->GetNextInList()) {
        auto* item = node->GetData();
        if (item && item->GetInstance() == instance && (!availableForSale || !(item->flags & ITM_FLAG_ACTIVE)))
            count += std::clamp(item->amount, 0, INT_MAX - count);
    }
    return count;
}

std::string NativeString(const char* name) {
    auto* symbol = parser ? parser->GetSymbol(name) : nullptr;
    if (!symbol || symbol->type != zPAR_TYPE_STRING || symbol->ele != 1
        || !symbol->HasFlag(zPAR_FLAG_CONST) || symbol->HasFlag(zPAR_FLAG_CLASSVAR)) return {};
    zSTRING value;
    symbol->GetValue(value, 0);
    return value.ToChar();
}

struct NativeRecipe {
    int product;
    int firstProductLine;
    std::string knownSuffix;
};

std::optional<NativeRecipe> NativeRecipeTooltip(oCItem& item) {
    if (!parser || !(item.mainflag & ITM_CAT_DOCS) || item.hitp <= 0) return std::nullopt;
    auto* recipe = parser->GetSymbol(item.hitp);
    auto* type = parser->GetSymbol("C_RECIPE");
    if (!type || type->type != zPAR_TYPE_CLASS || !recipe || recipe->type != zPAR_TYPE_INSTANCE
        || recipe->parent != type || !NativeFunction("ISRECIPEDOC", 1)
        || !NativeFunction("OCITEMCONTAINER__DRAWITEMINFO_HOOK", 0)) return std::nullopt;
    const auto isField = [&](int id) {
        if (id < 0) return false;
        auto* symbol = parser->GetSymbol(id);
        return symbol && symbol->parent == type && symbol->HasFlag(zPAR_FLAG_CLASSVAR);
    };
    const InventoryNative::RecipeFields fields{
        parser->GetIndex("C_RECIPE.RECIPEITEM"), parser->GetIndex("C_RECIPE.TALENTARRAYINDEX"),
        parser->GetIndex("C_RECIPE.DOCINST")};
    if (!isField(fields.product) || !isField(fields.talent) || !isField(fields.document)) return std::nullopt;
    int start = -1;
    recipe->GetStackPos(start, 0);
    const auto size = parser->stack.GetDynSize();
    if (!parser->stack.stack || start < 0 || start >= size) return std::nullopt;
    const auto facts = InventoryNative::ReadRecipe(parser->stack.stack + start,
        static_cast<std::size_t>(size - start), fields, [](int id) -> std::optional<int> {
            if (id < 0) return std::nullopt;
            auto* symbol = parser->GetSymbol(id);
            if (!symbol || symbol->type != zPAR_TYPE_INT || symbol->ele != 1
                || !symbol->HasFlag(zPAR_FLAG_CONST) || symbol->HasFlag(zPAR_FLAG_CLASSVAR)) return std::nullopt;
            return NativeValue(*symbol);
        }, isField);
    if (!facts || facts->document != item.GetInstance()) return std::nullopt;
    const auto* product = parser->GetSymbol(facts->product);
    const auto* itemClass = parser->GetSymbol("C_ITEM");
    if (!product || !itemClass || product->type != zPAR_TYPE_INSTANCE) return std::nullopt;
    auto* ancestor = product->parent;
    for (int i = 0; i < 8 && ancestor && ancestor->type == zPAR_TYPE_PROTOTYPE; ++i) ancestor = ancestor->parent;
    if (ancestor != itemClass) return std::nullopt;
    const auto model = [&](const char* symbol) {
        const auto file = NativeString(symbol);
        return !file.empty() && _stricmp(item.file.ToChar(), file.c_str()) == 0;
    };
    const bool food = model("KM_RECIPE_FOOD_01_3DS");
    const bool alchemy = !food && (model("KM_RECIPE_POTION_01_3DS")
        || model("KM_RECIPE_POTION_02_3DS") || model("KM_RECIPE_POTION_03_3DS"));
    auto* known = NativeInt(food ? "PLAYER_TALENT_COOKING"
                                : alchemy ? "PLAYER_TALENT_ALCHEMY" : "PLAYER_TALENT_SMITH", false, 2);
    const auto document = item.GetInstance();
    const bool hasCustomText = document == parser->GetIndex("ITRE_SPEED")
        || document == parser->GetIndex("ITRE_SPEED2");
    NativeRecipe result{facts->product, food ? 0 : hasCustomText ? ITM_TEXT_MAX : 1, {}};
    if (known && facts->talent >= 0 && static_cast<unsigned>(facts->talent) < known->ele
        && NativeValue(*known, facts->talent)) {
        result.knownSuffix = NativeString("NAME_RECIPE_KNOWN_SUFFIX");
    }
    return result;
}

const oCItem* ExistingRecipeProduct(int instance) {
    // ITM_GETPTR may spawn a helper and add the product to its stock. A tooltip
    // must not do that. Read dynamic text only from a real existing product.
    if (!player) return nullptr;
    for (auto* node = player->inventory2.inventory.GetNextInList(); node; node = node->GetNextInList()) {
        auto* item = node->GetData();
        if (item && item->GetInstance() == instance && item->amount > 0) return item;
    }
    return nullptr;
}
