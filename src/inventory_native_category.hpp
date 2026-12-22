#pragma once

// A canonical engine list paired with a nonzero CATINV mode is unsafe: the
// native insert/remove hooks also mutate the auxiliary contents list. Keep
// category zero for the entire overlay lifetime, not just for one draw.
struct NativeCategoryApi {
    zCParser* scripts;
    const unsigned char* bytecode;
    zCPar_Symbol* category;
    zCPar_Symbol* g1Mode;
    int updateIndex;
};

std::optional<NativeCategoryApi> CatalogNativeCategoryApi() {
    auto* active = NativeInt("CATINV_ACTIVECATEGORY", false);
    auto* g1 = NativeInt("CATINV_G1MODE", true);
    auto* max = NativeInt("INV_CAT_MAX", true);
    auto* open = NativeInt("S_OPENCONTAINERS_NEXT", true);
    auto* reset = NativeFunction("CATINV_RESET", 1);
    auto* update = NativeFunction("CATINV_UPDATE", 1);
    auto* updateAll = NativeFunction("CATINV_UPDATEALL", 0);
    auto* memRead = NativeFunction("MEM_READINT", 1);
    if (!active || active->ele != 1 || !g1 || g1->ele != 1 || !max || max->ele != 1
        || !open || open->ele != 1 || !reset || !update || !updateAll || !memRead || !parser->stack.stack
        || NativeValue(*max) != 9 || NativeValue(*open) != 0x00AB0FD8) return std::nullopt;

    // Fingerprint relative to symbol names/positions, not language or absolute
    // DAT offsets. These checked entry points restore native bookkeeping.
    const auto code = parser->stack.stack;
    const auto size = parser->stack.GetDynSize();
    const auto position = [](zCPar_Symbol* symbol) { int value = -1; symbol->GetStackPos(value, 0); return value; };
    const auto valueAt = [&](int at, int offset) {
        int value = -1;
        if (at >= 0 && at <= size && offset >= 0 && size - at >= offset + 4)
            std::memcpy(&value, code + at + offset, sizeof value);
        return value;
    };
    const int u = position(update), r = position(reset), a = position(updateAll), read = position(memRead);
    if (u < 0 || r < 0 || a < 0 || read < 0 || size - u < 34 || size - r < 16 || size - a < 16) return std::nullopt;
    const int activeId = parser->GetIndex("CATINV_ACTIVECATEGORY");
    const int updateArg = parser->GetIndex("CATINV_UPDATE.CONTAINER");
    const int updateVtable = parser->GetIndex("CATINV_UPDATE.CONTAINER_VTBL");
    const int resetArg = parser->GetIndex("CATINV_RESET.CONTAINER");
    const int allList = parser->GetIndex("CATINV_UPDATEALL.LIST");
    const int openId = parser->GetIndex("S_OPENCONTAINERS_NEXT");
    if (activeId < 0 || updateArg < 0 || updateVtable < 0 || resetArg < 0 || allList < 0 || openId < 0
        || code[u] != 65 || valueAt(u, 1) != updateArg || code[u + 5] != 9
        || code[u + 6] != 65 || valueAt(u, 7) != updateArg || code[u + 11] != 61 || valueAt(u, 12) != r
        || code[u + 16] != 65 || valueAt(u, 17) != updateVtable || code[u + 21] != 9
        || code[u + 22] != 65 || valueAt(u, 23) != activeId || code[u + 27] != 32
        || code[u + 28] != 76 || valueAt(u, 29) != u + 34 || code[u + 33] != 60
        || code[r] != 65 || valueAt(r, 1) != resetArg || code[r + 5] != 9
        || code[r + 6] != 65 || valueAt(r, 7) != resetArg || code[r + 11] != 61 || valueAt(r, 12) != read
        || code[a] != 65 || valueAt(a, 1) != openId || code[a + 5] != 61 || valueAt(a, 6) != read
        || code[a + 10] != 65 || valueAt(a, 11) != allList || code[a + 15] != 9) return std::nullopt;
    const int updateIndex = parser->GetIndex("CATINV_UPDATEALL");
    if (updateIndex < 0) return std::nullopt;
    return NativeCategoryApi{parser, code, active, g1, updateIndex};
}

struct NativeCategoryLease {
    NativeCategoryApi api;
    InventoryNative::CategoryModes original;
};

std::optional<NativeCategoryLease> nativeCategoryLease;
bool categoryReleasePending = false;
bool rebuildingNativeCategories = false;
thread_local int categoryScriptDepth = 0;

void __fastcall TrackCategoryScriptDepth(zCParser*, void*, int);
auto CategoryScriptDepthHook = Union::CreateHook(
    SIGNATURE_OF(&zCParser::DoStack), &TrackCategoryScriptDepth, Union::HookType::Hook_Detours);

void __fastcall TrackCategoryScriptDepth(zCParser* scripts, void* edx, int position) {
    if (scripts != parser) { CategoryScriptDepthHook(scripts, edx, position); return; }
    struct Depth {
        Depth() { ++categoryScriptDepth; }
        ~Depth() { --categoryScriptDepth; }
    } depth;
    CategoryScriptDepthHook(scripts, edx, position);
}

