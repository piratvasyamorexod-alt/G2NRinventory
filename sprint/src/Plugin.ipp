#pragma once
#include "sprint_state.hpp"
#include <cstring>
#include <array>
#include <climits>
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
constexpr char WadeOverlay[]="G2NR_SPRINT_WADE.MDS";
constexpr char WadeProto[]="G2NR_SPRINT_WADE";
constexpr const char* WadeNames[]={"S_WALKWL","T_WALK_2_WALKWL","T_WALKWL_2_WALK"};
constexpr char LandOverlay[]="G2NR_SPRINT_LAND.MDS";
constexpr char AcroLandOverlay[]="G2NR_SPRINT_ALAND.MDS";
constexpr char FallOverlay[]="G2NR_SPRINT_FALL.MDS";
constexpr char MagFallOverlay[]="G2NR_SPRINT_MFALL.MDS";
// ZenGin caches references to animation prototypes beyond active channels.
// Keep one reference per exact owned prototype (and its root) until process
// exit. Native Load is filename-cached, so this is deliberately bounded.
constexpr std::array<const char*,6> OwnedNames={"G2NR_SPRINT","G2NR_SPRINT_LAND","G2NR_SPRINT_ALAND",
    "G2NR_SPRINT_FALL","G2NR_SPRINT_MFALL","G2NR_SPRINT_WADE"};
zCModelPrototype* pinnedRoot=nullptr;
std::array<zCModelPrototype*,OwnedNames.size()> pinnedProtos{};
bool pinRejected=false;
bool previousBraking=false;
bool landOverlayFailed=false, fallOverlayFailed=false, wadeOverlayFailed=false;
std::uintptr_t lastLandSignature=0, lastWadeSignature=0;
bool lastWadeAllowed=false;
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
    if (file) file << "[G2NRSprint 0.4.1] " << line << '\n';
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
bool Compatible(zCModel*);
bool WadeBusy(zCModel*);
bool WadeNativeBusy(zCModel*);
const zCModelAni* ProtoAni(const zCModelPrototype*,const char*);
bool ActiveByName(zCModel*,const char*);
bool RootAllowed(zCModel* model) {
    if (!model || model->modelProtoList.GetNumInList()<1) return false;
    auto* root=model->modelProtoList[0];
    return root && root->nodeListChecksum==HumanChecksum && root->nodeList.GetNumInList()==34
        && !root->baseModelProto && (!pinnedRoot || root==pinnedRoot);
}
bool PinPresentOwn(zCModel* model) {
    if (!RootAllowed(model)) return false;
    auto* root=model->modelProtoList[0];
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* p=model->modelProtoList[i];
        for (std::size_t n=0;n<OwnedNames.size();++n) {
            if (!NamedPrototype(p,OwnedNames[n])) continue;
            if (p->baseModelProto!=root || p->refCtr<=0 || p->refCtr==INT_MAX
                || (pinnedProtos[n] && pinnedProtos[n]!=p)) return false;
            if (!pinnedRoot) {
                if (root->refCtr<=0 || root->refCtr==INT_MAX) return false;
                ++root->refCtr; pinnedRoot=root; Log("retained humanoid root for process lifetime");
            }
            if (!pinnedProtos[n]) {
                // AddRef is inline in the native API and in zModelProtoExtender.
                // Keep exactly one reference, never release during a world reset.
                ++p->refCtr; pinnedProtos[n]=p;
                char msg[128]{};
                std::snprintf(msg,sizeof(msg),"retained %s (refs=%d)",OwnedNames[n],p->refCtr);
                Log(msg);
            }
        }
    }
    return true;
}
bool PrepareOwnedApply(zCModel* model) {
    if (pinRejected || !RootAllowed(model) || !PinPresentOwn(model)) return false;
    auto* root=model->modelProtoList[0];
    if (!pinnedRoot) {
        if (root->refCtr<=0 || root->refCtr==INT_MAX) return false;
        ++root->refCtr; pinnedRoot=root; Log("retained humanoid root for process lifetime");
    }
    return true;
}
bool ApplyOwned(const char* mds) {
    if (!player || !PrepareOwnedApply(player->GetModel())) return false;
    player->ApplyOverlay(zSTRING(mds));
    if (!PinPresentOwn(player->GetModel())) {
        pinRejected=true;Log("owned prototype identity mismatch; new overlays disabled");
        return false;
    }
    return true;
}
bool RemoveOwned(const char* mds) {
    if (!player || !player->GetHomeWorld()) return false;
    auto* model=player->GetModel();
    bool present=false;
    if (model) for (int i=1;i<model->modelProtoList.GetNumInList();++i)
        for (auto* name : OwnedNames)
            if (NamedPrototype(model->modelProtoList[i],name)) present=true;
    // A transformed/unsupported model can retain the NPC's overlay-name list,
    // yet have no actual owned prototype. Wait for the compatible root.
    if (!RootAllowed(model) && !present) return false;
    // An overlay already present after native loading must be retained too.
    // If identity is unknown, never remove an unretained animation resource.
    if (!PinPresentOwn(model)) {
        if (!pinRejected) Log("owned prototype identity mismatch on removal; disabled");
        pinRejected=true;
        return false;
    }
    player->RemoveOverlay(zSTRING(mds));
    return true;
}

