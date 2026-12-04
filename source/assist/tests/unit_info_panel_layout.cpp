#include "../source/unit_info_panel_layout.h"
#include <cassert>
#include <iostream>
using namespace external::unitpanel;
namespace p=unitpanelhost::panelmetrics;
int main(){
 using namespace unitmodes;
 for(int mask=0;mask<4;++mask){const bool inf=(mask&1)!=0,drop=(mask&2)!=0;
  assert(magnetronAllowed(Normal,inf,drop));
  assert(magnetronAllowed(Infinite,inf,drop)==inf);
  assert(magnetronAllowed(Drop,inf,drop)==drop);
  assert(magnetronAllowed(Combined,inf,drop)==(inf&&drop));
  assert(gatedMagnetron(Combined,inf,drop)==(inf&&drop?Combined:Normal));
 }
 assert(!stanceAllowed(AttackStance,false)&&stanceAllowed(AttackStance,true)&&stanceAllowed(GuardStance,false));
 assert(dolphinAllowed(DolphinAhead,true)&&!dolphinAllowed(DolphinAhead,false)&&gatedDolphin(DolphinAhead,true)==DolphinAhead);
 assert(!specialAllowed(1,false)&&specialAllowed(1,true)&&specialAllowed(0,false));
 assert(gatedSpecial(1,false,true)==0&&gatedSpecial(Mixed,true,true)==1&&gatedSpecial(0,true,true)==0);
 Model m;m.reset(100,20);
 auto*g=m.selectedType(0x40000,2);assert(g);m.single.id=11;
 assert(!p::expandable(m)&&!p::cargoVisible(m,false));
 assert(p::entries(m,false)==0&&p::slots(m,false,0)==2&&p::pages(m,false)==1);
 assert(p::cols(p::slots(m,false,0))==2&&p::rows(p::slots(m,false,0))==1);
 Unit cargo{};cargo.type=0x50000;cargo.id=22;
 for(int i=0;i<10;++i){cargo.id=22+i;m.appendPassenger(cargo);}
 assert(p::expandable(m)&&!p::cargoVisible(m,false));
 // The folded panel shows only the vehicle Cameo and HP tile; the expanded panel includes cargo automatically.
 assert(p::entries(m,false)==0&&p::slots(m,false,0)==2&&p::pages(m,false)==1);
 assert(p::cargoVisible(m,true)&&p::entries(m,true)==10&&p::pages(m,true)==2);
 assert(p::slots(m,true,0)==9&&p::cols(p::slots(m,true,0))==3&&p::rows(p::slots(m,true,0))==3);
 assert(p::slots(m,true,1)==5&&p::cols(p::slots(m,true,1))==3&&p::rows(p::slots(m,true,1))==2);
 assert(p::PassengerCameoW==44&&p::PassengerCameoH==36);
 assert(p::PassengerCameoW<p::CellW&&p::PassengerCameoH<p::CellH);
 // Unit selection count >1 is a group list, never mistaken for a cargo list.
 m.selectedType(0x50000,1);
 assert(!p::expandable(m)&&p::entries(m,true)==m.groupCount);
 assert(p::slots(m,true,0)==m.groupCount&&p::pages(m,true)==1);
 m.reset(200,20);
 assert(!p::expandable(m)&&p::slots(m,false,0)==0);
 // Shared paint/hit rectangles: four compact buttons then four equal
 // width buttons. All gaps, trailing space and hidden rows reject clicks.
 for(int row=0;row<2;++row)for(int i=0;i<4;++i){
  const int x=30+i*(p::ModeW+p::ModeGap),y=70+row*p::ModePitch;
  auto a=p::modeHit(x,y,30,70,true,true);assert(a.row==row&&a.index==i);
  a=p::modeHit(x+p::ModeW-1,y+p::ModeH-1,30,70,true,true);assert(a.row==row&&a.index==i);
  assert(p::modeHit(x+p::ModeW,y,30,70,true,true).row==-1);
  assert(p::modeHit(x,y+p::ModeH,30,70,true,true).row==-1);
 }
 assert(p::modeHit(30+4*(p::ModeW+p::ModeGap),70+p::ModePitch,30,70,true,true).row==-1);
 assert(p::modeHit(30,70,30,70,false,true).row==1);
 assert(p::modeHit(30,70,30,70,false,false).row==-1);
 assert(p::modeHeight(true,true)==2*p::ModePitch);
 assert(p::modeHit(30,70+p::ModePitch,30,70,true,false,false,true).row==3);
 assert(p::modeHit(30,70+3*p::ModePitch,30,70,true,true,true,true).row==3);
 const int forwardX=30+2*(p::ModeW+p::ModeGap),dolphinY=70+p::ModePitch;
 const auto forward=p::modeHit(forwardX,dolphinY,30,70,true,false,false,true);
 assert(forward.row==3&&forward.index==2);
 assert(p::modeHit(forwardX+p::ModeW+p::ModeGap,dolphinY,30,70,true,false,false,true).row==-1);
 assert(p::modeHeight(true,false,false,true)==2*p::ModePitch);
 m.reset(200,21);m.selectedType(0x40000,2);m.observeMission(5,-1);assert(m.commonMode==1&&p::groundModes(m));
 const auto sig=m.visualSignature();m.observeMission(5,11);assert(m.commonMode==-1&&sig!=m.visualSignature());
 m.selectedType(0x50000,0);assert(!p::groundModes(m));
 std::cout<<"PASS folded unit+HP only; expanded passenger pagination; 44x36 passenger Cameo; group list unaffected\n";
}
