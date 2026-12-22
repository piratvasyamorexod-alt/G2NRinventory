#pragma once

InventoryHistory::History history;
void InvalidateArmorAppearance();
void RestoreHelmetVisual();
void ResetInventoryUiForWorld();
bool trackingPaused = false;
bool usingItemState = false;
int directDocument = -1;

zCPar_Symbol* NativeReadStates() {
    auto* states = NativeInt("DOCUMENTSREADSTATES", false, 2);
    auto* maximum = NativeInt("MAX_DOCUMENTSREADSTATES", true);
    if (!states || !maximum || maximum->ele != 1 || NativeValue(*maximum) != static_cast<int>(states->ele)
        || !NativeFunction("OCITEM__GETSTATEEFFECTFUNC_HOOK", 0)) return nullptr;
    return states;
}

bool ReadableDocument(const oCItem& item) {
    // The engine getter is a gameplay action in some script packs, not a pure getter.
    if (!(item.mainflag & ITM_CAT_DOCS)) return false;
    if (item.onState[0] > 0) return true;
    const auto* states = NativeReadStates();
    return states && InventoryNative::ReadIndex(item.nutrition, states->ele);
}

bool WasDocumentRead(oCItem& item) {
    if (auto* states = NativeReadStates(); states && InventoryNative::ReadIndex(item.nutrition, states->ele))
        return NativeValue(*states, item.nutrition) != 0;
    return history.WasRead(item.GetInstance());
}

bool UnreadDocumentMarkersEnabled() {
    if (NativeReadStates()) {
        auto* enabled = NativeInt("UNREADDOCUMENTSLABELENABLED", true);
        if (enabled && enabled->ele == 1) return NativeValue(*enabled) != 0;
    }
    return true;
}

int DocumentInstance(oCItem* item) {
    return item && ReadableDocument(*item) ? item->GetInstance() : -1;
}

// Scoped evidence used only for a native one-item transfer. It is not a
// second delivery path and never creates, removes or changes an item.
struct NativeTransferReceipt {
    oCNpcInventory* target;
    int instance;
    bool received = false;
    NativeTransferReceipt* previous;
    static inline NativeTransferReceipt* current = nullptr;
    NativeTransferReceipt(oCNpcInventory* inv, int id)
        : target(inv), instance(id), previous(std::exchange(current, this)) {}
    ~NativeTransferReceipt() { current = previous; }
};

std::map<int, InventoryNative::RebuiltStock> nativeStockChanges;
oCNpcInventory* rebuildingInventory = nullptr;

bool NativeTimedStock(int instance) {
    if (!parser || !NativeFunction("REFRESHTIMEDPOTIONININVENTORY", 1)
        || !NativeFunction("TIMEDPOTIONSBUFF_APPLY", 0)) return false;
    auto* scriptItem = parser->GetSymbol(instance);
    if (!scriptItem || scriptItem->type != zPAR_TYPE_INSTANCE) return false;
    constexpr std::string_view refreshItems[] = {
        "ITPO_TIMED_STR", "ITPO_TIMED_STR2", "ITPO_TIMED_DEX", "ITPO_TIMED_DEX2",
        "ITPO_TIMED_HEALTH", "ITPO_TIMED_HEALTH2", "ITPO_TIMED_MANA", "ITPO_TIMED_MANA2",
        "ITPO_TIMED_MAGIC", "ITPO_TIMED_MAGIC2", "ITFO_WANTEDPOSTER_PUMA", "ITFO_WANTEDPOSTER_SHADOWBEAST",
        "ITFO_WANTEDPOSTER_BEAR", "ITFO_PUMPKIN_TART", "ITFO_PUMPKIN_PIE"
    };
    return std::find(std::begin(refreshItems), std::end(refreshItems),
                     std::string_view(scriptItem->name.ToChar())) != std::end(refreshItems);
}

void ResetNativeStockRefresh() {
    rebuildingInventory = nullptr;
    nativeStockChanges.clear();
}

