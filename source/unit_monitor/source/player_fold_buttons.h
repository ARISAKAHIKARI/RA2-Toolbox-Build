#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <vector>
#include "player_fold.h"
#include "../../shared/source/overlay_stack.h"
namespace um::playerfold {
// Only these small, host-owned, non-activating HWNDs consume clicks. The
// shared statistics/compositor bitmap remains completely click-through.
class Buttons {
 using Click=void(*)(Key,uint64_t,bool,bool);
 struct Slot {
  HWND hwnd=nullptr;Button button{};uint64_t session=0;bool secondary=false,used=false,pressed=false,placed=false;BYTE alpha=0;Click click=nullptr;
  int lastX=0,lastY=0,lastW=0,lastH=0;DWORD placedAt=0;
 };
 std::array<Slot,MaxPlayers> slots_{};
 static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM a,LPARAM b){
  if(msg==WM_NCCREATE){SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams));return TRUE;}
  auto*s=reinterpret_cast<Slot*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
  if(msg==WM_ERASEBKGND)return 1;
  if(msg==WM_LBUTTONDOWN){if(s&&s->used&&s->alpha>0){s->pressed=true;TRACKMOUSEEVENT track{sizeof track,TME_LEAVE,w,0};TrackMouseEvent(&track);}return 0;}
  if(msg==WM_MOUSELEAVE||msg==WM_CANCELMODE||msg==WM_CAPTURECHANGED){if(s)s->pressed=false;return 0;}
  if(msg==WM_LBUTTONUP){if(s&&s->pressed){s->pressed=false;RECT r{};GetClientRect(w,&r);POINT p{short(LOWORD(b)),short(HIWORD(b))};
    if(s->used&&s->alpha>0&&PtInRect(&r,p)&&s->click)s->click(s->button.owner,s->session,s->secondary,(a&MK_SHIFT)!=0);}return 0;}
  if(msg==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT r{};GetClientRect(w,&r);
   const auto color=s?s->button.color:0xffb0b0b0u;
   HBRUSH edge=CreateSolidBrush(RGB((color>>16)&255,(color>>8)&255,color&255)),bg=CreateSolidBrush(RGB(28,36,42));
   FillRect(dc,&r,bg);FrameRect(dc,&r,edge);DeleteObject(bg);
   const auto oldBrush=SelectObject(dc,edge),oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
   const int x=(r.left+r.right)/2,y=(r.top+r.bottom)/2,dx=std::max(2,int(r.right-r.left)/4),dy=std::max(2,int(r.bottom-r.top)/5);
   const auto mode=s?s->button.mode:Mode::Expanded;
   if(mode==Mode::Expanded){RECT bar{x-dx,y-1,x+dx+1,y+1};FillRect(dc,&bar,edge);}
   else if(mode==Mode::Production){POINT up[]={{x-dx,y+dy},{x+dx,y+dy},{x,y-dy}};Polygon(dc,up,3);}
   else{POINT down[]={{x-dx,y-dy},{x+dx,y-dy},{x,y+dy}};Polygon(dc,down,3);}
   SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(edge);EndPaint(w,&ps);return 0;}
  return DefWindowProcW(w,msg,a,b);
 }
 static bool ensure(Slot&s){
  if(s.hwnd)return true;
  WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.hCursor=LoadCursorW(nullptr,IDC_HAND);wc.lpszClassName=L"RA2StatisticsPlayerFold";
  if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
  s.hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,&s);
  return s.hwnd!=nullptr;
 }
 static void hide(Slot&s){s.used=false;s.pressed=false;s.placed=false;if(s.hwnd&&IsWindowVisible(s.hwnd))ShowWindow(s.hwnd,SW_HIDE);}
public:
 void hide(){for(auto&s:slots_)hide(s);}
 void destroy(){for(auto&s:slots_)if(s.hwnd){overlaystack::forget(s.hwnd);DestroyWindow(s.hwnd);s={};}}
 void update(const std::vector<Button>&buttons,uint64_t session,POINT origin,HMONITOR monitor,BYTE alpha,bool secondary,Click click){
  if(!alpha||buttons.empty()){hide();return;}
  MONITORINFO info{sizeof info};if(!monitor||!GetMonitorInfoW(monitor,&info)){hide();return;}
  // Match by house identity even if a column has compacted or reordered.
  std::array<bool,MaxPlayers> occupied{};const DWORD now=GetTickCount();
  for(const auto&b:buttons){
   int index=-1;for(int i=0;i<MaxPlayers;++i)if(!occupied[i]&&slots_[i].used&&slots_[i].session==session&&slots_[i].button.owner==b.owner){index=i;break;}
   if(index<0)for(int i=0;i<MaxPlayers;++i)if(!occupied[i]&&(!slots_[i].used||slots_[i].session!=session||
      std::none_of(buttons.begin(),buttons.end(),[&](const Button&other){return other.owner==slots_[i].button.owner;}))){index=i;break;}
   if(index<0)break;occupied[index]=true;auto&s=slots_[index];
   const bool different=!s.used||s.session!=session||s.button.owner!=b.owner;
   if(different)s.pressed=false;
   const bool redraw=different||s.button.mode!=b.mode||s.button.color!=b.color||s.button.w!=b.w||s.button.h!=b.h;
   s.button=b;s.session=session;s.secondary=secondary;s.click=click;s.used=true;
   if(!ensure(s))continue;
   if(s.alpha!=alpha||different){SetLayeredWindowAttributes(s.hwnd,0,alpha,LWA_ALPHA);s.alpha=alpha;}
   int x=origin.x+b.x,y=buttonTop(b,origin.y,info.rcMonitor.top);
   x=std::clamp(x,int(info.rcMonitor.left),std::max(int(info.rcMonitor.left),int(info.rcMonitor.right)-b.w));
   if(b.mode!=Mode::Compact)y=std::clamp(y,int(info.rcMonitor.top),std::max(int(info.rcMonitor.top),int(info.rcMonitor.bottom)-b.h));
   if(redraw)InvalidateRect(s.hwnd,nullptr,FALSE);
   if(!s.placed||different||x!=s.lastX||y!=s.lastY||b.w!=s.lastW||b.h!=s.lastH||DWORD(now-s.placedAt)>=250){
    s.placed=overlaystack::place(s.hwnd,overlaystack::Layer::StatisticsControl,x,y,b.w,b.h,SWP_NOACTIVATE|SWP_SHOWWINDOW)!=FALSE;
    s.lastX=x;s.lastY=y;s.lastW=b.w;s.lastH=b.h;s.placedAt=now;
   }
  }
  for(int i=0;i<MaxPlayers;++i)if(!occupied[i])hide(slots_[i]);
 }
};
}
