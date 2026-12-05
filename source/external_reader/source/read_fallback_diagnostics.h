#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace external { namespace readfallback {
enum class Site : unsigned {
 Unattributed,Information,Camera,DisplayGate,RenderHandoff,RenderCompletion,Hud,Minimap,Watch,
 Construction,Pointer,CommandCursor,Hotkeys,AirPath,Selection,Calculation,Planner,Cooperative,CommandQueue,BridgeSnapshot,
 SettingsSync,ModeStatus,CommandResult,ChildDisplay,FormationDisplay,SpecialDisplay,AirportDisplay,SuperweaponPanel,
 GameWindow,BridgeDiagnostics,OverlayHotkey,ShiftClick,WatchPin,WatchNavigate,StatusProbe,Count
};
enum class Cause : unsigned {NoWorldScope,PageCacheFallback,LargeUncachedRead,ExplicitLive,HostVisualCapture,PageFill,Prefetch,Count};
enum class Event : unsigned {Other,ControlTick,RuntimeNotify,Paint,InputPoll,WindowHotkey,UiCommand,RenderReady,Count};
struct Counts {
 uint64_t calls=0,bytes=0,failures=0;
 void add(size_t requested,bool ok) noexcept {++calls;bytes+=requested;failures+=!ok;}
};
using Totals=std::array<std::array<Counts,unsigned(Cause::Count)>,unsigned(Site::Count)>;
inline const wchar_t* name(Site site){
 constexpr const wchar_t* sites[]={L"unattributed",L"information",L"camera",L"display-gate",L"render-handoff",
  L"render-completion",L"hud",L"minimap",L"watch-lifetime",L"construction",L"pointer",L"command-cursor",
  L"hotkeys",L"air-path",L"selection",L"calculation",L"planner",L"cooperative",L"command-queue",L"bridge-snapshot",
  L"settings-sync",L"mode-status",L"command-result",L"child-display",L"formation-display",L"special-display",
  L"airport-display",L"superweapon-panel",L"game-window",L"bridge-diagnostics",L"overlay-hotkey",L"shift-click",
  L"watch-pin",L"watch-navigate",L"status-probe"};
 static_assert(sizeof sites/sizeof sites[0]==unsigned(Site::Count));
 return sites[unsigned(site)];
}
inline const wchar_t* name(Cause cause){
 constexpr const wchar_t* causes[]={L"no-world-scope",L"page-cache-fallback",L"large-uncached-read",L"explicit-live",
  L"host-visual-capture",L"page-fill",L"prefetch"};
 static_assert(sizeof causes/sizeof causes[0]==unsigned(Cause::Count));
 return causes[unsigned(cause)];
}
inline const wchar_t* name(Event event){
 constexpr const wchar_t* events[]={L"other",L"control-tick",L"runtime-notify",L"paint",L"input-poll",
  L"window-hotkey",L"ui-command",L"render-ready"};
 static_assert(sizeof events/sizeof events[0]==unsigned(Event::Count));
 return events[unsigned(event)];
}
struct Location {
 const char* file=nullptr;
 unsigned line=0;
#if defined(__has_builtin)
#if __has_builtin(__builtin_FILE) && __has_builtin(__builtin_LINE)
 static constexpr Location current(const char* file=__builtin_FILE(),unsigned line=__builtin_LINE()) noexcept {
  return {file,line};
 }
#define RA2_READ_LOCATION_AVAILABLE
#endif
#endif
#ifndef RA2_READ_LOCATION_AVAILABLE
 static constexpr Location current() noexcept {return {};}
#else
#undef RA2_READ_LOCATION_AVAILABLE
#endif
};
// One logger-owned table per reader. The read path only touches fixed storage
// and compiled-in call sites. Sorting and formatting are done at report time.
class CallSites {
 struct Row {
  Location location{};
  Site site=Site::Unattributed;
  Cause cause=Cause::NoWorldScope;
  Event event=Event::Other;
  Counts counts{};
 };
 static constexpr size_t Capacity=128,MaxProbe=8,MaxListed=12;
 std::array<Row,Capacity> rows_{};
 Counts overflow_{};
 uint64_t total_=0,unattributed_=0;
 static std::wstring fileName(Location location){
  if(!location.file)return L"unknown";
  const char* base=location.file;
  for(const char* c=base;*c;++c)if(*c=='/'||*c=='\\')base=c+1;
  std::wstring file;
  for(unsigned i=0;i<64&&base[i];++i)file.push_back(static_cast<unsigned char>(base[i]));
  return file+L":"+std::to_wstring(location.line);
 }
 static std::wstring numbers(const Counts&c){
  return std::to_wstring(c.calls)+L"/"+std::to_wstring(c.bytes)+L"/"+std::to_wstring(c.failures);
 }
public:
 void record(Location location,Site site,Cause cause,Event event,size_t bytes,bool ok) noexcept {
  ++total_;unattributed_+=site==Site::Unattributed;
  const size_t first=(uintptr_t(location.file)>>4)+size_t(location.line)*17+unsigned(site)*11+
   unsigned(cause)*7+unsigned(event)*3;
  for(size_t i=0;i<MaxProbe;++i){
   auto&row=rows_[(first+i)%Capacity];
   if(!row.counts.calls){
    row={location,site,cause,event,{}};row.counts.add(bytes,ok);return;
   }
   if(row.location.file==location.file&&row.location.line==location.line&&row.site==site&&
      row.cause==cause&&row.event==event){
    row.counts.add(bytes,ok);return;
   }
  }
  overflow_.add(bytes,ok);
 }
 void reset() noexcept {rows_={};overflow_={};total_=unattributed_=0;}
 std::wstring summarize()const{
  if(!total_)return {};
  std::array<const Row*,Capacity> ranked{};
  size_t count=0;
  for(const auto&row:rows_)if(row.counts.calls)ranked[count++]=&row;
  std::sort(ranked.begin(),ranked.begin()+count,[](const Row*a,const Row*b){
   const bool untaggedA=a->site==Site::Unattributed,untaggedB=b->site==Site::Unattributed;
   if(untaggedA!=untaggedB)return untaggedA;
   return a->counts.calls>b->counts.calls;
  });
  std::wstring fields;uint64_t listed=0;
  for(size_t i=0;i<std::min(count,MaxListed);++i){
   const auto&row=*ranked[i];listed+=row.counts.calls;
   fields+=L" "+std::wstring(name(row.event))+L"/"+name(row.site)+L"/"+name(row.cause)+L"/"+
    fileName(row.location)+L"="+numbers(row.counts);
  }
  return L" calls="+std::to_wstring(total_)+L" unattributedCalls="+std::to_wstring(unattributed_)+
   L" listedCalls="+std::to_wstring(listed)+L" otherCalls="+std::to_wstring(total_-listed-overflow_.calls)+
   L" overflow="+numbers(overflow_)+L" format=calls/bytes/failures"+fields;
 }
};
struct Trace {
 Site site=Site::Unattributed;
 Event event=Event::Other;
 Totals totals{};
 CallSites* callSites=nullptr;
 void record(Cause cause,Location location,size_t bytes,bool ok) noexcept {
  totals[unsigned(site)][unsigned(cause)].add(bytes,ok);
  if(callSites)callSites->record(location,site,cause,event,bytes,ok);
 }
};
class Scope {
 Trace& trace_;Site prior_;
public:
 Scope(Trace& trace,Site site):trace_(trace),prior_(trace.site){trace.site=site;}
 ~Scope(){trace_.site=prior_;}
 Scope(const Scope&)=delete;Scope&operator=(const Scope&)=delete;
};
class EventScope {
 Trace& trace_;Event prior_;
public:
 EventScope(Trace& trace,Event event):trace_(trace),prior_(trace.event){trace.event=event;}
 ~EventScope(){trace_.event=prior_;}
 EventScope(const EventScope&)=delete;EventScope&operator=(const EventScope&)=delete;
};
inline std::wstring summarize(const Totals&current,const Totals&prior){
 std::wstring fields;
 for(unsigned i=0;i<unsigned(Site::Count);++i)for(unsigned j=0;j<unsigned(Cause::Count);++j){
  const auto& a=current[i][j];const auto& b=prior[i][j];
  if(a.calls==b.calls)continue;
  fields+=L" "+std::wstring(name(Site(i)))+L"/"+name(Cause(j))+L"="+std::to_wstring(a.calls-b.calls)+
   L"/"+std::to_wstring(a.bytes-b.bytes)+L"/"+std::to_wstring(a.failures-b.failures);
 }
 return fields;
}
}}