void FinalizeNativeStockRefresh() {
    if (player && rebuildingInventory == &player->inventory2) {
        auto& inv = player->inventory2;
        for (const auto& [instance, change] : nativeStockChanges) {
            if (!change.inserted) continue;
            const int after = CanonicalCount(inv, instance);
            if (change.IsAcquisition(after)) history.Acquire(instance);
            if (inv.GetNumItemsInPackString() == 0) {
                history.CapForSale(instance, CanonicalCount(inv, instance, true));
            }
        }
    }
    ResetNativeStockRefresh();
}

oCItem* __fastcall NativeRemoveByInstance(oCNpc*, void*, int, int);
auto NativeRemoveByInstanceHook = Union::CreateHook(
    SIGNATURE_OF(static_cast<oCItem* (oCNpc::*)(int, int)>(&oCNpc::RemoveFromInv)),
    &NativeRemoveByInstance, Union::HookType::Hook_Detours);

oCItem* __fastcall NativeRemoveByInstance(oCNpc* npc, void* edx, int instance, int amount) {
    if (!trackingPaused && player == npc && player && amount > 0 && NativeTimedStock(instance)) {
        auto& inv = npc->inventory2;
        const int before = CanonicalCount(inv, instance);
        if (before > 0) {
            if (rebuildingInventory != &inv) ResetNativeStockRefresh();
            rebuildingInventory = &inv;
            nativeStockChanges.try_emplace(instance, InventoryNative::RebuiltStock{before});
        }
    }
    return NativeRemoveByInstanceHook(npc, edx, instance, amount);
}

constexpr auto InventorySaveFile = L"G2NRINVENTORY.SAV";
constexpr unsigned long MaximumInventoryArchiveSize = 1024 * 1024;

std::filesystem::path PendingInventorySave(std::filesystem::path path) {
    path += L".TMP";
    return path;
}

std::filesystem::path InventorySaveFolder(oCSavegameManager* manager, int slot) {
    if (!zoptions || !manager) return {};
    const auto& root = zoptions->GetDirString(DIR_SAVEGAMES);
    const auto slotName = manager->GetSlotDirName(slot);
    if (root.IsEmpty() || slotName.IsEmpty()) return {};
    return (std::filesystem::path(root.ToChar()) / slotName.ToChar()).make_preferred();
}

bool RestoreHistory(std::istream& input) {
    InventoryHistory::History restored;
    if (!restored.Load(input, [](const std::string& name) { return parser->GetIndex(zSTRING(name.c_str())); })) return false;
    history = std::move(restored);
    return true;
}

