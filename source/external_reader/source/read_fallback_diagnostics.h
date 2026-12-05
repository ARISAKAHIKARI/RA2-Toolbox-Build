#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace external { namespace readfallback {
enum class Site : unsigned {
 Unattributed,Information,Camera,DisplayGate,RenderHandoff,RenderCompletion,Hud,Minimap,Watch,
 Construction,Pointer,CommandCursor,Hotkeys,AirPath,Selection,Calculation,Planner,Cooperative,CommandQueue,BridgeSnapshot,SettingsSync,ModeStatus,CommandResult,ChildDisplay,FormationDisplay,SpecialDisplay,AirportDisplay,SuperweaponPanel,Count
};
enum class Cause : unsigned {NoWorldScope,PageCacheFallback,LargeUncachedRead,ExplicitLive,HostVisualCapture,Count};
struct Counts {uint64_t calls=0,bytes=0,failures=0;};
using Totals=std::array<std::array<Counts,unsigned(Cause::Count)>,unsigned(Site::Count)>;
struct Trace {
 Site site=Site::Unattributed;
 Totals totals{};
 Counts& count(Cause cause,size_t bytes){
  auto& n=totals[unsigned(site)][unsigned(cause)];
  ++n.calls;n.bytes+=bytes;
  return n;
 }
};
class Scope {
 Trace& trace_;Site prior_;
public:
 Scope(Trace& trace,Site site):trace_(trace),prior_(trace.site){trace.site=site;}
 ~Scope(){trace_.site=prior_;}
 Scope(const Scope&)=delete;Scope&operator=(const Scope&)=delete;
};
inline std::wstring summarize(const Totals&current,const Totals&prior){
 constexpr const wchar_t* sites[]={L"unattributed",L"information",L"camera",L"display-gate",L"render-handoff",
  L"render-completion",L"hud",L"minimap",L"watch-lifetime",L"construction",L"pointer",L"command-cursor",
  L"hotkeys",L"air-path",L"selection",L"calculation",L"planner",L"cooperative",L"command-queue",L"bridge-snapshot",L"settings-sync",L"mode-status",L"command-result",
  L"child-display",L"formation-display",L"special-display",L"airport-display",L"superweapon-panel"};
 constexpr const wchar_t* causes[]={L"no-world-scope",L"page-cache-fallback",L"large-uncached-read",L"explicit-live",L"host-visual-capture"};
 static_assert(sizeof sites/sizeof sites[0]==unsigned(Site::Count));
 static_assert(sizeof causes/sizeof causes[0]==unsigned(Cause::Count));
 std::wstring fields;
 for(unsigned i=0;i<unsigned(Site::Count);++i)for(unsigned j=0;j<unsigned(Cause::Count);++j){
  const auto& a=current[i][j];const auto& b=prior[i][j];
  if(a.calls==b.calls)continue;
  fields+=L" "+std::wstring(sites[i])+L"/"+causes[j]+L"="+std::to_wstring(a.calls-b.calls)+
   L"/"+std::to_wstring(a.bytes-b.bytes)+L"/"+std::to_wstring(a.failures-b.failures);
 }
 return fields;
}
}}
