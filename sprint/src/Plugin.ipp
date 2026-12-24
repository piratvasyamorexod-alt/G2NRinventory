#pragma once
#include "sprint_state.hpp"
#include <cstring>
#include <fstream>
#include <utility>
#include <string_view>
#include <filesystem>
#include <string>
namespace GOTHIC_NAMESPACE {
namespace {
constexpr unsigned long HumanChecksum=0xc63488c2UL;
constexpr char Overlay[]="G2NR_SPRINT.MDS";
G2NRSprint::State state;
bool changingWorld=false, shuttingDown=false;
oCNpc* knownHero=nullptr;
zCWorld* knownWorld=nullptr;
bool loggedUnsupported=false, loggedStartup=false;
const zCModelAni* lastTraceAni=nullptr;
const char* lastBlock=nullptr;
std::filesystem::path LogPath() {
    wchar_t exe[1024]{};
    const DWORD n=GetModuleFileNameW(nullptr,exe,1024);
    if (n>0 && n<1024) return std::filesystem::path(exe).parent_path()/"G2NRSprint.log";
    return "G2NRSprint.log";
}

void Log(const char* line) {
    std::ofstream file(LogPath(), std::ios::app);
    if (file) file << "[G2NRSprint 0.1.1] " << line << '\n';
}
void Block(const char* reason) {
    if (lastBlock==reason) return;
    lastBlock=reason;
    if (reason) Log(reason);
}
void TraceAni(zCModel* model) {
    if (!model || !state.enabled) return;
    for (auto* a : model->aniChannels) {
        if (!a || !a->protoAni || a->isFadingOut) continue;
        auto* ani=a->protoAni;
        const char* name=ani->aniName.ToChar();
        if (_stricmp(name,"S_RUNL")!=0 && _stricmp(name,"T_RUN_2_RUNL")!=0 && _stricmp(name,"T_RUNL_2_RUN")!=0) continue;
        if (lastTraceAni==ani) return;
        lastTraceAni=ani;
        std::string line="active ";
        line+=name; line+=" source="; line+=ani->ascName.ToChar();
        line+=" frames="+std::to_string(ani->numFrames);
        line+=" fps="+std::to_string(ani->fpsRate);
        Log(line.c_str()); return;
    }
    lastTraceAni=nullptr;
}
void TraceResolved(zCModel* model) {
    if (!model) return;
    const auto id=model->GetAniIDFromAniName(zSTRING("S_RUNL"));
    auto* a=id>=0 ? model->GetAniFromAniID(id) : nullptr;
    if (!a) { Log("resolved S_RUNL absent"); return; }
    std::string line="resolved S_RUNL source=";
    line+=a->ascName.ToChar(); line+=" frames="+std::to_string(a->numFrames);
    line+=" fps="+std::to_string(a->fpsRate); Log(line.c_str());
}
bool Focus() {
    HWND window=GetForegroundWindow();
    return hWndApp && window && GetAncestor(window,GA_ROOT)==GetAncestor(hWndApp,GA_ROOT);
}
bool Eq(const zSTRING& s,const char* text) {
    return _stricmp(s.ToChar(),text)==0;
}
bool IsOwnName(const zSTRING& name);
bool OwnOverlay(const oCNpc& hero) {
    for (int i=0;i<hero.activeOverlays.GetNumInList();++i)
        if (IsOwnName(hero.activeOverlays[i])) return true;
    return false;
}
bool IsOwnName(const zSTRING& name) {
    std::string_view value(name.ToChar());
    const auto slash=value.find_last_of("\\/");
    if (slash!=std::string_view::npos) value.remove_prefix(slash+1);
    const auto dot=value.find_last_of('.');
    if (dot!=std::string_view::npos) value=value.substr(0,dot);
    return value.size()==11 && _strnicmp(value.data(),"G2NR_SPRINT",11)==0;
}
bool OwnPrototype(const zCModelPrototype* proto) {
    return proto && (IsOwnName(proto->modelProtoName) || IsOwnName(proto->modelProtoFileName));
}
bool ModelHasOwn(zCModel* model) {
    if (!model) return false;
    if (model->HasAppliedModelProtoOverlay(zSTRING(Overlay))) return true;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i)
        if (OwnPrototype(model->modelProtoList[i])) return true;
    return false;
}
bool Compatible(zCModel* model) {
    if (!model || model->modelProtoList.GetNumInList()<1) return false;
    auto* base=model->modelProtoList[0];
    return base && base->nodeListChecksum==HumanChecksum && base->nodeList.GetNumInList()==34;
}
bool ConflictingRunOverlay(zCModel* model) {
    if (!model) return true;
    // Leave another active run override (speed potion, injured gait or other sprint mod) alone.
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* proto=model->modelProtoList[i];
        if (!proto || OwnPrototype(proto)) continue;
        for (int j=0;j<proto->protoAnis.GetNumInList();++j) {
            const auto* ani=proto->protoAnis[j];
            if (ani && (Eq(ani->aniName,"S_RUNL") || Eq(ani->aniName,"T_RUN_2_RUNL")
                || Eq(ani->aniName,"T_RUNL_2_RUN"))) return true;
        }
    }
    return false;
}
bool Context() {
    if (shuttingDown || changingWorld || state.saving || !ogame || !player || !player->GetHomeWorld()
        || player->GetHomeWorld()!=ogame->GetWorld() || ogame->inLoadSaveGame || ogame->loadNextLevel
        || ogame->IsOnPause() || !ogame->GetShowPlayerStatus() || zCMenu::GetActive() || !Focus()
        || player->IsDead() || player->IsUnconscious() || player->inventory2.IsOpen()
        || player->IsInGlobalCutscene() || !oCInformationManager::GetInformationManager().HasFinished()) return false;
    for (auto* node=oCItemContainer::contList.GetNextInList();node;node=node->GetNextInList()) {
        auto* container=node->GetData(); if (container && container->IsOpen()) return false;
    }
    return true;
}
bool MovementSafe() {
    if (!Context() || player->GetWeaponMode()!=NPC_WEAPON_NONE || player->GetLeftHand() || player->GetRightHand()
        || player->GetInteractMob() || player->interactItem) return false;
    auto* ai=player->GetAnictrl();
    if (!ai || ai->walkmode!=ANI_WALKMODE_RUN || ai->GetActionMode()>=ANI_ACTION_WATERWALK
        || ai->aboveFloor>50.0f) return false;
    const int bs=player->GetBodyState();
    if (bs & BS_MOD_ACTIVE) return false;
    const int body=bs & BS_ONLY_STATE;
    return body==BS_STAND || body==BS_RUN || body==BS_SPRINT;
}
void Remove() {
    // Never dereference a remembered hero or model after a world transition.
    // Only the exact overlay we own is removed. Native NPC method maintains ani controller IDs.
    if (!player || !player->GetHomeWorld()) return;
    if (OwnOverlay(*player) || ModelHasOwn(player->GetModel())) {
        player->RemoveOverlay(zSTRING(Overlay));
        Log("overlay removed");
    }
}
void RemoveWhenGrounded() {
    if (!player) return;
    const auto* ai=player->GetAnictrl();
    const int body=player->GetBodyState() & BS_ONLY_STATE;
    if (ai && (ai->aboveFloor>50.0f || body==BS_JUMP || body==BS_FALL)) return;
    Remove();
}
void Reset() {
    Remove(); state.reset(); knownHero=nullptr; knownWorld=nullptr; loggedUnsupported=false;
}
void Tick() {
    if (shuttingDown || changingWorld || !ogame || !player || !player->GetHomeWorld()) return;
    if (knownHero!=player || knownWorld!=player->GetHomeWorld()) {
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false;
        Remove();
    }
    const bool down=(GetAsyncKeyState('Y') & 0x8000)!=0 || (zinput && zinput->KeyPressed(KEY_Y));
    state.release(down);
    if (!loggedStartup) { Log("initialized; pressed Y toggles custom sprint"); loggedStartup=true; }
    if (!state.enabled || state.saving) { lastTraceAni=nullptr; Block(nullptr); RemoveWhenGrounded(); return; }
    if (!MovementSafe()) { Block("suspended: native movement/context (armed, item, menu, water or other action)"); RemoveWhenGrounded(); return; }
    auto* model=player->GetModel();
    if (!Compatible(model)) {
        Remove();
        if (!loggedUnsupported) { Log("unsupported model hierarchy; sprint suspended"); loggedUnsupported=true; }
        return;
    }
    if (ConflictingRunOverlay(model)) { Block("suspended: competing run overlay"); Remove(); return; }
    Block(nullptr);
    if (OwnOverlay(*player) && ModelHasOwn(model)) { TraceAni(model); return; }
    if (OwnOverlay(*player)) player->RemoveOverlay(zSTRING(Overlay));
    player->ApplyOverlay(zSTRING(Overlay));
    if (!OwnOverlay(*player) || !ModelHasOwn(player->GetModel())) {
        state.enabled=false;
        Remove(); Log("overlay application failed; sprint disabled");
    } else { Log("overlay applied"); TraceResolved(player->GetModel()); TraceAni(player->GetModel()); }
}
int __fastcall HandleY(oCGame*,void*,int);
auto KeyHook=Union::CreateHook(SIGNATURE_OF(&oCGame::HandleEvent),&HandleY,Union::HookType::Hook_Detours);
int __fastcall HandleY(oCGame* game,void* edx,int key) {
    if (game!=ogame || key!=KEY_Y || !Context()
        || ((GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_SHIFT)|GetAsyncKeyState(VK_CONTROL))&0x8000))
        return KeyHook(game,edx,key);
    if (knownHero!=player || knownWorld!=player->GetHomeWorld()) {
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false;
    }
    if (state.press()) {
        Log(state.enabled?"Y: sprint enabled":"Y: sprint disabled");
    }
    return TRUE;
}
void __fastcall Render(oCGame*,void*);
auto RenderHook=Union::CreateHook(SIGNATURE_OF(&oCGame::Render),&Render,Union::HookType::Hook_Detours);
void __fastcall Render(oCGame* game,void* edx) {
    if (game==ogame) Tick();
    RenderHook(game,edx);
}
void __fastcall Save(oCGame*,void*,int,zBOOL);
auto SaveHook=Union::CreateHook(SIGNATURE_OF(&oCGame::WriteSavegame),&Save,Union::HookType::Hook_Detours);
void __fastcall Save(oCGame* game,void* edx,int slot,zBOOL globals) {
    if (game!=ogame) { SaveHook(game,edx,slot,globals); return; }
    state.saving=true; Remove(); SaveHook(game,edx,slot,globals); state.saving=false;
}
void __fastcall Load(oCGame*,void*,int,zBOOL);
auto LoadHook=Union::CreateHook(SIGNATURE_OF(&oCGame::LoadSavegame),&Load,Union::HookType::Hook_Detours);
void __fastcall Load(oCGame* game,void* edx,int slot,zBOOL globals) {
    if (game!=ogame) { LoadHook(game,edx,slot,globals); return; }
    Reset(); changingWorld=true; LoadHook(game,edx,slot,globals); changingWorld=false; Reset();
}
void __fastcall NewGame(oCGame*,void*,int,const zSTRING&);
auto NewHook=Union::CreateHook(SIGNATURE_OF(&oCGame::LoadGame),&NewGame,Union::HookType::Hook_Detours);
void __fastcall NewGame(oCGame* game,void* edx,int slot,const zSTRING& level) {
    if (game!=ogame) { NewHook(game,edx,slot,level); return; }
    Reset(); changingWorld=true; NewHook(game,edx,slot,level); changingWorld=false; Reset();
}
void __fastcall ChangeLevel(oCGame*,void*,const zSTRING&,const zSTRING&);
auto LevelHook=Union::CreateHook(SIGNATURE_OF(&oCGame::ChangeLevel),&ChangeLevel,Union::HookType::Hook_Detours);
void __fastcall ChangeLevel(oCGame* game,void* edx,const zSTRING& level,const zSTRING& start) {
    if (game!=ogame) { LevelHook(game,edx,level,start); return; }
    Reset(); changingWorld=true; LevelHook(game,edx,level,start); changingWorld=false; Reset();
}
void __fastcall Done(oCGame*,void*);
auto DoneHook=Union::CreateHook(SIGNATURE_OF(&oCGame::Done),&Done,Union::HookType::Hook_Detours);
void __fastcall Done(oCGame* game,void* edx) {
    if (game!=ogame) { DoneHook(game,edx); return; }
    Reset(); shuttingDown=true; DoneHook(game,edx); shuttingDown=false;
}
}
}