bool ReadHistoryRecords(const std::filesystem::path& path, std::string& records, std::string& status) {
    if (!zfactory) {
        status = "no file factory";
        return false;
    }

    // CreateArchiverWrite uses this same factory with the same narrow path.
    const zSTRING filename(path.string().c_str());
    std::unique_ptr<zFILE> file(zfactory->CreateZFile(filename));
    // The engine's archive reader also checks Exists before Open. Opening an
    // absent sidecar with VFILE can interrupt loading the entire game save.
    if (!file || !file->Exists()) {
        status = "file unavailable";
        return false;
    }
    if (file->Open(false) != 0) {
        status = "engine open failed";
        return false;
    }

    const long size = file->Size();
    if (size <= 0 || static_cast<unsigned long>(size) > MaximumInventoryArchiveSize) {
        file->Close();
        status = "invalid size=" + std::to_string(size);
        return false;
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    file->Seek(0);
    const long read = file->Read(bytes.data(), size);
    file->Close();
    if (read != size) {
        status = "short read=" + std::to_string(read) + "/" + std::to_string(size);
        return false;
    }

    if (bytes.compare(0, 14, "ZenGin Archive") == 0) {
        if (InventoryArchive::ExtractRecords(bytes, records)) return true;
        status = "archive layout unrecognized, bytes=" + std::to_string(size);
        return false;
    }
    records = std::move(bytes);
    return true;
}

bool ReadHistory(const std::filesystem::path& path, std::string& status) {
    std::string records;
    if (!ReadHistoryRecords(path, records, status)) return false;
    if (!parser) {
        status = "no script parser";
        return false;
    }
    std::istringstream input(records);
    if (RestoreHistory(input)) return true;
    status = "inventory records invalid";
    return false;
}

bool WriteHistory(const std::filesystem::path& path) {
    if (!parser) return false;
    std::stringstream records;
    history.Save(records, [](int index) -> std::string {
        if (auto* symbol = parser->GetSymbol(index)) return symbol->name.ToChar();
        return {};
    });
    std::vector<std::string> lines;
    for (std::string line; std::getline(records, line);) lines.push_back(std::move(line));
    if (lines.size() > InventoryArchive::MaxRecords) return false;

    // Write into the slot Union just saved, using ZenGin for both path and I/O.
    auto* archive = zarcFactory->CreateArchiverWrite(
        zSTRING(path.string().c_str()), zARC_MODE_BINARY_SAFE, TRUE, 0);
    if (!archive) return false;
    archive->WriteInt("recordCount", static_cast<int>(lines.size()));
    for (const auto& line : lines) archive->WriteString("record", zSTRING(line.c_str()));
    archive->Close();
    archive->Release();
    return true;
}

std::size_t BoundHotbarSlots() {
    const auto& slots = history.Hotbar();
    return std::count_if(slots.begin(), slots.end(), [](int instance) { return instance >= 0; });
}

void LogInventorySave(std::string_view operation, int slot, std::string_view outcome) {
    wchar_t executable[32768]{};
    const auto size = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
    if (!size || size >= std::size(executable)) return;
    auto path = std::filesystem::path(executable).parent_path() / L"G2NRinventory-save.log";
    std::error_code error;
    const auto length = std::filesystem::file_size(path, error);
    const auto mode = !error && length >= 65536 ? std::ios::trunc : std::ios::app;
    std::ofstream log(path, mode);
    if (log) {
        log << "0.1.22 " << operation << " slot=" << slot << " " << outcome
            << " bindings=" << BoundHotbarSlots() << '\n';
    }
}

void SaveInventory(oCSavegameManager* manager, int slot) {
    FinalizeNativeStockRefresh();
    const auto directory = InventorySaveFolder(manager, slot);
    const auto path = directory / InventorySaveFile;
    const bool written = !directory.empty() && WriteHistory(path);
    std::string detail = written ? "archive verified" : "write failed";
    std::string records;
    if (written && !ReadHistoryRecords(path, records, detail)) detail = "after write: " + detail;
    LogInventorySave("save", slot, detail);
    if (!written && zerr) zerr->Warning(zSTRING("G2NRinventory: could not write G2NRINVENTORY.SAV"));
}

void RestoreInventory(oCSavegameManager* manager, int slot) {
    ResetNativeStockRefresh();
    history = {};
    InvalidateArmorAppearance();
    const auto directory = InventorySaveFolder(manager, slot);
    if (directory.empty()) {
        LogInventorySave("load", slot, "no directory");
        return;
    }
    const auto path = directory / InventorySaveFile;
    std::string archiveStatus, pendingStatus, legacyStatus;
    if (ReadHistory(path, archiveStatus)) {
        LogInventorySave("load", slot, "SAV");
    } else if (ReadHistory(PendingInventorySave(path), pendingStatus)) {
        LogInventorySave("load", slot, "TMP");
    } else if (ReadHistory(directory / L"G2NRinventory.dat", legacyStatus)) {
        LogInventorySave("load", slot, "legacy");
    } else {
        LogInventorySave("load", slot, "SAV=" + archiveStatus + ", TMP=" + pendingStatus + ", legacy=" + legacyStatus);
    }
}

const int* unionSaveSlot = nullptr;

void __cdecl OnUnionSaveEnd() {
    if (ogame && unionSaveSlot && *unionSaveSlot >= 0) SaveInventory(ogame->savegameManager, *unionSaveSlot);
}

void __cdecl OnUnionLoadEnd() {
    if (ogame && unionSaveSlot && *unionSaveSlot >= 0) RestoreInventory(ogame->savegameManager, *unionSaveSlot);
}

void __cdecl UnusedUnionSaveEvent() {}

bool RegisterUnionSaveEvents() {
    // Legacy Union exposes its application callbacks and current slot through Shw32.
    // Resolve them at runtime so the native engine hooks can still serve other loaders.
    if (GetGameVersion() != Engine_G2A) return false;
    const auto core = GetModuleHandleW(L"Shw32.dll");
    if (!core) return false;
    using Event = void (__cdecl*)();
    using Register = void* (__cdecl*)(
        Event, Event, Event, Event, Event, Event, Event,
        Event, Event, Event, Event, Event, Event, Event,
        Event, Event, Event, Event, Event, Event, Event);
    const auto install = reinterpret_cast<Register>(GetProcAddress(core,
        "?CreateRefApplication@CApplication@UnionCore@@SAPAV12@P6AXXZ00000000000000000000@Z"));
    unionSaveSlot = reinterpret_cast<const int*>(GetProcAddress(core,
        "?SaveLoadGameInfo@UnionCore@@3UTSaveLoadGameInfo@1@A"));
    if (!install || !unionSaveSlot) return false;
    constexpr Event idle = UnusedUnionSaveEvent;
    return install(
        idle, idle, idle, idle, idle, idle, idle, // Entry through MenuLoop
        idle, OnUnionSaveEnd,
        idle, idle, // New game
        idle, OnUnionLoadEnd, // Load a saved game
        idle, idle, idle, idle, idle, idle, idle, idle) != nullptr;
}

const bool useUnionSaveEvents = RegisterUnionSaveEvents();

void __fastcall SaveInventoryWithSlot(oCSavegameManager*, void*, int);
auto SaveInventoryWithSlotHook = Union::CreateHook(
    useUnionSaveEvents ? nullptr : SIGNATURE_OF(&oCSavegameManager::CopyFromCurrent),
    &SaveInventoryWithSlot, Union::HookType::Hook_Detours);

void __fastcall SaveInventoryWithSlot(oCSavegameManager* manager, void* edx, int slot) {
    if (slot >= 0) SaveInventory(manager, -1);
    SaveInventoryWithSlotHook(manager, edx, slot);
}

void __fastcall LoadHistory(oCGame*, void*, int, int);
auto LoadHistoryHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::LoadSavegame), &LoadHistory, Union::HookType::Hook_Detours);

