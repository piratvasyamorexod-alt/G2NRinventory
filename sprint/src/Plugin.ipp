#pragma once
#include "sprint_state.hpp"
#include <cstring>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <fstream>
#include <filesystem>
#include <cstdio>
#include <utility>
#include <string_view>
namespace GOTHIC_NAMESPACE {
namespace {
constexpr unsigned long HumanChecksum=0xc63488c2UL;
constexpr char Overlay[]="G2NR_SPRINT.MDS";
constexpr char LandOverlay[]="G2NR_SPRINT_LAND.MDS";
constexpr char AcroLandOverlay[]="G2NR_SPRINT_ALAND.MDS";
constexpr char FallOverlay[]="G2NR_SPRINT_FALL.MDS";
constexpr char MagFallOverlay[]="G2NR_SPRINT_MFALL.MDS";
bool landOverlayFailed=false, fallOverlayFailed=false;
std::uintptr_t lastLandSignature=0;
G2NRSprint::State state;
bool changingWorld=false, shuttingDown=false;
oCNpc* knownHero=nullptr;
zCWorld* knownWorld=nullptr;
bool loggedUnsupported=false;
bool previousLanding=false;
int previousLandingBody=-1;

void Log(const char* line) {
    // GothicStarter may launch the game with the installation root as CWD.
    // Prefer the actual executable's directory rather than the CWD.
    wchar_t exe[32768]{};
    const DWORD n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(sizeof(exe)/sizeof(exe[0])));
    std::ofstream file;
    if (n>0 && n<sizeof(exe)/sizeof(exe[0])) {
        const auto path=std::filesystem::path(exe).parent_path()/L"G2NRSprint.log";
        file.open(path,std::ios::app);
    }
    if (!file) { file.clear(); file.open("G2NRSprint.log",std::ios::app); }
    if (file) file << "[G2NRSprint 0.3.9] " << line << '\n';
}
bool Focus() {
    HWND window=GetForegroundWindow();
    return hWndApp && window && GetAncestor(window,GA_ROOT)==GetAncestor(hWndApp,GA_ROOT);
}
bool Eq(const zSTRING& s,const char* text) {
    return _stricmp(s.ToChar(),text)==0;
}
bool HasOverlay(const oCNpc& hero,const char* name) {
    for (int i=0;i<hero.activeOverlays.GetNumInList();++i)
        if (Eq(hero.activeOverlays[i],name)) return true;
    return false;
}
bool OwnOverlay(const oCNpc& hero) { return HasOverlay(hero,Overlay); }
bool PrototypeName(const zSTRING& name,const char* wanted) {
    std::string_view value(name.ToChar());
    const auto slash=value.find_last_of("\\/");
    if (slash!=std::string_view::npos) value.remove_prefix(slash+1);
    const auto dot=value.find_last_of('.');
    if (dot!=std::string_view::npos) value=value.substr(0,dot);
    return value.size()==std::strlen(wanted) && _strnicmp(value.data(),wanted,value.size())==0;
}
bool OwnPrototype(const zCModelPrototype* proto) {
    return proto && (PrototypeName(proto->modelProtoName,"G2NR_SPRINT") || PrototypeName(proto->modelProtoFileName,"G2NR_SPRINT"));
}
bool ModelHasOwn(zCModel* model) {
    if (!model) return false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i)
        if (OwnPrototype(model->modelProtoList[i])) return true;
    return false;
}
bool NamedPrototype(const zCModelPrototype* proto,const char* name) {
    return proto && (PrototypeName(proto->modelProtoName,name) || PrototypeName(proto->modelProtoFileName,name));
}
bool LandingPrototype(const zCModelPrototype* proto) {
    return NamedPrototype(proto,"G2NR_SPRINT_LAND") || NamedPrototype(proto,"G2NR_SPRINT_ALAND")
        || NamedPrototype(proto,"G2NR_SPRINT_FALL") || NamedPrototype(proto,"G2NR_SPRINT_MFALL");
}
bool HasLandingModel(zCModel* model,const char* name) {
    if (!model) return false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i)
        if (NamedPrototype(model->modelProtoList[i],name)) return true;
    return false;
}
bool ActiveByName(zCModel*,const char*);
bool LandingActive(zCModel* model) {
    if (!model) return false;
    if ((HasLandingModel(model,"G2NR_SPRINT_LAND") || HasLandingModel(model,"G2NR_SPRINT_ALAND"))
        && (ActiveByName(model,"T_JUMP_2_RUNL") || ActiveByName(model,"T_JUMP_2_MAGRUNL"))) return true;
    return (HasLandingModel(model,"G2NR_SPRINT_FALL") || HasLandingModel(model,"G2NR_SPRINT_MFALL"))
        && ActiveByName(model,"T_FALLDN_2_RUNL");
}
void RemoveFall() {
    if (!player || !player->GetHomeWorld()) return;
    auto* model=player->GetModel();
    if (HasOverlay(*player,FallOverlay) || HasLandingModel(model,"G2NR_SPRINT_FALL"))
        player->RemoveOverlay(zSTRING(FallOverlay));
    model=player->GetModel();
    if (HasOverlay(*player,MagFallOverlay) || HasLandingModel(model,"G2NR_SPRINT_MFALL"))
        player->RemoveOverlay(zSTRING(MagFallOverlay));
}
void RemoveLanding() {
    RemoveFall();
    lastLandSignature=0;
    if (!player || !player->GetHomeWorld()) return;
    auto* model=player->GetModel();
    if (HasOverlay(*player,LandOverlay) || HasLandingModel(model,"G2NR_SPRINT_LAND"))
        player->RemoveOverlay(zSTRING(LandOverlay));
    model=player->GetModel();
    if (HasOverlay(*player,AcroLandOverlay) || HasLandingModel(model,"G2NR_SPRINT_ALAND"))
        player->RemoveOverlay(zSTRING(AcroLandOverlay));
}
// Do not overwrite another mod's native jump or landing graph. The original
// Acrobatics overlay has a different rotation/landing pose, so use its own
// preserved roll and a separate matched transition rather than the standard one.
enum class LandVariant { None, Normal, Acrobatics };
const zCModelAni* ProtoAni(const zCModelPrototype* proto,const char* name) {
    if (!proto) return nullptr;
    for (int j=0;j<proto->protoAnis.GetNumInList();++j) {
        const auto* ani=proto->protoAnis[j];
        if (ani && Eq(ani->aniName,name)) return ani;
    }
    return nullptr;
}
bool NativeFrames(const zCModelPrototype* proto,const char* name,int frames) {
    const auto* ani=ProtoAni(proto,name);
    return ani && ani->aniType==zMDL_ANI_TYPE_NORMAL && ani->numFrames==frames
        && std::fabs(ani->fpsRate-25.f)<0.01f;
}
std::uintptr_t LandSignature(zCModel* model) {
    if (!model) return 0;
    auto sig=reinterpret_cast<std::uintptr_t>(model);
    for (int i=0;i<model->modelProtoList.GetNumInList();++i)
        sig=(sig*16777619u)^reinterpret_cast<std::uintptr_t>(model->modelProtoList[i]);
    return sig?sig:1;
}
LandVariant DetectLandingVariant(zCModel* model) {
    if (!model || model->modelProtoList.GetNumInList()<1) return LandVariant::None;
    auto* base=model->modelProtoList[0];
    // Only the verified original blend graph and frame layout are compatible.
    if (!NativeFrames(base,"S_JUMP",1) || !NativeFrames(base,"S_FALLDN",1)
        || !NativeFrames(base,"T_JUMP_2_STAND",15) || !NativeFrames(base,"T_FALLDN_2_STAND",11)) return LandVariant::None;
    for (const char* name : {"T_JUMP_2_RUNL","T_JUMP_2_MAGRUNL","T_FALLDN_2_RUNL"}) {
        const auto* ani=ProtoAni(base,name);
        if (!ani || ani->aniType!=zMDL_ANI_TYPE_BLEND) return LandVariant::None;
    }
    bool acro=false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* proto=model->modelProtoList[i];
        if (!proto || OwnPrototype(proto) || LandingPrototype(proto)) continue;
        if (NamedPrototype(proto,"HUMANS_ACROBATIC")) {
            if (!NativeFrames(proto,"S_JUMP",1) || !NativeFrames(proto,"T_JUMP_2_RUNL",16)
                || !NativeFrames(proto,"T_FALLDN_2_RUNL",24)) return LandVariant::None;
            acro=true; continue;
        }
        for (int j=0;j<proto->protoAnis.GetNumInList();++j) {
            const auto* ani=proto->protoAnis[j];
            if (ani && (Eq(ani->aniName,"S_JUMP") || Eq(ani->aniName,"S_FALLDN")
                || Eq(ani->aniName,"T_JUMP_2_RUNL") || Eq(ani->aniName,"T_JUMP_2_MAGRUNL")
                || Eq(ani->aniName,"T_FALLDN_2_RUNL") || Eq(ani->aniName,"T_FALLDN_2_STAND"))) return LandVariant::None;
        }
    }
    for (const char* name : {"T_JUMP_2_RUNL","T_JUMP_2_MAGRUNL","T_FALLDN_2_RUNL"}) {
        const int id=model->GetAniIDFromAniName(zSTRING(name));
        if (id<0) return LandVariant::None;
        auto* ani=model->GetAniFromAniID(id);
        if (!ani || !Eq(ani->aniName,name)) return LandVariant::None;
    }
    // Acrobatic flips keep their original native landing and rollover.
    return acro?LandVariant::None:LandVariant::Normal;
}
void SyncLanding(zCModel* model) {
    if (!player || !model || landOverlayFailed) return;
    const auto signature=LandSignature(model);
    if (signature==lastLandSignature) return;
    if (LandingActive(model)) return;
    const auto variant=DetectLandingVariant(model);
    const bool normal=HasOverlay(*player,LandOverlay) && HasLandingModel(model,"G2NR_SPRINT_LAND");
    const bool acro=HasOverlay(*player,AcroLandOverlay) && HasLandingModel(model,"G2NR_SPRINT_ALAND");
    if ((variant==LandVariant::Normal && normal && !acro) ||
        (variant==LandVariant::Acrobatics && acro && !normal)) { lastLandSignature=signature; return; }
    if (normal || acro || HasOverlay(*player,LandOverlay) || HasOverlay(*player,AcroLandOverlay)) RemoveLanding();
    if (variant==LandVariant::None) { lastLandSignature=LandSignature(player->GetModel()); return; }
    const char* mds=variant==LandVariant::Normal?LandOverlay:AcroLandOverlay;
    const char* name=variant==LandVariant::Normal?"G2NR_SPRINT_LAND":"G2NR_SPRINT_ALAND";
    player->ApplyOverlay(zSTRING(mds));
    if (!HasOverlay(*player,mds) || !HasLandingModel(player->GetModel(),name)) {
        RemoveLanding(); landOverlayFailed=true; Log("landing overlay unavailable; native landing retained");
    } else { lastLandSignature=LandSignature(player->GetModel()); Log(variant==LandVariant::Normal?"normal landing overlay applied":"acrobatic landing overlay applied"); }
}
// Only override existing native T_FALLDN_2_RUNL. ZModelProtoExtender
// takes a different (global array insertion) branch for new animation IDs;
// avoid that completely, and keep the already tested LAND overlay unchanged.
// A single mode-specific fall overlay is active at a time; the mode may
// change only on safe ground, never during a running landing or in flight.
void SyncFall(zCModel* model) {
    if (!player || !model || LandingActive(model)) return;
    if (fallOverlayFailed || landOverlayFailed || !HasLandingModel(model,"G2NR_SPRINT_LAND")) { RemoveFall(); return; }
    const bool mag=player->GetWeaponMode()==NPC_WEAPON_MAG;
    const char* desired=mag?MagFallOverlay:FallOverlay;
    const char* desiredName=mag?"G2NR_SPRINT_MFALL":"G2NR_SPRINT_FALL";
    const char* other=mag?FallOverlay:MagFallOverlay;
    const char* otherName=mag?"G2NR_SPRINT_FALL":"G2NR_SPRINT_MFALL";
    if (HasOverlay(*player,desired) && HasLandingModel(model,desiredName)
        && !HasOverlay(*player,other) && !HasLandingModel(model,otherName)) return;
    if (DetectLandingVariant(model)!=LandVariant::Normal) { RemoveFall(); return; }
    RemoveFall();
    model=player->GetModel();
    if (!model || HasOverlay(*player,other) || HasLandingModel(model,otherName)
        || HasOverlay(*player,desired) || HasLandingModel(model,desiredName)) {
        fallOverlayFailed=true;Log("fall overlay removal failed; native fallback");return;
    }
    player->ApplyOverlay(zSTRING(desired));
    model=player->GetModel();
    if (!HasOverlay(*player,desired) || !HasLandingModel(model,desiredName)) {
        RemoveFall();fallOverlayFailed=true;Log("fall overlay unavailable; native fallback");
    } else Log(mag?"native-ID fall overlay applied (magic)":"native-ID fall overlay applied (normal)");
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
        if (!proto || OwnPrototype(proto) || LandingPrototype(proto)) continue;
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
    RemoveLanding();
    if (OwnOverlay(*player) || ModelHasOwn(player->GetModel())) {
        player->RemoveOverlay(zSTRING(Overlay));
        Log("overlay removed");
    }
}
void RemoveWhenGrounded() {
    if (!player) return;
    if (LandingActive(player->GetModel())) return;
    const auto* ai=player->GetAnictrl();
    const int body=player->GetBodyState() & BS_ONLY_STATE;
    if (ai && (body==BS_JUMP || body==BS_FALL ||
        (ai->aboveFloor>50.0f && body!=BS_SWIM && body!=BS_DIVE))) return;
    Remove();
}
void Reset() {
    previousLanding=false; previousLandingBody=-1;
    Remove(); state.reset(); knownHero=nullptr; knownWorld=nullptr; loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false;
}
void TraceLanding() {
    // Use the same validated animation-ID lookup already used for lifetime
    // management. Only log transitions, never enumerate raw active channels.
    if (!player || !player->GetHomeWorld()) return;
    auto* model=player->GetModel();
    const bool active=LandingActive(model);
    const int body=player->GetBodyState() & BS_ONLY_STATE;
    if (active!=previousLanding || (active && body!=previousLandingBody)) {
        char msg[128]{};
        const auto* ai=player->GetAnictrl();
        std::snprintf(msg,sizeof(msg),"landing %s: body=%d aboveFloor=%.1f",active?"active":"ended",body,ai?static_cast<double>(ai->aboveFloor):-1.0);
        Log(msg);
    }
    previousLanding=active; previousLandingBody=active?body:-1;
}
void Tick() {
    if (shuttingDown || changingWorld || !ogame || !player || !player->GetHomeWorld()) return;
    if (knownHero!=player || knownWorld!=player->GetHomeWorld()) {
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false;
        previousLanding=false; previousLandingBody=-1;
        Remove();
    }
    TraceLanding();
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
    if (OwnOverlay(*player) && ModelHasOwn(model)) { SyncLanding(model); SyncFall(player->GetModel()); return; }
    RemoveLanding();
    if (OwnOverlay(*player)) player->RemoveOverlay(zSTRING(Overlay));
    player->ApplyOverlay(zSTRING(Overlay));
    if (!OwnOverlay(*player) || !ModelHasOwn(player->GetModel())) {
        state.enabled=false;
        Remove(); Log("overlay application failed; sprint disabled");
    } else { Log("overlay applied"); SyncLanding(player->GetModel()); SyncFall(player->GetModel()); }
}
int __fastcall HandleY(oCGame*,void*,int);
auto KeyHook=Union::CreateHook(SIGNATURE_OF(&oCGame::HandleEvent),&HandleY,Union::HookType::Hook_Detours);
int __fastcall HandleY(oCGame* game,void* edx,int key) {
    if (game!=ogame || key!=KEY_Y || !Context()
        || ((GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_SHIFT)|GetAsyncKeyState(VK_CONTROL))&0x8000))
        return KeyHook(game,edx,key);
    if (knownHero!=player || knownWorld!=player->GetHomeWorld()) {
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false;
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
// The native short-fall landing is selected by oCAniCtrl_Human and passed
// into zCAIPlayer::LandAndStartAni(zCModelAni*) at 0x00511BC0. The native
// caller looks up T_FALLDN_2_STAND (0x006B5B12 etc.) and then asks for the
// original active ID to set its next animation. A distinct named clip
// already has its own next animation; the caller's absent-original-ID
// check returns normally. Native LandAndStartAni still performs physics.
bool ForwardHeld() {
    if (!zinput) return false;
    zCArray<unsigned short> bindings;
    zinput->GetBinding(zLOGICKEY_UP,bindings);
    for (int i=0;i<bindings.GetNumInList();++i) {
        if (bindings[i] && zinput->KeyPressed(bindings[i])) return true;
    }
    return false;
}
zCModelAni* MovingFall(zCAIPlayer* ai,zCModelAni* native) {
    if (!state.enabled || state.saving || !native || !Eq(native->aniName,"T_FALLDN_2_STAND")
        || !player || ai!=player->GetAnictrl() || ai->vob!=player || !Context() || !ForwardHeld()
        || player->GetInteractMob() || player->interactItem || ai->waterLevel!=0) return native;
    auto* model=player->GetModel();
    const int mode=player->GetWeaponMode();
    if (!model || ai->model!=model || !Compatible(model) || !OwnOverlay(*player)
        || !ModelHasOwn(model) || !HasLandingModel(model,"G2NR_SPRINT_LAND")
        || (mode!=NPC_WEAPON_NONE && mode!=NPC_WEAPON_MAG)
        || (mode==NPC_WEAPON_NONE && (player->GetLeftHand() || player->GetRightHand()))
        || (player->GetBodyState() & BS_MOD_ACTIVE) || !ActiveByName(model,"S_FALLDN")) return native;
    // Remain conservative if another mod has changed this graph or the
    // original stand landing. Acrobatic / damaging FALLEN paths are native.
    if (DetectLandingVariant(model)!=LandVariant::Normal || ConflictingRunOverlay(model)
        || ProtoAni(model->modelProtoList[0],"T_FALLDN_2_STAND")!=native) return native;
    const bool mag=mode==NPC_WEAPON_MAG;
    const char* expectedOverlay=mag?MagFallOverlay:FallOverlay;
    const char* expectedProto=mag?"G2NR_SPRINT_MFALL":"G2NR_SPRINT_FALL";
    const char* otherProto=mag?"G2NR_SPRINT_FALL":"G2NR_SPRINT_MFALL";
    if (fallOverlayFailed || !HasOverlay(*player,expectedOverlay) || !HasLandingModel(model,expectedProto)
        || HasLandingModel(model,otherProto)) return native;
    const char* name="T_FALLDN_2_RUNL";
    const char* next=mag?"S_MAGRUNL":"S_RUNL";
    const int id=model->GetAniIDFromAniName(zSTRING(name));
    if (id<0) return native;
    auto* replacement=model->GetAniFromAniID(id);
    bool ownsReplacement=false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* proto=model->modelProtoList[i];
        if (NamedPrototype(proto,expectedProto) && ProtoAni(proto,name)==replacement) ownsReplacement=true;
    }
    if (!ownsReplacement || !replacement || !Eq(replacement->aniName,name) || !Eq(replacement->nextAniName,next)
        || replacement->aniType!=zMDL_ANI_TYPE_NORMAL || replacement->numFrames!=49
        || std::fabs(replacement->fpsRate-50.f)>.01f) return native;
    Log(mode==NPC_WEAPON_MAG?"moving fall landing (magic)":"moving fall landing (normal)");
    return replacement;
}
void __fastcall LandAndStart(zCAIPlayer*,void*,zCModelAni*);
auto FallLandingHook=Union::CreateHook(SIGNATURE_OF(static_cast<void(zCAIPlayer::*)(zCModelAni*)>(&zCAIPlayer::LandAndStartAni)),
    &LandAndStart,Union::HookType::Hook_Detours);
