#pragma once

using InventoryHistory::ArmorLook;

bool IsHelmet(const oCItem& item) {
    return (item.mainflag & ITM_CAT_ARMOR) && !(item.flags & ITM_FLAG_SHIELD) && item.wear == ITM_WEAR_HEAD;
}

bool IsBodyArmor(const oCItem& item) {
    return (item.mainflag & ITM_CAT_ARMOR) && !(item.flags & ITM_FLAG_SHIELD) && item.wear != ITM_WEAR_HEAD;
}

oCItem* EquippedHelmet(oCNpc& npc) {
    auto* item = npc.GetSlotItem(zSTRING(NPC_NODE_HELMET));
    return item && IsHelmet(*item) && (item->flags & ITM_FLAG_ACTIVE) ? item : nullptr;
}

bool IsNativeHeadProp(oCItem* item) {
    if (!parser || !item || item->wear != ITM_WEAR_HEAD || item->value != 0) return false;
    const auto* instance = parser->GetSymbol(item->GetInstance());
    if (!instance || instance->type != zPAR_TYPE_INSTANCE) return false;
    const auto* prop = InventoryNative::FindNativeHeadProp(instance->name.ToChar());
    return prop && item->mainflag == (prop->weapon ? ITM_CAT_NF : ITM_CAT_ARMOR)
        && _stricmp(item->file.ToChar(), prop->mesh) == 0 && NativeFunction(prop->scene, 0);
}

enum class ArmorAction { Full, Armor, Skin };

struct ArmorVisualPass {
    zSTRING mesh;
    int texture;
    zCModel* model = nullptr;
};

ArmorVisualPass* armorVisualPass = nullptr;
oCNpc* appearanceOwner = nullptr;
const zCVisual* appearanceVisual = nullptr;
const zCWorld* appearanceWorld = nullptr;
bool appearanceDirty = false;
bool appearanceOverridden = false;

bool AppearanceAvailable();
bool InventoryAvailable();

void InvalidateArmorAppearance() { appearanceDirty = true; }

bool CanStyleHero(oCNpc* npc) {
    constexpr int alteredBody = BS_MOD_TRANSFORMED | BS_MOD_CONTROLLED | BS_MOD_CONTROLLING;
    return npc && npc == player && ogame && AppearanceAvailable() && !trackingPaused && !ogame->inLoadSaveGame
        && npc->GetHomeWorld() && npc->GetVisual()
        && npc->IsHuman() && !(npc->GetBodyState() & alteredBody);
}

oCItem* hiddenHelmet = nullptr;
bool helmetWasVisible = false;

struct HelmetNodeVisual {
    zCModel* model = nullptr;
    zCModelNodeInst* node = nullptr;
    zCVisual* original = nullptr;
    zCVisual* applied = nullptr;
    std::string mesh;
};

HelmetNodeVisual helmetNodeVisual;
bool helmetVisualPaused = false;

void RestoreHelmetVisual() {
    if (auto* item = std::exchange(hiddenHelmet, nullptr)) {
        item->showVisual = helmetWasVisible;
        item->Release();
    }
    const auto previous = std::exchange(helmetNodeVisual, HelmetNodeVisual{});
    if (!previous.model) return;
    auto* node = previous.model->SearchNode(zSTRING(NPC_NODE_HELMET));
    if (node && node == previous.node && node->nodeVisual == previous.applied) {
        previous.model->SetNodeVisual(node, previous.original, 0);
    }
    if (previous.original) previous.original->Release();
    if (previous.applied) previous.applied->Release();
    previous.model->Release();
}