unsigned packedPreviewLoadDepth = 0;

struct PackedPreviewLoadScope {
    PackedPreviewLoadScope() { ++packedPreviewLoadDepth; }
    ~PackedPreviewLoadScope() { --packedPreviewLoadDepth; }
};

void __fastcall LoadHistory(oCGame* game, void* edx, int slot, int globals) {
    const PackedPreviewLoadScope loading;
    ResetNativeStockRefresh();
    const bool previous = std::exchange(trackingPaused, true);
    if (game == ogame) { ResetInventoryUiForWorld(); RestoreHelmetVisual(); }
    LoadHistoryHook(game, edx, slot, globals);
    trackingPaused = previous;
    if (!useUnionSaveEvents && slot >= 0 && globals && player) {
        RestoreInventory(game->savegameManager, -1);
    }
}

void __fastcall NewGame(oCGame*, void*, int, const zSTRING&);
auto NewGameHook = Union::CreateHook(
    SIGNATURE_OF(&oCGame::LoadGame), &NewGame, Union::HookType::Hook_Detours);

void __fastcall NewGame(oCGame* game, void* edx, int slot, const zSTRING& world) {
    const PackedPreviewLoadScope loading;
    if (game == ogame) { ResetInventoryUiForWorld(); RestoreHelmetVisual(); }
    ResetNativeStockRefresh();
    history = {};
    InvalidateArmorAppearance();
    NewGameHook(game, edx, slot, world);
}

void __fastcall UnpackInventory(oCNpcInventory*, void*);
auto UnpackInventoryHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpcInventory::UnpackItemsInCategory), &UnpackInventory, Union::HookType::Hook_Detours);

