#pragma once
#include "core.h"
#include <array>
#include <cstdint>
namespace um::playerfold {
// Presentation-only, scoped to one attached match. House identity is not a
// column number: retiring another player must not transfer the folded state.
enum class Mode : uint8_t {Expanded,Production,Compact};
struct Key {
 uint32_t ptr=0;int houseIndex=-1;
 bool operator==(const Key&o)const{return ptr==o.ptr&&houseIndex==o.houseIndex;}
 bool operator!=(const Key&o)const{return !(*this==o);}
};
inline Key key(const Player&p){return {p.ptr,p.houseIndex};}
inline Mode next(Mode mode){return mode==Mode::Expanded?Mode::Production:mode==Mode::Production?Mode::Compact:Mode::Expanded;}
inline bool show(Mode mode,int category,const Cell&cell,bool buildings){
 return mode==Mode::Expanded?showCell(category,cell,buildings):mode==Mode::Production&&(cell.queued>0||cell.active);
}
inline bool showOwned(Mode mode,int category,bool buildings){return mode==Mode::Expanded&&(category!=3||buildings);}
inline bool contains(const Snapshot&s,Key k){
 for(int i=0;i<std::clamp(s.playerCount,0,MaxPlayers);++i)if(key(s.players[i])==k)return true;return false;
}
struct State {
 struct Entry {Key key{};Mode mode=Mode::Expanded;};
 std::array<Entry,MaxPlayers> entries{};
 int count=0;uint64_t session=1,revision=1;
 Mode mode(Key k)const{for(int i=0;i<count;++i)if(entries[i].key==k)return entries[i].mode;return Mode::Expanded;}
 Mode mode(const Player&p)const{return mode(key(p));}
 void reset(){count=0;++session;++revision;}
 bool cycle(Key k,const Snapshot&s,uint64_t expectedSession,bool all=false){
  if(expectedSession!=session||!contains(s,k))return false;
  if(all){
   // Use the clicked player's live state, not each column's own next state
   // or the potentially older button raster. Publish one atomic revision.
   const Mode target=next(mode(k));
   const int players=std::clamp(s.playerCount,0,MaxPlayers);
   count=0;
   for(int i=0;i<players;++i){
    const auto owner=key(s.players[i]);
    bool duplicate=false;
    for(int j=0;j<count;++j)if(entries[j].key==owner){duplicate=true;break;}
    if(!duplicate)entries[count++]={owner,target};
   }
   ++revision;return true;
  }
  for(int i=0;i<count;++i)if(entries[i].key==k){entries[i].mode=next(entries[i].mode);++revision;return true;}
  // A newly joined house can reclaim a departed house's slot, never an
  // existing house's choice. Expanded is the default for unseen identities.
  if(count==MaxPlayers){int i=0;while(i<count&&contains(s,entries[i].key))++i;if(i==count)return false;entries[i]={k,Mode::Production};}
  else entries[count++]={k,Mode::Production};
  ++revision;return true;
 }
};
struct Button {Key owner{};Mode mode=Mode::Expanded;uint32_t color=0;int x=0,y=0,w=0,h=0;};
constexpr int ButtonW=22,ButtonH=18,CompactW=ButtonW+4,HeaderH=46;
constexpr int InlineW=16,InlineH=14,InlineY=8;
// Full native 60x48 cameo at 100%; only the shared viewport zoom scales it.
constexpr float SingleMinW=float(IW+16),SingleW=84.f,DoubleMinW=float(2*(IW+4)+12),DoubleW=144.f;
static_assert(SingleMinW>=IW+16&&DoubleMinW>=2*(IW+4)+12);
inline float inlineX(float left,float width){return left+width-5-InlineW;}
inline float nameWidth(float width){return width-6-5-InlineW-3;}
// Buttons are separately placed, so a completely collapsed player's only
// remaining pixels can live at the monitor's top instead of the panel margin.
inline int buttonTop(const Button&b,int panelTop,int monitorTop){return b.mode==Mode::Compact?monitorTop:panelTop+b.y;}
}