void __fastcall LandAndStart(zCAIPlayer* ai,void* edx,zCModelAni* native) {
    auto* selected=ai?MovingFall(ai,native):native;
    if (selected==native && native && ai && player && ai==player->GetAnictrl()
        && state.enabled && Eq(native->aniName,"T_FALLDN_2_STAND")) {
        char msg[160]{};
        auto* model=player->GetModel();
        std::snprintf(msg,sizeof(msg),"native short fall: forward=%d fallHold=%d overlay=%d body=%d water=%d",
            ForwardHeld()?1:0,model&&ActiveByName(model,"S_FALLDN")?1:0,
            model&&HasLandingModel(model,"G2NR_SPRINT_LAND")?1:0,
            player->GetBodyState() & BS_ONLY_STATE,ai->waterLevel);
        Log(msg);
    }
    FallLandingHook(ai,edx,selected);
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
// Only the hero's original forward wading cycle is accelerated. Water
// depth/transition decisions remain entirely native; do not stack another
// animation override (including the vanilla speed-potion waterwalk).
bool FastWade(zCModel* model) {
    if (!state.enabled || !player || model!=player->GetModel() || !Context()
        || !Compatible(model) || !ForwardHeld()
        || player->GetWeaponMode()!=NPC_WEAPON_NONE
        || player->GetLeftHand() || player->GetRightHand()
        || player->GetInteractMob() || player->interactItem) return false;
    const auto* ai=player->GetAnictrl();
    const int bs=player->GetBodyState();
    if (!ai || ai->GetActionMode()!=ANI_ACTION_WATERWALK
        || (ai->waterLevel!=1 && ai->waterLevel!=2) || (bs & BS_MOD_ACTIVE)
        || OwnOverlay(*player) || ModelHasOwn(model)) return false;
    const int id=model->GetAniIDFromAniName(zSTRING("S_WALKWL"));
    if (id<0) return false;
    auto* ani=model->GetAniFromAniID(id);
    if (!ani || ani!=ProtoAni(model->modelProtoList[0],"S_WALKWL")
        || !Eq(ani->aniName,"S_WALKWL") || ani->aniType!=zMDL_ANI_TYPE_NORMAL
        || !model->IsAniActive(ani)) return false;
    for (const char* transition : {
        "T_WALK_2_WALKWL","T_WALKWL_2_WALK","T_WALKWR_2_WALK",
        "T_WALKL_2_WALKWL","T_WALKWL_2_WALKL",
        "T_RUNL_2_WALKWL","T_WALKWL_2_RUNL",
        "T_SNEAKL_2_WALKWL","T_WALKWL_2_SNEAKL",
        "T_SWIMF_2_WALKWL","T_WALKWL_2_SWIMF",
        "T_WALKWSTRAFEL","T_WALKWSTRAFER","T_WALKWTURNL","T_WALKWTURNR",
        "S_WALKWBL","S_WALKWBR"
    }) if (ActiveByName(model,transition)) return false;
    return true;
}
void __fastcall AdvanceAnis(zCModel*,void*);
auto AdvanceAnisHook=Union::CreateHook(SIGNATURE_OF(&zCModel::AdvanceAnis),&AdvanceAnis,Union::HookType::Hook_Detours);
void __fastcall AdvanceAnis(zCModel* model,void* edx) {
    if (!model || !std::isfinite(model->timeScale)
        || model->timeScale<=0.f) { AdvanceAnisHook(model,edx); return; }
    const float multiplier=FastSurfaceSwim(model)?1.4f:FastWade(model)?1.65f:1.f;
    if (multiplier==1.f) { AdvanceAnisHook(model,edx); return; }
    // Model-local and scoped to the engine's animation update. No change
    // to other NPCs, saved state, scripted animation FPS or global timer.
    const float prior=model->timeScale;
    model->timeScale=prior*multiplier;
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