void __fastcall UnpackInventory(oCNpcInventory* inv, void* edx) {
    const bool previous = std::exchange(trackingPaused, true);
    UnpackInventoryHook(inv, edx);
    trackingPaused = previous;
}

oCItem* __fastcall TrackInsert(oCNpcInventory*, void*, oCItem*);
auto InsertHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpcInventory::Insert), &TrackInsert, Union::HookType::Hook_Detours);

oCItem* __fastcall TrackInsert(oCNpcInventory* inv, void* edx, oCItem* item) {
    if (trackingPaused || !player || inv != &player->inventory2 || !item || item->amount <= 0
        || item == player->interactItem) return InsertHook(inv, edx, item);
    const int instance = item->GetInstance();
    if (auto* receipt = NativeTransferReceipt::current; receipt && receipt->target == inv && receipt->instance == instance)
        receipt->received = true;
    if (rebuildingInventory == inv) {
        auto change = nativeStockChanges.find(instance);
        if (change != nativeStockChanges.end()) {
            change->second.inserted = true;
            return InsertHook(inv, edx, item);
        }
    }
    const bool reconcileSale = history.ForSale(instance) > 0 && inv->GetNumItemsInPackString() == 0;
    int owned = 0;
    for (auto* node = inv->inventory.GetNextInList(); node; node = node->GetNextInList()) {
        auto* existing = node->GetData();
        if (existing == item) return InsertHook(inv, edx, item);
        if (reconcileSale && existing && !(existing->flags & ITM_FLAG_ACTIVE) && existing->GetInstance() == instance) {
            owned += std::clamp(existing->amount, 0, INT_MAX - owned);
        }
    }
    if (reconcileSale) history.CapForSale(instance, owned);
    auto* result = InsertHook(inv, edx, item);
    if (result) history.Acquire(instance);
    return result;
}

int __fastcall TrackUse(oCNpc*, void*, oCItem*);
auto TrackUseHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpc::UseItem), &TrackUse, Union::HookType::Hook_Detours);

int __fastcall TrackUse(oCNpc* npc, void* edx, oCItem* item) {
    const int previous = std::exchange(directDocument, npc == player ? DocumentInstance(item) : -1);
    const int result = TrackUseHook(npc, edx, item);
    directDocument = previous;
    return result;
}

int __fastcall TrackUseToState(oCNpc*, void*, oCMsgManipulate*);
auto TrackUseToStateHook = Union::CreateHook(
    SIGNATURE_OF(&oCNpc::EV_UseItemToState), &TrackUseToState, Union::HookType::Hook_Detours);

int __fastcall TrackUseToState(oCNpc* npc, void* edx, oCMsgManipulate* message) {
    const bool previous = std::exchange(usingItemState, npc == player);
    const int result = TrackUseToStateHook(npc, edx, message);
    usingItemState = previous;
    return result;
}

void MarkDocumentShown() {
    if (trackingPaused || !player) return;
    const int instance = directDocument >= 0 ? directDocument : usingItemState ? DocumentInstance(player->interactItem) : -1;
    history.MarkRead(instance);
}

void __fastcall TrackDocument(oCDocumentManager*, int);
auto TrackDocumentHook = Union::CreateHook(
    SIGNATURE_OF(&oCDocumentManager::Show), &TrackDocument, Union::HookType::Hook_Detours);

void __fastcall TrackDocument(oCDocumentManager* manager, int id) {
    if ((usingItemState || directDocument >= 0) && manager->GetDocumentView(id)) MarkDocumentShown();
    TrackDocumentHook(manager, id);
}

void __fastcall TrackLegacyDocument(oCDoc*, void*);
auto TrackLegacyDocumentHook = Union::CreateHook(
    SIGNATURE_OF(&oCDoc::Show), &TrackLegacyDocument, Union::HookType::Hook_Detours);

void __fastcall TrackLegacyDocument(oCDoc* document, void* edx) {
    MarkDocumentShown();
    TrackLegacyDocumentHook(document, edx);
}
