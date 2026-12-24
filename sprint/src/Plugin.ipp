#pragma once
#include "sprint_state.hpp"
#include <cstring>
#include <cmath>
#include <fstream>
#include <utility>
#include <string_view>
namespace GOTHIC_NAMESPACE {
namespace {
constexpr unsigned long HumanChecksum=0xc63488c2UL;
constexpr char Overlay[]="G2NR_SPRINT.MDS";
G2NRSprint::State state;
bool changingWorld=false, shuttingDown=false;
oCNpc* knownHero=nullptr;
zCWorld* knownWorld=nullptr;
bool loggedUnsupported=false;

void Log(const char* line) {
    std::ofstream file("G2NRSprint.log", std::ios::app);
    if (file) file << "[G2NRSprint 0.3.2] " << line << '\n';
}
bool Focus() {
    HWND window=GetForegroundWindow();
    return hWndApp && window && GetAncestor(window,GA_ROOT)==GetAncestor(hWndApp,GA_ROOT);
}
bool Eq(const zSTRING& s,const char* text) {
    return _stricmp(s.ToChar(),text)==0;
}
bool OwnOverlay(const oCNpc& hero) {
    for (int i=0;i<hero.activeOverlays.GetNumInList();++i)
        if (Eq(hero.activeOverlays[i],Overlay)) return true;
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
                || Eq(ani->aniName,"T_RUNL_2_RUN") || Eq(ani->aniName,"S_MAGRUNL")
                || Eq(ani->aniName,"T_MAGRUN_2_MAGRUNL") || Eq(ani->aniName,"T_MAGRUNL_2_MAGRUN"))) return true;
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
    if (!Context() || player->GetInteractMob() || player->interactItem) return false;
    const int mode=player->GetWeaponMode();
    // Readied magic has its own native locomotion names. Physical weapons remain excluded.
    if (mode!=NPC_WEAPON_NONE && mode!=NPC_WEAPON_MAG) return false;
    if (mode==NPC_WEAPON_NONE && (player->GetLeftHand() || player->GetRightHand())) return false;
    auto* ai=player->GetAnictrl();
    if (!ai) return false;
    const int bs=player->GetBodyState();
    if (bs & BS_MOD_ACTIVE) return false;
    const int body=bs & BS_ONLY_STATE;
    const auto action=ai->GetActionMode();
    if (ai->walkmode!=ANI_WALKMODE_RUN || action>=ANI_ACTION_WATERWALK
        || ai->aboveFloor>50.0f) return false;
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
    if (ai && (body==BS_JUMP || body==BS_FALL ||
        (ai->aboveFloor>50.0f && body!=BS_SWIM && body!=BS_DIVE))) return;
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
    if (!state.enabled || state.saving || !MovementSafe()) { RemoveWhenGrounded(); return; }
    auto* model=player->GetModel();
    if (!Compatible(model)) {
        Remove();
        if (!loggedUnsupported) { Log("unsupported model hierarchy; sprint suspended"); loggedUnsupported=true; }
        return;
    }
    if (ConflictingRunOverlay(model)) { Remove(); return; }
    if (OwnOverlay(*player) && ModelHasOwn(model)) return;
    if (OwnOverlay(*player)) player->RemoveOverlay(zSTRING(Overlay));
    player->ApplyOverlay(zSTRING(Overlay));
    if (!OwnOverlay(*player) || !ModelHasOwn(player->GetModel())) {
        state.enabled=false;
        Remove(); Log("overlay application failed; sprint disabled");
    } else Log("overlay applied");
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
// Speed the player's native surface swim cycle without replacing its animation
// prototype. Native animation IDs and transition graph therefore remain intact.
// No raw channel enumeration or persistent writes to shared animation prototypes.
bool ActiveByName(zCModel* model,const char* name) {
    const int id=model->GetAniIDFromAniName(zSTRING(name));
    if (id<0) return false;
    auto* ani=model->GetAniFromAniID(id);
    return ani && Eq(ani->aniName,name) && model->IsAniActive(ani);
}
bool FastSurfaceSwim(zCModel* model) {
    if (!state.enabled || !player || model!=player->GetModel() || !Context()
        || !Compatible(model) || player->GetWeaponMode()!=NPC_WEAPON_NONE
        || player->GetLeftHand() || player->GetRightHand()
        || player->GetInteractMob() || player->interactItem) return false;
    const auto* ai=player->GetAnictrl();
    const int bs=player->GetBodyState();
    if (!ai || ai->GetActionMode()!=ANI_ACTION_SWIM || (bs & BS_MOD_ACTIVE)
        || (bs & BS_ONLY_STATE)!=BS_SWIM || OwnOverlay(*player) || ModelHasOwn(model)) return false;
    if (!ActiveByName(model,"S_SWIMF")) return false;
    // Leave all entry/exit/dive blends at their native playback rate even
    // when the surface clip is still fading out.
    return !ActiveByName(model,"T_SWIM_2_DIVE") && !ActiveByName(model,"T_SWIMF_2_DIVE")
        && !ActiveByName(model,"T_SWIMF_2_SWIM") && !ActiveByName(model,"T_SWIMF_2_WALKWL")
        && !ActiveByName(model,"T_SWIM_2_SWIMF") && !ActiveByName(model,"T_WALKWL_2_SWIMF")
        && !ActiveByName(model,"T_SWIM_2_HANG");
}
void __fastcall AdvanceAnis(zCModel*,void*);
auto AdvanceAnisHook=Union::CreateHook(SIGNATURE_OF(&zCModel::AdvanceAnis),&AdvanceAnis,Union::HookType::Hook_Detours);
void __fastcall AdvanceAnis(zCModel* model,void* edx) {
    if (!model || !FastSurfaceSwim(model) || !std::isfinite(model->timeScale)
        || model->timeScale<=0.f) { AdvanceAnisHook(model,edx); return; }
    // Model-local and scoped to the engine's animation update. No change
    // to other NPCs, saved state, scripted animation FPS or global timer.
    const float prior=model->timeScale;
    model->timeScale=prior*1.4f;
    AdvanceAnisHook(model,edx);
    model->timeScale=prior;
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
