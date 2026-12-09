#pragma once
#include <windows.h>
#include <string>
#include <algorithm>
#include "bridge.h"
#include "cursor_coordinates_windows.h"
#include "../../shared/source/overlay_stack.h"

namespace cursortooltip {
// No game memory access here. Only immutable text and physical hover anchor
// cross the bridge. A moved pointer, inactive cursor, or stale packet hides it.
inline bool readPacket(const Shared*shared,TooltipPacket&out){
 if(!shared||shared->state!=1||shared->tooltipState!=1||!shared->tooltipExternal||shared->menuSuspend)return false;
 const LONG seq=shared->tooltipSeq;if(!seq||(seq&1))return false;
 MemoryBarrier();out=shared->tooltip;MemoryBarrier();
 return seq==shared->tooltipSeq&&out.text[0]&&out.text[255]==0&&out.positionValid&&DWORD(GetTickCount()-out.tick)<=3000;
}
class Overlay {
 HWND window_=nullptr;std::wstring text_;int width_=0,height_=0;
 cursorcoordinates::Domain domain_{};DPI_AWARENESS_CONTEXT context_=nullptr;
 static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
  if(m==WM_NCCREATE){SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)b)->lpCreateParams));return TRUE;}
  auto*self=reinterpret_cast<Overlay*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(m==WM_NCHITTEST)return HTTRANSPARENT;if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
  if(m==WM_ERASEBKGND)return 1;
  if(m==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT r{};GetClientRect(w,&r);
   HBRUSH bg=CreateSolidBrush(RGB(255,249,214));FillRect(dc,&r,bg);DeleteObject(bg);
   FrameRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));InflateRect(&r,-7,-5);
   auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(20,20,20));
   if(self)DrawTextW(dc,self->text_.c_str(),-1,&r,DT_LEFT|DT_TOP|DT_NOPREFIX|DT_WORDBREAK);
   SelectObject(dc,old);EndPaint(w,&ps);return 0;}
  return DefWindowProcW(w,m,a,b);
 }
 bool ensure(cursorcoordinates::Domain domain,DPI_AWARENESS_CONTEXT context){
  if(window_&&domain_==domain&&context_==context)return true;
  close();domain_=domain;context_=context;
  window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,
   L"RA2CursorTooltip156",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),this);
  if(!window_)return false;
  SetLayeredWindowAttributes(window_,0,255,LWA_ALPHA);return true;
 }
public:
 static void registerClass(HINSTANCE instance){WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=proc;wc.lpszClassName=L"RA2CursorTooltip156";RegisterClassW(&wc);}
 void hide(){if(window_&&IsWindowVisible(window_))ShowWindow(window_,SW_HIDE);}
 void close(){if(window_){overlaystack::forget(window_);DestroyWindow(window_);window_=nullptr;}text_.clear();width_=height_=0;}
 bool present(const Shared*shared,POINT anchor,const cursorcoordinates::Rect&bounds,cursorcoordinates::Domain domain,DPI_AWARENESS_CONTEXT context){
  TooltipPacket packet{};POINT actual{};
  if(!bounds.valid()||!readPacket(shared,packet)||!GetPhysicalCursorPos(&actual)||
    std::abs(int64_t(actual.x)-packet.x)>3||std::abs(int64_t(actual.y)-packet.y)>3)return false;
  if(!ensure(domain,context))return false;
  if(text_!=packet.text||!width_){
   text_=packet.text;HDC dc=GetDC(window_);if(!dc)return false;
   auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));RECT r{0,0,std::max(1,std::min(360,bounds.width()-14)),0};
   DrawTextW(dc,text_.c_str(),-1,&r,DT_CALCRECT|DT_LEFT|DT_NOPREFIX|DT_WORDBREAK);
   SelectObject(dc,old);ReleaseDC(window_,dc);
   width_=std::min(bounds.width(),int(r.right-r.left)+14);height_=std::min(bounds.height(),int(r.bottom-r.top)+10);
   if(width_<=0||height_<=0)return false;InvalidateRect(window_,nullptr,FALSE);
  }
  int x=anchor.x+20,y=anchor.y+24;
  if(x+width_>bounds.right)x=anchor.x-width_-12;
  if(y+height_>bounds.bottom)y=anchor.y-height_-12;
  x=std::clamp(x,bounds.left,bounds.right-width_);y=std::clamp(y,bounds.top,bounds.bottom-height_);
  return overlaystack::place(window_,overlaystack::Layer::Cursor,x,y,width_,height_,SWP_NOACTIVATE|SWP_SHOWWINDOW)!=FALSE;
 }
};
struct Frame {
 Overlay&overlay;bool visible=false;
 explicit Frame(Overlay&o):overlay(o){}
 ~Frame(){if(!visible)overlay.hide();}
 void present(const Shared*s,POINT anchor,const cursorcoordinates::Rect&bounds,cursorcoordinates::Domain d,DPI_AWARENESS_CONTEXT c){visible=overlay.present(s,anchor,bounds,d,c);}
};
}
