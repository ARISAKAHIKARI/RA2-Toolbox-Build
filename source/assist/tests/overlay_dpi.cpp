#include "../../shared/source/overlay_dpi.h"
#include "../source/unit_info_panel_layout.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace overlaydpi;
 for(unsigned n:{96u,120u,144u,168u,192u,240u}){
  const Scale dpi{n,n};
  assert(dpi.width(96)==int(n)&&dpi.height(48)==int(n/2));
  // Screen anchor (on a monitor left of primary) is not scaled twice.
  const auto tip=tooltip({-1920,-200,0,880},-1600,100,dpi.width(120),dpi.height(48),dpi);
  assert(tip.x==-1600+dpi.width(12)&&tip.y==100+dpi.height(16));
  const auto flipped=tooltip({-1920,-200,0,880},-10,870,dpi.width(120),dpi.height(48),dpi);
  assert(flipped.x==-10-dpi.width(120)-dpi.width(12)&&flipped.y==870-dpi.height(48)-dpi.height(16));
  // Logical mode-row clicks must still select the same button at high DPI.
  using namespace unitpanelhost::panelmetrics;
  const int left=30,top=110;
  for(int button=0;button<4;++button){
   const int x=left+button*(ModeW+ModeGap)+ModeW/2,y=top+ModeH/2;
   const auto hit=modeHit(dpi.hitX(dpi.width(x)),dpi.hitY(dpi.height(y)),left,top,true,true);
   assert(hit.row==0&&hit.index==button);
  }
  const auto fit=fitPanel(dpi,260,220,1200,1000);assert(fit==dpi);
 }
 // 1280x720 game canvas displayed in a 1920x1080 client, sidebar on left.
 const auto area=clientBox({160,0,1280,688},1280,720,1920,1080);
 assert(area.left==240&&area.bottom==1032&&area.right==1920);
 const auto inner=inset(area,{144,144});assert(inner.left==243&&inner.bottom==1029);
 const auto fitted=fitPanel({192,192},260,220,300,250);
 assert(fitted.width(260)<=300&&fitted.height(220)<=250&&fitted.x<192);
 assert(!tooltip({0,0,20,20},10,10,100,40,{96,96}).w);
 std::puts("PASS DPI 100/125/150/175/200/250%: raster metrics, game/client anchor, negative monitor, tooltip clamp and mode hit-testing");
}