void SyncHelmetAppearance() {
    if (helmetVisualPaused) return;
    const auto& look = history.GetHelmetLook();
    if (!look || !CanStyleHero(player)) {
        RestoreHelmetVisual();
        return;
    }

    auto* helmetSlot = player->GetSlotItem(zSTRING(NPC_NODE_HELMET));
    if (IsNativeHeadProp(helmetSlot)) {
        // Archolos puts rods, tools and invisible animation props into ZS_HELMET.
        // Leave that scene alone and resume the saved look on ordinary equipment.
        RestoreHelmetVisual();
        return;
    }
    auto* equipped = helmetSlot && IsHelmet(*helmetSlot) && (helmetSlot->flags & ITM_FLAG_ACTIVE)
        ? helmetSlot : nullptr;
    auto* model = player->GetModel();
    auto* node = model ? model->SearchNode(zSTRING(NPC_NODE_HELMET)) : nullptr;
    const bool nodeMatches = node ? helmetNodeVisual.model == model && helmetNodeVisual.node == node
        && helmetNodeVisual.mesh == *look && helmetNodeVisual.applied == node->nodeVisual
        : !helmetNodeVisual.model && look->empty();
    if (nodeMatches && hiddenHelmet == equipped) {
        if (hiddenHelmet) hiddenHelmet->showVisual = false;
        return;
    }
    RestoreHelmetVisual();
    if (!node && !look->empty()) return;

    zCVisual* visual = nullptr;
    if (!look->empty()) {
        visual = zCVisual::LoadVisual(zSTRING(look->c_str()));
        if (!visual || !zCObject::CheckInheritance(zCProgMeshProto::classDef, visual->_GetClassDef())) {
            if (visual) visual->Release();
            history.SetHelmetLook(std::nullopt);
            return;
        }
    }

    // Renderers can draw the helmet as a slot vob or as a mesh on the model node.
    // Replace both visual paths while leaving the native equipment slot alone.
    if (node) {
        auto* original = node->nodeVisual;
        if (original) original->AddRef();
        model->AddRef();
        model->SetNodeVisual(node, visual, 0);
        helmetNodeVisual = {model, node, original, visual, *look};
    }
    if (equipped) {
        equipped->AddRef();
        hiddenHelmet = equipped;
        helmetWasVisible = equipped->showVisual;
        equipped->showVisual = false;
    }
}

void SelectHelmetLook(std::optional<std::string> appearance) {
    history.SetHelmetLook(std::move(appearance));
    SyncHelmetAppearance();
}

oCVob* __fastcall RemoveStyledHelmet(oCNpc*, void*, TNpcSlot*, int, int);
auto RemoveStyledHelmetHook = Union::CreateHook(
    SIGNATURE_OF(static_cast<oCVob* (oCNpc::*)(TNpcSlot*, int, int)>(&oCNpc::RemoveFromSlot)),
    &RemoveStyledHelmet, Union::HookType::Hook_Detours);

oCVob* __fastcall RemoveStyledHelmet(oCNpc* npc, void* edx, TNpcSlot* slot, int first, int second) {
    if (hiddenHelmet && slot && slot->vob == hiddenHelmet) RestoreHelmetVisual();
    return RemoveStyledHelmetHook(npc, edx, slot, first, second);
}

void __fastcall SaveUnstyledHelmet(oCGame*, void*, int, int);
auto SaveUnstyledHelmetHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::WriteSavegame), &SaveUnstyledHelmet, Union::HookType::Hook_Detours);

void __fastcall SaveUnstyledHelmet(oCGame* game, void* edx, int slot, int globals) {
    if (game != ogame) {
        SaveUnstyledHelmetHook(game, edx, slot, globals);
        return;
    }
    const bool previous = std::exchange(helmetVisualPaused, true);
    RestoreHelmetVisual();
    SaveUnstyledHelmetHook(game, edx, slot, globals);
    helmetVisualPaused = previous;
    if (game == ogame) SyncHelmetAppearance();
}

int __fastcall ApplyArmorMesh(zCModel*, void*, const zSTRING&);
auto ArmorMeshHook = Union::CreateHook(
    SIGNATURE_OF(&zCModel::ApplyMeshLib), &ApplyArmorMesh, Union::HookType::Hook_Detours);

int __fastcall ApplyArmorMesh(zCModel* model, void* edx, const zSTRING& mesh) {
    // This call inside InitModel selects the hero's body mesh.
    if (!armorVisualPass || _ReturnAddress() != reinterpret_cast<void*>(0x0073858E)) {
        return ArmorMeshHook(model, edx, mesh);
    }
    armorVisualPass->model = model;
    return ArmorMeshHook(model, edx, armorVisualPass->mesh);
}