bool LandingActive(zCModel* model) {
    if (!model) return false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* p=model->modelProtoList[i];
        if (!LandingPrototype(p)) continue;
        for (const char* name : {"T_JUMP_2_RUNL","T_JUMP_2_MAGRUNL","T_FALLDN_2_RUNL"}) {
            const auto* ani=ProtoAni(p,name);
            if (ani && model->IsAniActive(const_cast<zCModelAni*>(ani))) return true;
        }
    }
    return false;
}
void RemoveFall() {
    if (!player || !player->GetHomeWorld()) return;
    auto* model=player->GetModel();
    if (HasOverlay(*player,FallOverlay) || HasLandingModel(model,"G2NR_SPRINT_FALL"))
        RemoveOwned(FallOverlay);
    model=player->GetModel();
    if (HasOverlay(*player,MagFallOverlay) || HasLandingModel(model,"G2NR_SPRINT_MFALL"))
        RemoveOwned(MagFallOverlay);
}
void RemoveLanding() {
    RemoveFall();
    lastLandSignature=0;
    if (!player || !player->GetHomeWorld()) return;
    auto* model=player->GetModel();
    if (HasOverlay(*player,LandOverlay) || HasLandingModel(model,"G2NR_SPRINT_LAND"))
        RemoveOwned(LandOverlay);
    model=player->GetModel();
    if (HasOverlay(*player,AcroLandOverlay) || HasLandingModel(model,"G2NR_SPRINT_ALAND"))
        RemoveOwned(AcroLandOverlay);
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
bool OwnMotionActive(zCModel* model,bool brakeOnly) {
    if (!model) return false;
    constexpr std::array<const char*,8> names={"T_RUNL_2_RUN","T_RUNR_2_RUN",
        "T_MAGRUNL_2_MAGRUN","T_MAGRUNR_2_MAGRUN","S_RUNL","S_MAGRUNL",
        "T_RUN_2_RUNL","T_MAGRUN_2_MAGRUNL"};
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* p=model->modelProtoList[i];
        if (!OwnPrototype(p)) continue;
        for (std::size_t n=0;n<(brakeOnly?4u:names.size());++n) {
            const auto* ani=ProtoAni(p,names[n]);
            if (ani && model->IsAniActive(const_cast<zCModelAni*>(ani))) return true;
        }
    }
    return false;
}
bool BrakingActive(zCModel* model) { return OwnMotionActive(model,true); }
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
    if (LandingActive(model) || OwnMotionActive(model,false) || WadeBusy(model) || WadeNativeBusy(model)) return;
    const auto variant=DetectLandingVariant(model);
    const bool normal=HasOverlay(*player,LandOverlay) && HasLandingModel(model,"G2NR_SPRINT_LAND");
    const bool acro=HasOverlay(*player,AcroLandOverlay) && HasLandingModel(model,"G2NR_SPRINT_ALAND");
    if ((variant==LandVariant::Normal && normal && !acro) ||
        (variant==LandVariant::Acrobatics && acro && !normal)) { lastLandSignature=signature; return; }
    if (normal || acro || HasOverlay(*player,LandOverlay) || HasOverlay(*player,AcroLandOverlay)) RemoveLanding();
    if (variant==LandVariant::None) { lastLandSignature=LandSignature(player->GetModel()); return; }
    const char* mds=variant==LandVariant::Normal?LandOverlay:AcroLandOverlay;
    const char* name=variant==LandVariant::Normal?"G2NR_SPRINT_LAND":"G2NR_SPRINT_ALAND";
    const bool applied=ApplyOwned(mds);
    if (!applied || !HasOverlay(*player,mds) || !HasLandingModel(player->GetModel(),name)) {
        RemoveLanding(); landOverlayFailed=true; Log("landing overlay unavailable; native landing retained");
    } else { lastLandSignature=LandSignature(player->GetModel()); Log(variant==LandVariant::Normal?"normal landing overlay applied":"acrobatic landing overlay applied"); }
}
// Only override existing native T_FALLDN_2_RUNL. ZModelProtoExtender
// takes a different (global array insertion) branch for new animation IDs;
// avoid that completely, and keep the already tested LAND overlay unchanged.
// A single mode-specific fall overlay is active at a time; the mode may
// change only on safe ground, never during a running landing or in flight.
void SyncFall(zCModel* model) {
    if (!player || !model || LandingActive(model) || OwnMotionActive(model,false) || WadeBusy(model) || WadeNativeBusy(model)) return;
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
    const bool applied=ApplyOwned(desired);
    model=player->GetModel();
    if (!applied || !HasOverlay(*player,desired) || !HasLandingModel(model,desiredName)) {
        RemoveFall();fallOverlayFailed=true;Log("fall overlay unavailable; native fallback");
    } else Log(mag?"native-ID fall overlay applied (magic)":"native-ID fall overlay applied (normal)");
}
bool Compatible(zCModel* model) { return !pinRejected && RootAllowed(model); }
bool ConflictingRunOverlay(zCModel* model) {
    if (!model) return true;
    // Leave another active run override (speed potion, injured gait or other sprint mod) alone.
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* proto=model->modelProtoList[i];
        if (!proto || OwnPrototype(proto) || LandingPrototype(proto)) continue;
        for (int j=0;j<proto->protoAnis.GetNumInList();++j) {
            const auto* ani=proto->protoAnis[j];
            if (ani && (Eq(ani->aniName,"S_RUNL") || Eq(ani->aniName,"T_RUN_2_RUNL")
                || Eq(ani->aniName,"T_RUNL_2_RUN") || Eq(ani->aniName,"T_RUNR_2_RUN") || Eq(ani->aniName,"S_MAGRUNL")
                || Eq(ani->aniName,"T_MAGRUN_2_MAGRUNL") || Eq(ani->aniName,"T_MAGRUNL_2_MAGRUN") || Eq(ani->aniName,"T_MAGRUNR_2_MAGRUN"))) return true;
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
// Dedicated forward-waterwalk overlay kept across the whole Y session.
// Applying/removing model overlays stops every ordinary animation channel,
// so never add/remove repeatedly at a water boundary or during an active
// water/land transition. All three names already exist in the native graph.
bool WadeModel(zCModel* model) { return HasLandingModel(model,WadeProto); }
bool WadeBusy(zCModel* model) {
    if (!model) return false;
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* proto=model->modelProtoList[i];
        if (!NamedPrototype(proto,WadeProto)) continue;
        for (auto* name : WadeNames) {
            const auto* ani=ProtoAni(proto,name);
            if (ani && model->IsAniActive(const_cast<zCModelAni*>(ani))) return true;
        }
    }
    return false;
}
bool WadeNativeBusy(zCModel* model) {
    if (!model) return false;
    for (const char* name : {"S_WALKWL","S_WALKWBL","S_WALKWR","S_WALKWBR",
        "T_WALK_2_WALKWL","T_WALKWL_2_WALK","T_WALKWR_2_WALK",
        "T_WALK_2_WALKWBL","T_WALKWBL_2_WALK","T_WALKWSTRAFEL","T_WALKWSTRAFER",
        "T_WALKWTURNL","T_WALKWTURNR","T_RUNL_2_WALKWL","T_WALKWL_2_RUNL",
        "T_WALKL_2_WALKWL","T_WALKWL_2_WALKL","T_SNEAKL_2_WALKWL","T_WALKWL_2_SNEAKL",
        "T_SWIMF_2_WALKWL","T_WALKWL_2_SWIMF","T_SWIMB_2_WALKWBL","T_WALKWBL_2_SWIMB"})
        if (ActiveByName(model,name)) return true;
    return false;
}
bool WadeBoundary(zCModel* model) {
    if (!player || !model || !Context() || player->GetInteractMob() || player->interactItem) return false;
    auto* ai=player->GetAnictrl();
    const int bs=player->GetBodyState(),body=bs & BS_ONLY_STATE;
    if (!ai || (bs & BS_MOD_ACTIVE) || body==BS_JUMP || body==BS_FALL
        || body==BS_SWIM || body==BS_DIVE || ai->GetActionMode()>=ANI_ACTION_SWIM
        || (ai->aboveFloor>50.0f && ai->GetActionMode()!=ANI_ACTION_WATERWALK)) return false;
    const int action=ai->GetActionMode();
    const bool neutralBody=body==(BS_STAND & BS_ONLY_STATE) || body==(BS_RUN & BS_ONLY_STATE)
        || body==(BS_SPRINT & BS_ONLY_STATE) || body==(BS_WALK & BS_ONLY_STATE)
        || body==(BS_SNEAK & BS_ONLY_STATE);
    const bool neutralAction=action==ANI_ACTION_STAND || action==ANI_ACTION_WALK
        || action==ANI_ACTION_SNEAK || action==ANI_ACTION_RUN || action==ANI_ACTION_WATERWALK;
    if (!neutralBody || !neutralAction) return false;
    return !LandingActive(model) && !OwnMotionActive(model,false) && !WadeBusy(model) && !WadeNativeBusy(model);
}
bool DetectWadeVariantUncached(zCModel* model) {
    if (!Compatible(model)) return false;
    auto* base=model->modelProtoList[0];
    struct Expected { const char* name;const char* next;int frames;float fps; };
    for (const auto& clip : {Expected{"S_WALKWL","S_WALKWL",15,10.f},
            Expected{"T_WALK_2_WALKWL","S_WALKWL",13,25.f},
            Expected{"T_WALKWL_2_WALK","S_WALK",11,24.f}}) {
        const auto* a=ProtoAni(base,clip.name);
        if (!a || a->aniType!=zMDL_ANI_TYPE_NORMAL || a->numFrames!=clip.frames
            || std::fabs(a->fpsRate-clip.fps)>.01f || !Eq(a->nextAniName,clip.next)) return false;
    }
    for (int i=1;i<model->modelProtoList.GetNumInList();++i) {
        auto* p=model->modelProtoList[i];
        if (!p || NamedPrototype(p,WadeProto)) continue;
        for (auto* name : WadeNames) if (ProtoAni(p,name)) return false;
    }
    return true;
}
bool DetectWadeVariant(zCModel* model) {
    if (!model) return false;
    const auto sig=LandSignature(model);
    if (sig!=lastWadeSignature) {
        lastWadeAllowed=DetectWadeVariantUncached(model);
        lastWadeSignature=sig;
    }
    return lastWadeAllowed;
}
void RemoveWade() {
    lastWadeSignature=0;lastWadeAllowed=false;
    if (!player || !player->GetHomeWorld()) return;
    if (HasOverlay(*player,WadeOverlay) || WadeModel(player->GetModel())) {
        if (RemoveOwned(WadeOverlay)) Log("wade overlay removed");
    }
}
void SyncWade() {
    if (!player || !player->GetHomeWorld() || !Context()) return;
    auto* model=player->GetModel();
    const bool present=HasOverlay(*player,WadeOverlay) || WadeModel(model);
    if (!state.enabled && !present) return;
    const int mode=player->GetWeaponMode();
    const bool desired=state.enabled && !wadeOverlayFailed && DetectWadeVariant(model);
    const bool canApply=(mode==NPC_WEAPON_NONE || mode==NPC_WEAPON_MAG)
        && (mode!=NPC_WEAPON_NONE || (!player->GetLeftHand() && !player->GetRightHand()));
    if (present) {
        // Do not change overlays while a wade/swim/landing animation is active.
        // If a later potion wins model lookup, leave it alone until neutral.
        if (!desired && WadeBoundary(model)) RemoveWade();
        return;
    }
    if (!desired || !canApply || !WadeBoundary(model)) return;
    const bool applied=ApplyOwned(WadeOverlay);
    if (!applied || !HasOverlay(*player,WadeOverlay) || !WadeModel(player->GetModel())) {
        wadeOverlayFailed=true;RemoveWade();Log("wade overlay unavailable; native fallback");
    } else Log("wade overlay applied");
}
void Remove() {
    // Never dereference a remembered hero or model after a world transition.
    // Only the exact overlay we own is removed. Native NPC method maintains ani controller IDs.
    if (!player || !player->GetHomeWorld()) return;
    RemoveLanding();
    if (OwnOverlay(*player) || ModelHasOwn(player->GetModel())) {
        if (RemoveOwned(Overlay)) Log("overlay removed");
    }
}
void RemoveWhenGrounded(const char* reason) {
    if (!player) return;
    auto* model=player->GetModel();
    if (LandingActive(model) || BrakingActive(model) || WadeBusy(model) || WadeNativeBusy(model)) return;
    const auto* ai=player->GetAnictrl();
    const int body=player->GetBodyState() & BS_ONLY_STATE;
    if (ai && (body==BS_JUMP || body==BS_FALL ||
        (ai->aboveFloor>50.0f && body!=BS_SWIM && body!=BS_DIVE))) return;
    if (OwnOverlay(*player) || ModelHasOwn(player->GetModel())) {
        char msg[160]{};
        std::snprintf(msg,sizeof(msg),"suspend land: %s body=%d mode=%d action=%d",reason,body,
            player->GetWeaponMode(),ai?ai->GetActionMode():-1);
        Log(msg);
    }
    Remove();
}
void Reset() {
    previousLanding=false; previousLandingBody=-1; previousBraking=false;
    RemoveWade(); Remove(); state.reset(); knownHero=nullptr; knownWorld=nullptr; loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false; wadeOverlayFailed=false;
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
    const bool braking=BrakingActive(model);
    if (braking!=previousBraking) Log(braking?"braking active":"braking ended");
    previousBraking=braking;
}


/* ZenGin's zCModelNodeInst::CalcBlending (0x57F720) blends quaternion
   weights but not per-node translation. The flat-jump trace shows a
   16.7–24.3 cm discontinuity in BIP01 PELVIS when S_JUMP/J1 starts
   before the take-off channel has faded. Blend only that local translation
   from the same live per-node weights. Never edit root travel, physics,
   prototype samples, other NPCs, or medium/damaging falls. */
zCModel* flatBlendModel=nullptr;
ULONGLONG flatBlendUntil=0;
unsigned flatBlendCount=0;
zCModel* flatPreviousModel=nullptr;
zVEC3 flatPreviousPos;
ULONGLONG flatPreviousAt=0;
bool TakeoffName(const zSTRING& n) {
    return Eq(n,"T_RUNL_2_JUMP")||Eq(n,"T_RUNR_2_JUMP")||
           Eq(n,"T_MAGRUNL_2_JUMP")||Eq(n,"T_MAGRUNR_2_JUMP");
}
bool OrdinaryLandingName(const zSTRING& n) {
    return Eq(n,"T_JUMP_2_RUNL")||Eq(n,"T_JUMP_2_MAGRUNL");
}
bool PelvisSample(zCModelAniActive* active,zVEC3& result,bool lerp) {
    if (!active||!active->protoAni) return false;
    const auto* ani=active->protoAni;
    const int frames=ani->numFrames, nodes=ani->numNodes;
    if (frames<1||frames>512||nodes<1||nodes>34||!ani->aniSampleMatrix||
        ani->nodeIndexList.GetNumInList()<nodes||
        !std::isfinite(active->actFrame)||!std::isfinite(ani->samplePosRangeMin)||
        !std::isfinite(ani->samplePosScaler)||ani->samplePosScaler<0.f) return false;
    int index=-1;
    for (int j=0;j<nodes;++j) if (ani->nodeIndexList[j]==1) {index=j;break;}
    if (index<0) return false;
    const float frame=std::fmin(std::fmax(active->actFrame,0.f),float(frames-1));
    const int lo=static_cast<int>(frame), hi=lo+1<frames?lo+1:lo;
    const float f=lerp?frame-float(lo):0.f;
    const auto& a=ani->aniSampleMatrix[lo*nodes+index];
    const auto& b=ani->aniSampleMatrix[hi*nodes+index];
    for (int j=0;j<3;++j) {
        result[j]=(float(a.position[j])+(float(b.position[j])-float(a.position[j]))*f)*
                  ani->samplePosScaler+ani->samplePosRangeMin;
        if (!std::isfinite(result[j])||std::fabs(result[j])>120.f) return false;
    }
    return true;
}
void __fastcall BlendPelvis(zCModelNodeInst*,void*,zCModel*);
auto PelvisBlendHook=Union::CreateHook(SIGNATURE_OF(&zCModelNodeInst::CalcBlending),
    &BlendPelvis,Union::HookType::Hook_Detours);
void __fastcall BlendPelvis(zCModelNodeInst* node,void* edx,zCModel* model) {
    PelvisBlendHook(node,edx,model);
    if (!node||!model||!state.enabled||state.saving||changingWorld||shuttingDown||
        !player||model!=player->GetModel()||model->nodeList.GetNumInList()!=34||
        model->nodeList[1]!=node||!Compatible(model)||!ModelHasOwn(model)||
        !HasLandingModel(model,"G2NR_SPRINT_LAND")) return;
    auto* ai=player->GetAnictrl();
    if (!ai||ai->waterLevel!=0||(player->GetBodyState()&BS_MOD_ACTIVE)) return;
    const int count=node->numNodeAnis;
    if (count<1||count>6) return;
    const ULONGLONG now=GetTickCount64();
    const auto native=node->trafo.GetTranslation();
    const bool previousValid=flatPreviousModel==model&&now-flatPreviousAt<150;
    const auto previous=previousValid?flatPreviousPos:native;
    // Keep a previous displayed local position even in the final single
    // take-off channel, so the very first blend starts at the real pose.
    flatPreviousModel=model; flatPreviousPos=native; flatPreviousAt=now;
    bool takeoff=false,hold=false,landing=false,lateTakeoff=false;
    for (int i=0;i<count;++i) {
        const auto* active=node->nodeAniList[i].modelAni;
        if (!active||!active->protoAni) return;
        const auto* ani=active->protoAni;
        const auto& n=ani->aniName;
        if (TakeoffName(n)&&ani->numFrames==21&&std::fabs(ani->fpsRate-25.f)<0.01f) {
            takeoff=true; lateTakeoff=lateTakeoff||active->actFrame>=18.f;
        } else if (Eq(n,"S_JUMP")&&ani->numFrames==1) hold=true;
        else if (OrdinaryLandingName(n)&&ani->numFrames==41&&std::fabs(ani->fpsRate-50.f)<0.01f) landing=true;
        else {flatBlendModel=nullptr; flatBlendUntil=0; return;}
    }
    // Both feet approach the floor during the last few frames only on a
    // flat running jump. In the slope captures the hold begins high above ground.
    if (takeoff&&(lateTakeoff||hold||landing)&&ai->aboveFloor>=-15.f&&ai->aboveFloor<=12.f) {
        flatBlendModel=model; flatBlendUntil=now+1200;
    }
    if (flatBlendModel!=model||now>flatBlendUntil||!(lateTakeoff||hold||landing)) return;
    zVEC3 total(0.f);
    float sum=0.f;
    for (int i=0;i<count;++i) {
        const auto& entry=node->nodeAniList[i];
        if (!std::isfinite(entry.weight)||entry.weight<0.f||entry.weight>1.01f) return;
        zVEC3 v;
        // Interpolate position samples even when ZenGin selects a discrete
        // master translation. The timer, frame counts and rotations are unchanged.
        if (!PelvisSample(entry.modelAni,v,true)) return;
        // The 0.4.10 trace shows the sole still ~20 cm above the floor
        // at the final take-off pose, then the visible pelvis descends
        // ~20 cm only after the floor contact. Distribute part of that
        // descent across the last 2.5 authored frames of the same flat
        // take-off. Keep the root/actor/collision trajectory native.
        // Fade this offset out with the actual take-off channel weight;
        // never apply it to S_JUMP, J1 or the medium-fall graph.
        const auto* active=entry.modelAni;
        if (TakeoffName(active->protoAni->aniName) && lateTakeoff) {
            const float p=std::fmin(1.f,std::fmax(0.f,(active->actFrame-18.5f)/2.5f));
            const float ease=p*p*(3.f-2.f*p);
            v[1]-=10.f*ease;
        }
        for (int k=0;k<3;++k) total[k]+=v[k]*entry.weight;
        sum+=entry.weight;
    }
    if (!std::isfinite(sum)||sum<0.001f) return;
    zVEC3 blended;
    float correction2=0.f, step2=0.f;
    for (int k=0;k<3;++k) {
        blended[k]=total[k]/sum;
        const float d=blended[k]-native[k], step=blended[k]-previous[k];
        correction2+=d*d; step2+=step*step;
    }
    // The old per-frame nearest-sample check rejected legitimate master
    // changes mid-fade (visible as missing pb samples in the trace).
    // Only operate on the verified 21/1/41-frame graph above, bound the
    // maximum correction, and rate-limit against the preceding rendered pose.
    if (!std::isfinite(correction2)||!std::isfinite(step2)||correction2>35.f*35.f) return;
    const float dt=ztimer&&std::isfinite(ztimer->frameTimeFloatSecs)?
        std::fmin(0.05f,std::fmax(0.002f,ztimer->frameTimeFloatSecs)):0.01f;
    const float maxStep=std::fmin(6.f,240.f*dt);
    if (previousValid&&step2>maxStep*maxStep) {
        const float f=maxStep/std::sqrt(step2);
        for (int k=0;k<3;++k) blended[k]=previous[k]+(blended[k]-previous[k])*f;
    }
    node->trafo.SetTranslation(blended);
    flatPreviousPos=blended;
    ++flatBlendCount;
}

/* Read-only diagnostics: capture animation phases and root/foot positions once
   per render, then flush as one bounded record after landing. No per-frame IO. */
std::array<char, 196608> jumpTraceBuffer{};
std::size_t jumpTraceUsed=0;
ULONGLONG jumpTraceStart=0, jumpTraceLastActive=0;
zCModel* jumpTraceModel=nullptr;
unsigned jumpTraceFrames=0;
template<class... Args> void TraceAppend(const char* fmt, Args... args) {
    if (jumpTraceUsed>=jumpTraceBuffer.size()-1) return;
    const auto remain=jumpTraceBuffer.size()-jumpTraceUsed;
    const int n=std::snprintf(jumpTraceBuffer.data()+jumpTraceUsed,remain,fmt,args...);
    if (n>0) jumpTraceUsed+=static_cast<std::size_t>(n)<remain?static_cast<std::size_t>(n):remain-1;
}
void FlushJumpTrace() {
    if (jumpTraceUsed) Log(jumpTraceBuffer.data());
    jumpTraceUsed=0; jumpTraceBuffer[0]=0; jumpTraceStart=0;
    jumpTraceLastActive=0; jumpTraceModel=nullptr; jumpTraceFrames=0;
}
void TraceJumpFrames() {
    if (!player || !state.enabled || state.saving || !Context()) { FlushJumpTrace(); return; }
    auto* model=player->GetModel();
    auto* ai=player->GetAnictrl();
    if (!model || !ai || !Compatible(model) || !ModelHasOwn(model) ||
        model->nodeList.GetNumInList()!=34) { FlushJumpTrace(); return; }
    if (jumpTraceModel && jumpTraceModel!=model) FlushJumpTrace();
    const int body=player->GetBodyState() & BS_ONLY_STATE;
    static constexpr const char* names[]={
        "S_RUNL","S_RUNR","S_MAGRUNL","S_MAGRUNR","T_RUNL_2_JUMP","T_RUNR_2_JUMP",
        "T_MAGRUNL_2_JUMP","T_MAGRUNR_2_JUMP","T_STAND_2_JUMP","S_JUMP",
        "T_JUMP_2_STAND","T_JUMP_2_RUNL","T_JUMP_2_MAGRUNL","S_FALLDN",
        "T_JUMP_2_FALLDN","T_FALLDN_2_STAND","T_FALLDN_2_RUNL",
        "T_RUN_2_RUNL","T_MAGRUN_2_MAGRUNL","T_RUNL_2_RUN","T_MAGRUNL_2_MAGRUN"
    };
    const bool active=body==BS_JUMP||body==BS_FALL||LandingActive(model);
    const ULONGLONG now=GetTickCount64();
    if (!jumpTraceStart) {
        if (!active) return;
        jumpTraceStart=now; jumpTraceModel=model;
        TraceAppend("JUMPTRACE START\n");
    }
    if (active) jumpTraceLastActive=now;
    if (jumpTraceFrames>=500 || (!active && now-jumpTraceLastActive>450)) {
        TraceAppend("JUMPTRACE END\n"); FlushJumpTrace(); return;
    }
    const auto pos=player->GetPositionWorld();
    TraceAppend("JT %llu body=%d floor=%.2f feet=%.2f pos=%.2f,%.2f,%.2f vel=%.2f,%.2f,%.2f root=%.2f,%.2f,%.2f delta=%.2f,%.2f,%.2f fly=%d smooth=%d pb=%u",
        static_cast<unsigned long long>(now-jumpTraceStart),body,ai->aboveFloor,ai->feetY,
        pos[0],pos[1],pos[2],ai->velocity[0],ai->velocity[1],ai->velocity[2],
        model->rootPosLocal[0],model->rootPosLocal[1],model->rootPosLocal[2],
        model->vobTrans[0],model->vobTrans[1],model->vobTrans[2],
        static_cast<int>(model->isFlying),model->m_bSmoothRootNode,flatBlendCount);
    for (const char* name:names) {
        const int id=model->GetAniIDFromAniName(zSTRING(name));
        if (id<0) continue;
        auto* ani=model->GetAniFromAniID(id);
        if (!ani || !Eq(ani->aniName,name)) continue;
        const auto* a=model->GetActiveAni(ani);
        if (!a || a->protoAni!=ani) continue;
        TraceAppend(" %s:%.2f/%d,w%.2f,f%d,t%d",name,a->actFrame,ani->numFrames,a->transWeight,a->isFadingOut,static_cast<int>(ani->aniType));
    }
    for (int j:{1,6,11,18,28,32}) {
        auto* node=model->nodeList[j];
        if (!node) continue;
        const auto v=model->GetNodePositionWorld(node);
        TraceAppend(" n%d=%.2f,%.2f,%.2f",j,v[0]-pos[0],v[1]-pos[1],v[2]-pos[2]);
    }
    TraceAppend("\n"); ++jumpTraceFrames;
}

void Tick() {
    if (shuttingDown || changingWorld || !ogame || !player || !player->GetHomeWorld()) return;
    if (knownHero!=player || knownWorld!=player->GetHomeWorld()) {
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false; wadeOverlayFailed=false;
        previousLanding=false; previousLandingBody=-1; previousBraking=false;
        RemoveWade(); Remove();
    }
    TraceLanding();
    TraceJumpFrames();
    const bool down=(GetAsyncKeyState('Y') & 0x8000)!=0 || (zinput && zinput->KeyPressed(KEY_Y));
    state.release(down);
    if (!Context()) return; // do not churn overlays because of focus, pause, dialogue or an inventory
    SyncWade();
    auto* model=player->GetModel();
    if (!state.enabled || state.saving) { RemoveWhenGrounded("disabled"); return; }
    if (!MovementSafe()) {
        auto* ai=player->GetAnictrl();
        const int mode=player->GetWeaponMode();
        // Keep loaded while the hero casts, jumps, interacts or temporarily
        // changes gait; only suspend for other weapon modes / actual water.
        const bool incompatibleWeapon=(mode!=NPC_WEAPON_NONE && mode!=NPC_WEAPON_MAG)
            || (mode==NPC_WEAPON_NONE && (player->GetLeftHand() || player->GetRightHand()));
        if (incompatibleWeapon || (ai && ai->GetActionMode()>=ANI_ACTION_WATERWALK)) RemoveWhenGrounded(incompatibleWeapon?"weapon":"water");
        return;
    }
    if (!Compatible(model)) {
        RemoveWhenGrounded("unsupported");
        if (!loggedUnsupported) { Log("unsupported model hierarchy; sprint suspended"); loggedUnsupported=true; }
        return;
    }
    if (ConflictingRunOverlay(model)) { RemoveWhenGrounded("conflicting animation overlay"); return; }
    if (OwnOverlay(*player) && ModelHasOwn(model)) { SyncLanding(model); SyncFall(player->GetModel()); return; }
    RemoveLanding();
    if (OwnOverlay(*player)) RemoveOwned(Overlay);
    const bool applied=ApplyOwned(Overlay);
    if (!applied || !OwnOverlay(*player) || !ModelHasOwn(player->GetModel())) {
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
        state.reset(); knownHero=player; knownWorld=player->GetHomeWorld(); loggedUnsupported=false; landOverlayFailed=false; fallOverlayFailed=false; wadeOverlayFailed=false;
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
        || !Compatible(model) || WadeModel(model) || HasOverlay(*player,WadeOverlay) || !ForwardHeld()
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
    state.saving=true; RemoveWade(); Remove(); SaveHook(game,edx,slot,globals); state.saving=false;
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
