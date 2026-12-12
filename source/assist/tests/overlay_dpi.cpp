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
 // Native canvas scale is independent of system DPI.
 const auto native=Scale::fromCanvas(2560,1440,2560,1440);
 const auto up=Scale::fromCanvas(2560,1440,3840,2160);
 const auto full=Scale::fromCanvas(3840,2160,3840,2160);
 const auto hd=Scale::fromCanvas(1920,1080,3840,2160);
 assert(native.width(390)==390&&native.height(40)==40&&native==full);
 assert(up.width(390)==585&&up.height(40)==60);
 assert(hd.width(390)==780&&hd.height(40)==80);
 const auto fraction=Scale::fromCanvas(1920,1080,2560,1440);
 assert(fraction.width(390)==520&&fraction.height(300)==400);
 const auto down=Scale::fromCanvas(3840,2160,1280,720);
 assert(down.width(390)==130&&down.height(300)==100);
 const auto stretch=Scale::fromCanvas(1920,1080,2880,2160);
 assert(stretch.width(100)==150&&stretch.height(100)==200);
 const auto nativeArea=inset(clientBox({0,0,2400,1408},2560,1440,2560,1440),native);
 const auto upArea=inset(clientBox({0,0,2400,1408},2560,1440,3840,2160),up);
 assert(nativeArea.bottom==1406&&upArea.bottom==2109);
 assert(nativeArea.bottom-native.height(40)==1366&&upArea.bottom-up.height(40)==2049);
 auto nativeTip=tooltip({0,0,2560,1440},100,200,native.width(120),native.height(48),native);
 auto upTip=tooltip({0,0,3840,2160},150,300,up.width(120),up.height(48),up);
 assert(nativeTip.x==112&&nativeTip.y==216&&nativeTip.w==120);
 assert(upTip.x==168&&upTip.y==324&&upTip.w==180);
 assert(up.hitX(up.width(100))==100&&up.hitY(up.height(100))==100);
 assert(Scale::fromCanvas(0,0,3840,2160)==native);
 std::puts("PASS native game canvas scales 1/1.5/2 and fractional/downscaled output, panel bottom anchor, tooltip and inverse hit-testing");
}
