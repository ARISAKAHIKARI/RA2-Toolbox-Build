#pragma once
#include <algorithm>
#include "../../external_reader/source/unit_info_panel_model.h"

// Pure layout rules for the bottom-left unit panel. Expanded single-unit
// view includes cargo; folding the panel hides passengers with the rest of it.
namespace unitpanelhost::panelmetrics {
inline constexpr int CellW=60,CellH=48,PassengerCameoW=44,PassengerCameoH=36;
inline constexpr int CargoPerPage=7,GroupPerPage=9;
// Compact equal-width buttons. The same rectangles are used by painting and
// hit-testing. Keep both independent rows compact and left aligned.
inline constexpr int ModeW=52,ModeH=22,ModeGap=2,ModePitch=ModeH+ModeGap;
inline constexpr int ModeWidth=4*ModeW+3*ModeGap;
inline constexpr int ModeRowsWidth=30+ModeWidth+2;
struct ModeButton {int row=-1,index=-1;};
inline ModeButton modeHit(int x,int y,int left,int top,bool unit,bool magnetron,bool asw=false,bool dolphin=false){
 const int dx=x-left,dy=y-top;if(dx<0||dy<0)return {};
 const int row=dy/ModePitch,index=dx/(ModeW+ModeGap);
 if(dx%(ModeW+ModeGap)>=ModeW||dy%ModePitch>=ModeH)return {};
 if(unit&&row==0&&index<4)return {0,index};
 if(magnetron&&row==int(unit)&&index<4)return {1,index};
 if(asw&&row==int(unit)+int(magnetron)&&index<2)return {2,index};
 if(dolphin&&row==int(unit)+int(magnetron)+int(asw)&&index<3)return {3,index};
 return {};
}
inline int modeHeight(bool unit,bool magnetron,bool asw=false,bool dolphin=false){return ModePitch*(int(unit)+int(magnetron)+int(asw)+int(dolphin));}
inline bool groundModes(const external::unitpanel::Model&m){
 if(!m.selected||!m.groupCount||m.groupsTruncated)return false;
 for(int i=0;i<m.groupCount;++i)if(m.groups[i].kind!=1&&m.groups[i].kind!=2)return false;
 return true;
}
inline bool expandable(const external::unitpanel::Model&m){
 return m.selected==1&&m.passengerCount>0;
}
inline bool cargoVisible(const external::unitpanel::Model&m,bool expanded){
 return expanded&&expandable(m);
}
inline int entries(const external::unitpanel::Model&m,bool expanded){
 return m.selected==1?(cargoVisible(m,expanded)?m.passengerCount:0):m.groupCount;
}
inline int perPage(const external::unitpanel::Model&m){
 return m.selected==1?CargoPerPage:GroupPerPage;
}
inline int pages(const external::unitpanel::Model&m,bool expanded){
 return external::unitpanel::pageCount(entries(m,expanded),perPage(m));
}
inline int slots(const external::unitpanel::Model&m,bool expanded,int page){
 if(m.selected==1)return 2+(cargoVisible(m,expanded)?
   std::min(CargoPerPage,std::max(0,m.passengerCount-page*CargoPerPage)):0);
 return std::min(GroupPerPage,std::max(0,m.groupCount-page*GroupPerPage));
}
inline int cols(int slots){return slots<=1?1:slots<=4?2:3;}
inline int rows(int slots){return std::max(1,(slots+cols(slots)-1)/cols(slots));}
static_assert(PassengerCameoW<CellW&&PassengerCameoH<CellH,
              "Passenger cameo must be distinctly smaller than vehicle cameo");
}