bool CurrentCategoryApi(const NativeCategoryApi& api) {
    return parser && parser == api.scripts && parser->stack.stack == api.bytecode
        && NativeInt("CATINV_ACTIVECATEGORY", false) == api.category
        && NativeInt("CATINV_G1MODE", true) == api.g1Mode;
}

InventoryNative::CategoryModes NativeModes(const NativeCategoryApi& api) {
    return {NativeValue(*api.g1Mode), NativeValue(*api.category)};
}

void WriteNativeModes(const NativeCategoryApi& api, InventoryNative::CategoryModes modes) {
    api.g1Mode->SetValue(modes.g1, 0);
    api.category->SetValue(modes.active, 0);
}

void UpdateNativeCategories(const NativeCategoryApi& api) {
    // All callers have already checked categoryScriptDepth. The native script
    // releases/rebuilds its own lists and corrects native selection offsets.
    struct RestoreContext {
        zCParser& p;
        int position;
        zCPar_Symbol* self;
        zCPar_Symbol* instance;
        void* address;
        ~RestoreContext() {
            p.stack.SetPopPos(position);
            p.self = self;
            zCPar_Symbol::instance_sym = instance;
            zCPar_Symbol::instance_adr = address;
            rebuildingNativeCategories = false;
        }
    } restore{*api.scripts, api.scripts->stack.GetPopPos(), api.scripts->self,
        zCPar_Symbol::instance_sym, zCPar_Symbol::instance_adr};
    rebuildingNativeCategories = true;
    api.scripts->CallFunc(api.updateIndex);
}

bool AnyNativeInventoryOpen() {
    for (auto* node = oCItemContainer::contList.GetNextInList(); node; node = node->GetNextInList())
        if (auto* container = node->GetData(); container && container->IsOpen()) return true;
    return false;
}

void ReleaseNativeCategoryLease() {
    if (!nativeCategoryLease) { categoryReleasePending = false; return; }
    if (categoryScriptDepth || rebuildingNativeCategories) { categoryReleasePending = true; return; }
    const auto lease = *nativeCategoryLease;
    nativeCategoryLease.reset();
    categoryReleasePending = false;
    if (!CurrentCategoryApi(lease.api)) return;
    WriteNativeModes(lease.api, InventoryNative::RestoreCategoryModes(lease.original, NativeModes(lease.api)));
    if (AnyNativeInventoryOpen()) UpdateNativeCategories(lease.api);
}

bool AcquireNativeCategoryLease(oCNpcInventory& hero, const oCItemContainer* partner = nullptr) {
    if (rebuildingNativeCategories) return false;
    if (categoryReleasePending) ReleaseNativeCategoryLease();
    if (categoryReleasePending) return false;
    if (nativeCategoryLease) {
        return CurrentCategoryApi(nativeCategoryLease->api) && NativeModes(nativeCategoryLease->api).IsAll()
            && CanOverlayHeroInventory(hero);
    }
    const bool chest = partner && const_cast<oCItemContainer*>(partner)->GetMode() == INV_MODE_CONTAINER;
    const auto category = NativeInventoryCategory();
    auto* mode = category ? NativeInt("CATINV_G1MODE", true) : nullptr;
    auto* backup = category && chest ? NativeInt("_CATINV_BACKUPLIST", true) : nullptr;
    const bool needsBridge = category && (*category != 0 || (mode && NativeValue(*mode) != 0)
        || hero.contents != &hero.inventory || (backup && NativeValue(*backup) != 0));
    if (!needsBridge) return CanOverlayHeroInventory(hero);
    if (categoryScriptDepth || !InventoryMouse::HasFocus(hWndApp)) return false;
    const auto api = CatalogNativeCategoryApi();
    if (!api) return false; // Different script pack: do not run an unknown updater.
    const auto modes = NativeModes(*api);
    if (modes.g1 < 0 || modes.g1 > 1 || modes.active < 0 || modes.active >= 9) return false;
    nativeCategoryLease = NativeCategoryLease{*api, modes};
    WriteNativeModes(*api, {});
    UpdateNativeCategories(*api);
    if (!CanOverlayHeroInventory(hero) || (backup && NativeValue(*backup) != 0)) {
        ReleaseNativeCategoryLease();
        return false;
    }
    return true;
}

int __fastcall SaveOriginalInventoryCategories(zCParser*, void*, zCArchiver&);
auto SaveInventoryCategoryHook = Union::CreateHook(
    SIGNATURE_OF(&zCParser::SaveGlobalVars), &SaveOriginalInventoryCategories, Union::HookType::Hook_Detours);

int __fastcall SaveOriginalInventoryCategories(zCParser* scripts, void* edx, zCArchiver& archive) {
    if (!nativeCategoryLease || scripts != nativeCategoryLease->api.scripts
        || !CurrentCategoryApi(nativeCategoryLease->api) || !NativeModes(nativeCategoryLease->api).IsAll())
        return SaveInventoryCategoryHook(scripts, edx, archive);

    // Native SaveGlobalVars serializes the parser symbols synchronously. Show
    // the original values for this call only; no script or list update here.
    struct RestoreRuntimeModes {
        const NativeCategoryApi& api;
        ~RestoreRuntimeModes() { WriteNativeModes(api, {}); }
    } restore{nativeCategoryLease->api};
    WriteNativeModes(restore.api, nativeCategoryLease->original);
    return SaveInventoryCategoryHook(scripts, edx, archive);
}
