#pragma once
#include <windows.h>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include <sstream>

namespace GOTHIC_NAMESPACE {
namespace {
// Archolos 2.0.1 uses KmLib's BASS music channel, rather than AI_Output
// for Karin. Read the actual music position. Never alter the sound,
// enqueue speech messages, or touch the NPC's state/routine.
constexpr double TrackSeconds = 169.090958;
constexpr DWORD KmTimestamp = 0x6B2474DB;
constexpr DWORD KmImageSize = 0x21000;
constexpr DWORD CurrentStreamRva = 0x19B90;
using GetLength = uint64_t(WINAPI*)(DWORD,DWORD);
using GetPosition = uint64_t(WINAPI*)(DWORD,DWORD);
using ToSeconds = double(WINAPI*)(DWORD,uint64_t);
using IsActive = DWORD(WINAPI*)(DWORD);
using GetAttribute = BOOL(WINAPI*)(DWORD,DWORD,float*);
HMODULE km = nullptr, bass = nullptr;
const DWORD* stream = nullptr;
GetLength getLength = nullptr; GetPosition getPosition = nullptr;
ToSeconds toSeconds = nullptr; IsActive isActive = nullptr;
GetAttribute getAttribute = nullptr;

bool BindMusic() {
  auto k=GetModuleHandleA("KmLib.dll"), b=GetModuleHandleA("bass.dll");
  if (!k || !b) return false;
  if (k==km && b==bass) return stream && getLength && getPosition && toSeconds && isActive && getAttribute;
  km=k; bass=b; stream=nullptr;
  const auto* base=reinterpret_cast<const unsigned char*>(k);
  const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<64 || dos->e_lfanew>4096) return false;
  const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
  if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
     nt->FileHeader.TimeDateStamp!=KmTimestamp || nt->OptionalHeader.SizeOfImage!=KmImageSize) return false;
  // Validate both exact native stores of the BASS handle, including their
  // relocated operands. No hardcoded absolute address or write to KmLib.
  const DWORD expected=static_cast<DWORD>(reinterpret_cast<uintptr_t>(base+CurrentStreamRva));
  DWORD a=0,c=0; std::memcpy(&a,base+0x3f22,4);std::memcpy(&c,base+0x3ba3,4);
  if(base[0x3f21]!=0xa3 || base[0x3ba2]!=0xa3 || a!=expected || c!=expected ||
     base[0x3f1b]!=0xff || base[0x3f1c]!=0x15 || base[0x3b98]!=0xff || base[0x3b99]!=0x15) return false;
  getLength=reinterpret_cast<GetLength>(GetProcAddress(b,"BASS_ChannelGetLength"));
  getPosition=reinterpret_cast<GetPosition>(GetProcAddress(b,"BASS_ChannelGetPosition"));
  toSeconds=reinterpret_cast<ToSeconds>(GetProcAddress(b,"BASS_ChannelBytes2Seconds"));
  isActive=reinterpret_cast<IsActive>(GetProcAddress(b,"BASS_ChannelIsActive"));
  getAttribute=reinterpret_cast<GetAttribute>(GetProcAddress(b,"BASS_ChannelGetAttribute"));
  stream=reinterpret_cast<const DWORD*>(base+CurrentStreamRva);
  return getLength && getPosition && toSeconds && isActive && getAttribute;
}
int SongTime() {
  if(!BindMusic()) return -1;
  const DWORD ch=*stream;
  if(!ch || isActive(ch)!=1) return -1; // BASS_ACTIVE_PLAYING
  const auto len=getLength(ch,0);
  if(len==UINT64_MAX) return -1;
  const double seconds=toSeconds(ch,len);
  // 61.OGA is the only resource of this decoded duration in the supplied
  // Archolos KM_Music archive. Fail closed on any other music theme.
  if(!std::isfinite(seconds) || std::abs(seconds-TrackSeconds)>0.08) return -1;
  float volume=0.f;
  if(!getAttribute(ch,2,&volume) || !std::isfinite(volume) || volume<.012f) return -1;
  const auto pos=getPosition(ch,0);
  if(pos==UINT64_MAX || pos>len || ch!=*stream) return -1;
  const auto time=toSeconds(ch,pos);
  if(!std::isfinite(time) || time<0 || time>TrackSeconds+.08) return -1;
  return static_cast<int>(time*1000.0);
}
struct Cue { int start=0,end=0; std::string first,second; };
std::vector<Cue> cues; bool tried=false;
struct CaptionResource { char text[4096]; char end[16]; };
static volatile CaptionResource captionResource={"G2NR_KARIN_UNPATCHED_SLOT_012_v1","G2NR_SLOT_END"};
static_assert(sizeof(CaptionResource)==4112,"caption resource layout changed");
bool Number(const std::string& str,int& value) {
  if(str.empty() || str.size()>6 || str.find_first_not_of("0123456789")!=std::string::npos) return false;
  value=std::atoi(str.c_str());return true;
}
bool ReadCues() {
  if(tried) return !cues.empty();
  tried=true;
  // Embedded, fixed-size CP1251 caption resource, filled by the offline release packer.
  // Never ask Gothic's current-directory-sensitive VFILE subsystem to open it.
  std::string raw;
  raw.reserve(sizeof(captionResource.text));
  bool terminated=false;
  for(size_t i=0;i<sizeof(captionResource.text);++i) {
    char c=captionResource.text[i];
    if(!c) {terminated=true;break;}
    raw.push_back(c);
  }
  if(!terminated || raw.size()<12) return false;
  std::istringstream input(raw);std::string row;
  if(!std::getline(input,row) || row!="G2NRKARIN1") return false;
  std::vector<Cue> pending;
  int previousEnd=0;
  while(std::getline(input,row)) {
    if(row.empty())continue;
    auto a=row.find('\t'),b=row.find('\t',a==std::string::npos?0:a+1);
    if(a==std::string::npos||b==std::string::npos) return false;
    Cue c;
    if(!Number(row.substr(0,a),c.start)||!Number(row.substr(a+1,b-a-1),c.end) ||
       c.start<previousEnd||c.end<=c.start||c.end>169091) return false;
    auto text=row.substr(b+1);auto div=text.find('|');
    c.first=text.substr(0,div);
    if(div!=std::string::npos)c.second=text.substr(div+1);
    if(c.first.empty()||c.first.size()>105||c.second.size()>105||c.second.find('|')!=std::string::npos) return false;
    previousEnd=c.end;pending.push_back(c);
    if(pending.size()>128)return false;
  }
  cues.swap(pending);return !cues.empty();
}
const Cue* At(int ms) {
  for(const auto& cue:cues) {
    if(ms<cue.start)return nullptr;
    if(ms<cue.end)return &cue;
  }
  return nullptr;
}
// Use the very same frame and native text formatting as ordinary in-game
// dialogue. A separate view keeps the NPC's own message queue, UI and focus
// completely independent. DrawItems is invoked only during a live lyric.
zCView* captionView=nullptr;
const Cue* drawnCue=nullptr;
zCFont* drawnFont=nullptr;
int drawnW=0,drawnH=0;
DWORD drawnColor=0;
void Draw(oCGame* game) {
  if(game!=ogame||!player||!screen||!zrenderer||!parser||game->inLoadSaveGame||
     game->loadNextLevel||game->IsOnPause()||zCMenu::GetActive()||
     !game->GetShowPlayerStatus()||
     !parser->GetSymbol("KARIN_CONCERT_61")||!parser->GetSymbol("PLAY_LUTE_KARIN_CHECK")||
     screen->psizex<480||screen->psizey<360) return;
  const int ms=SongTime();if(ms<0 || !ReadCues()) return;
  const auto* cue=At(ms);if(!cue)return;
  auto* style=game->array_view[oCGame::GAME_VIEW_CONVERSATION];
  if(!style||!style->backTex||!style->GetFont())return;
  // Yield to normal dialogue; do not overwrite or open the actual game view.
  if(game->array_view_visible[oCGame::GAME_VIEW_CONVERSATION]||
     game->array_view_visible[oCGame::GAME_VIEW_CHOICE])return;
  const int x=style->pposx,y=style->pposy,w=style->psizex,h=style->psizey;
  if(x<0||y<0||w<100||h<30||x+w>screen->psizex||y+h>screen->psizey)return;
  if(!captionView)captionView=new zCView(0,0,8192,8192);
  auto& v=*captionView;
  if(v.backTex!=style->backTex)v.InsertBack(style->backTex);
  v.vposx=style->vposx;v.vposy=style->vposy;
  v.vsizex=style->vsizex;v.vsizey=style->vsizey;
  v.pposx=x;v.pposy=y;v.psizex=w;v.psizey=h;
  v.color=style->color;v.alpha=style->alpha;v.alphafunc=style->alphafunc;
  v.m_bFillZ=0;v.fxOpen=zCView::VIEW_FX_NONE;v.fxClose=zCView::VIEW_FX_NONE;
  v.isOpen=TRUE;v.isClosed=FALSE;v.continueOpen=FALSE;v.continueClose=FALSE;
  auto* font=style->GetFont();
  zCOLOR speechColor=NPC_COLOR_TALK_NPC;
  if(drawnCue!=cue||drawnFont!=font||drawnW!=w||drawnH!=h||drawnColor!=speechColor.dword) {
    v.ClrPrintwin();v.SetFont(font);v.SetFontColor(style->fontColor);
    v.DefPrintwin(50,50,8142,8142);
    // Name is CP1251, like the embedded subtitle text.
    zSTRING name("\\xCA\\xE0\\xF0\\xE8\\xED");
    std::string joined=cue->first;
    if(!cue->second.empty())joined+="\\n"+cue->second;
    zSTRING lyrics(joined.c_str());
    v.PrintMessageCXY(name,lyrics,0.0f,speechColor);
    drawnCue=cue;drawnFont=font;drawnW=w;drawnH=h;drawnColor=speechColor.dword;
  }
  v.DrawItems();
}
void __fastcall DrawHooked(oCGame*,void*);
auto DrawHook=Union::CreateHook(SIGNATURE_OF(&oCGame::UpdatePlayerStatus),&DrawHooked,Union::HookType::Hook_Detours);
void __fastcall DrawHooked(oCGame* game,void* edx) {
  DrawHook(game,edx);
  Draw(game);
}
}
}
