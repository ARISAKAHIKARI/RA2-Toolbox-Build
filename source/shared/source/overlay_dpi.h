#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>

// Overlay UI metrics are 96-DPI DIPs. Screen anchors are already in the
// caller's window-coordinate domain; never multiply absolute coordinates.
namespace overlaydpi {
inline unsigned normalize(unsigned dpi){return dpi>=48&&dpi<=768?dpi:96;}
struct Scale {
 unsigned x=96,y=96;
 Scale()=default;
 Scale(unsigned dx,unsigned dy):x(normalize(dx)),y(normalize(dy)){}
 bool operator==(const Scale&o)const{return x==o.x&&y==o.y;}
 bool operator!=(const Scale&o)const{return !(*this==o);}
 double sx()const{return double(x)/96.;}
 double sy()const{return double(y)/96.;}
 static int pixels(int dip,unsigned dpi){const auto n=int64_t(dip)*normalize(dpi);return int(n>=0?(n+48)/96:(n-48)/96);}
 static int fit(int px,unsigned dpi){return int(int64_t(std::max(0,px))*96/normalize(dpi));}
 static int hit(int px,unsigned dpi){return int(std::floor(double(px)*96./normalize(dpi)));}
 int width(int dip)const{return pixels(dip,x);}
 int height(int dip)const{return pixels(dip,y);}
 int fitWidth(int px)const{return fit(px,x);}
 int fitHeight(int px)const{return fit(px,y);}
 int hitX(int px)const{return hit(px,x);}
 int hitY(int px)const{return hit(px,y);}
};
// Keep the requested monitor DPI except when the game viewport simply
// cannot contain the full panel. Fit uniformly, with a bounded minimum.
inline Scale fitPanel(Scale dpi,int logicalW,int logicalH,int availableW,int availableH){
 if(logicalW<=0||logicalH<=0||availableW<=0||availableH<=0)return dpi;
 const double factor=std::min({1.,double(availableW)/std::max(1,dpi.width(logicalW)),double(availableH)/std::max(1,dpi.height(logicalH))});
 return {unsigned(std::max(48.,std::floor(dpi.x*factor))),unsigned(std::max(48.,std::floor(dpi.y*factor)))};
}
struct Box {int left=0,top=0,right=0,bottom=0;};
struct Placement {int x=0,y=0,w=0,h=0;};
inline Placement tooltip(Box b,int anchorX,int anchorY,int w,int h,const Scale&dpi){
 if(w<=0||h<=0||w>b.right-b.left||h>b.bottom-b.top)return {};
 const int dx=dpi.width(12),dy=dpi.height(16);
 int x=anchorX+dx,y=anchorY+dy;
 if(x+w>b.right)x=anchorX-w-dx;
 if(y+h>b.bottom)y=anchorY-h-dy;
 return {std::clamp(x,b.left,b.right-w),std::clamp(y,b.top,b.bottom-h),w,h};
}
// Viewport geometry is in game-canvas pixels, NOT desktop DIPs. Convert
// its four edges once, then inset in overlay DIPs. This also handles a
// stretched canvas, a sidebar on either side and negative desktop origins.
inline Box clientBox(Box game,int gw,int gh,int cw,int ch){
 if(gw<=0||gh<=0||cw<=0||ch<=0)return {};
 const auto edge=[](int p,int input,int output){return int(int64_t(std::clamp(p,0,input))*output/input);};
 return {edge(game.left,gw,cw),edge(game.top,gh,ch),edge(game.right,gw,cw),edge(game.bottom,gh,ch)};
}
inline Box inset(Box b,const Scale&dpi,int margin=2){
 return {b.left+dpi.width(margin),b.top+dpi.height(margin),b.right-dpi.width(margin),b.bottom-dpi.height(margin)};
}
}