int __fastcall ApplyArmorTexture(zCModel*, void*, const zSTRING&, int, int, zSTRING*);
auto ArmorTextureHook = Union::CreateHook(
    SIGNATURE_OF(&zCModel::SetMeshLibTexture), &ApplyArmorTexture, Union::HookType::Hook_Detours);

int __fastcall ApplyArmorTexture(zCModel* model, void* edx, const zSTRING& mesh, int channel, int variant, zSTRING* texture) {
    if (armorVisualPass && armorVisualPass->model == model) {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        // Keep the native skin color and head variants. The third call sets the armor variant.
        if (caller == 0x007385CA || caller == 0x00738615 || caller == 0x00738659) {
            const int selected = caller == 0x00738659 ? armorVisualPass->texture : variant;
            return ArmorTextureHook(model, edx, armorVisualPass->mesh, channel, selected, texture);
        }
    }
    return ArmorTextureHook(model, edx, mesh, channel, variant, texture);
}

void __fastcall InitArmorModel(oCNpc*, void*);
auto InitArmorModelHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpc::InitModel), &InitArmorModel, Union::HookType::Hook_Detours);

void __fastcall InitArmorModel(oCNpc* npc, void* edx) {
    if (!npc || npc != player) {
        InitArmorModelHook(npc, edx);
        return;
    }
    RestoreHelmetVisual();
    if (!InventoryAvailable()) {
        InitArmorModelHook(npc, edx);
        if (npc == player) SyncHelmetAppearance();
        return;
    }
    const auto& look = history.GetArmorLook();
    std::optional<ArmorVisualPass> pass;
    if (look && CanStyleHero(npc)) {
        const bool body = look->mesh.empty();
        const char* name = body ? npc->body_visualName.ToChar() : look->mesh.c_str();
        if (name && *name) pass.emplace(ArmorVisualPass{zSTRING(name), body ? npc->body_TexVarNr : look->texture});
    }
    auto* outer = std::exchange(armorVisualPass, pass ? &*pass : nullptr);
    InitArmorModelHook(npc, edx);
    armorVisualPass = outer;
    if (npc && npc == player) {
        appearanceOwner = npc;
        appearanceVisual = npc->GetVisual();
        appearanceWorld = npc->GetHomeWorld();
        appearanceOverridden = pass && pass->model;
        appearanceDirty = false;
        SyncHelmetAppearance();
    }
}

void SyncArmorAppearance() {
    const bool hasLook = history.GetArmorLook().has_value();
    if (!hasLook && (!appearanceDirty || !appearanceOverridden)) return;
    if (!CanStyleHero(player)) {
        InvalidateArmorAppearance();
        return;
    }
    const bool newModel = appearanceOwner != player || appearanceVisual != player->GetVisual()
        || appearanceWorld != player->GetHomeWorld();
    if (!hasLook && newModel) {
        appearanceDirty = appearanceOverridden = false;
        return;
    }
    if (appearanceDirty || newModel) {
        player->InitModel();
    }
}

std::optional<ArmorLook> ItemArmorLook(oCItem& item) {
    if (item.visual_change.IsEmpty()) return std::nullopt;
    const auto mesh = item.GetVisualChange();
    if (mesh.IsEmpty()) return std::nullopt;
    return ArmorLook{mesh.ToChar(), item.visual_skin};
}

void ApplyArmorAction(oCNpc& npc, oCItem& item, ArmorAction action) {
    if (!CanStyleHero(&npc) || NativeInventoryLocked(&npc) || !IsBodyArmor(item)) return;
    auto look = history.GetArmorLook();
    if (action == ArmorAction::Skin) {
        look = ItemArmorLook(item);
        if (!look) return;
    } else {
        auto* equipped = npc.GetEquippedArmor();
        if (action == ArmorAction::Full) look.reset();
        else if (!look) {
            if (equipped) look = ItemArmorLook(*equipped);
            if (!look) look = ArmorLook{};
        }
        if (equipped != &item) npc.EquipArmor(&item);
        // EquipArmor performs the native requirements check and can reject the item.
        if (&npc != player || npc.GetEquippedArmor() != &item) return;
    }
    history.SetArmorLook(std::move(look));
    InvalidateArmorAppearance();
    SyncArmorAppearance();
}
