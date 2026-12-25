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
// Draw the stock dialog texture in its own non-interactive view, then draw
// the lyrics using the full-screen path proven in the R6.2 in-game test.
// Do not depend on the visibility, geometry, font, or flags of an inactive
// native conversation view.
zCView* captionView=nullptr;
zCView* frameView=nullptr;
bool triedTexture=false;
bool logged=false;
void TraceFrame(bool hasTexture,int width,int height) {
  if(logged)return;logged=true;
  char path[MAX_PATH]={};
  DWORD size=GetModuleFileNameA(nullptr,path,MAX_PATH);
  if(!size||size>=MAX_PATH)return;
  auto* last=std::strrchr(path,'\\');
  if(!last||last-path+1+sizeof("G2NRKarinSubtitles.log")>=MAX_PATH)return;
  std::strcpy(last+1,"G2NRKarinSubtitles.log");
  HANDLE h=CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(h==INVALID_HANDLE_VALUE)return;
  std::string log="R6.4: live song cue reached; embedded captions loaded; native frame=";
  log+=(hasTexture?"yes":"no");
  log+="; screen="+std::to_string(width)+"x"+std::to_string(height)+"\r\n";
  DWORD written=0;WriteFile(h,log.data(),static_cast<DWORD>(log.size()),&written,nullptr);CloseHandle(h);
}
void DrawLine(zCView& view,const std::string& s,int y,zCOLOR color) {
  if(s.empty())return;
  zSTRING str(s.c_str());
  int w=view.GetFont()->GetFontX(str);
  if(w<=0||w>screen->psizex-16)return;
  int x=(screen->psizex-w)/2;
  view.CreateText(view.anx(x),view.any(y),str,0,color,FALSE,TRUE);
}
void Draw(oCGame* game) {
  if(game!=ogame||!player||!screen||!zrenderer||!parser||game->inLoadSaveGame||
     game->loadNextLevel||game->IsOnPause()||zCMenu::GetActive()||
     !game->GetShowPlayerStatus()||
     !parser->GetSymbol("KARIN_CONCERT_61")||!parser->GetSymbol("PLAY_LUTE_KARIN_CHECK")||
     screen->psizex<480||screen->psizey<360) return;
  const int ms=SongTime();if(ms<0 || !ReadCues()) return;
  const auto* cue=At(ms);if(!cue)return;
  auto* gameText=game->GetTextView();
  auto* font=gameText?gameText->GetFont():nullptr;
  if(!font)font=screen->GetFont();if(!font)return;
  const int sw=screen->psizex,sh=screen->psizey;
  const int fh=font->GetFontY();if(fh<=0||fh>sh/6)return;
  const int line=fh+4;
  const int maxText=(std::max)(font->GetFontX(zSTRING(cue->first.c_str())),font->GetFontX(zSTRING(cue->second.c_str())));
  const int w=(std::min)(sw-24,(std::max)(600,maxText+56));
  const int h=(std::min)(sh-30,(std::max)(fh*6+fh/4,line*3+30));
  const int x=(sw-w)/2,y=20;
  if(!frameView)frameView=new zCView(0,0,8192,8192);
  auto& frame=*frameView;
  auto* native=game->array_view[oCGame::GAME_VIEW_CONVERSATION];
  if(native&&native->backTex&&native->backTex!=frame.backTex)
    frame.InsertBack(native->backTex);
  if(!frame.backTex&&!triedTexture) {
    triedTexture=true;frame.InsertBack(zSTRING("DLG_CONVERSATION.TGA"));
  }
  if(frame.backTex) {
    frame.pposx=x;frame.pposy=y;frame.psizex=w;frame.psizey=h;
    frame.vposx=screen->anx(x);frame.vposy=screen->any(y);
    frame.vsizex=screen->anx(w);frame.vsizey=screen->any(h);
    frame.color.dword=0xffffffffu;frame.alpha=255;
    frame.alphafunc=zRND_ALPHA_FUNC_BLEND;frame.m_bFillZ=0;
    frame.fxOpen=zCView::VIEW_FX_NONE;frame.fxClose=zCView::VIEW_FX_NONE;
    frame.isOpen=TRUE;frame.isClosed=FALSE;frame.continueOpen=FALSE;frame.continueClose=FALSE;
    frame.DrawItems();
  }
  if(!captionView)captionView=new zCView(0,0,8192,8192);
  auto& view=*captionView;
  view.pposx=0;view.pposy=0;view.psizex=sw;view.psizey=sh;
  view.SetFont(font);view.ClrPrintwin();
  zCOLOR white,title;white.dword=0xffffffffu;title.dword=0xffe6c982u;
  const int lines=cue->second.empty()?2:3;
  const int top=y+(h-lines*line)/2;
  DrawLine(view,"\xCA\xE0\xF0\xE8\xED",top,title);
  DrawLine(view,cue->first,top+line,white);
  DrawLine(view,cue->second,top+line*2,white);
  view.DrawItems();view.ClrPrintwin();
  TraceFrame(frame.backTex!=nullptr,sw,sh);
}
void __fastcall DrawHooked(oCGame*,void*);
auto DrawHook=Union::CreateHook(SIGNATURE_OF(&oCGame::UpdatePlayerStatus),&DrawHooked,Union::HookType::Hook_Detours);
void __fastcall DrawHooked(oCGame* game,void* edx) {
  DrawHook(game,edx);
  Draw(game);
}
}
}
