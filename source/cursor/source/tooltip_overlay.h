#pragma once
#include <windows.h>
#include <string>
#include <algorithm>
#include "bridge.h"
#include "cursor_coordinates_windows.h"
#include "../../shared/source/overlay_stack.h"
#include "../../external_reader/source/native_ui_font.h"
#include "../../external_reader/source/shared_reader.h"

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
 HWND window_=nullptr;std::wstring text_;int width_=0,height_=0,maxWidth_=0;
 COLORREF color_=RGB(255,255,0);DWORD retryAt_=0;bool native_=false;
 external::localui::BitmapFont font_;std::vector<uint32_t> pixels_;
 // Native CCToolTip Draw2: solid black, one-pixel outline in text color,
 // measured text +8/+4; text starts at +4/+2 (vera20k 0b6a073).
 bool nativeRaster(external::ReadSession&reader,int limit,int heightLimit){
  const auto demand=reader.worldDemand();reader.setWorldDemand(worldframe::Resources);
  struct Restore{external::ReadSession&r;uint32_t demand;~Restore(){r.setWorldDemand(demand);}} restore{reader,demand};
  external::WorldFrameScope scope(reader,0);if(!scope)return false;
  auto read=[&](uint32_t p,void*out,size_t n){return reader.readPublishedResource(p,out,n);};
  if(!font_.begin(read))return false;
  struct Placed{uint16_t ch;int x,y;};std::vector<Placed> glyphs;glyphs.reserve(text_.size());
  const int line=font_.lineHeight();int x=0,y=0,w=0;
  if(line<=0||limit<9||heightLimit<5)return false;
  for(wchar_t c:text_){if(c==L'\r')continue;if(c==L'\n'){w=std::max(w,x);x=0;y+=line;continue;}
   if(c==L'\t'){x=(x+64)/64*64;continue;}
   auto*g=font_.glyph(read,uint16_t(c));if(!g)return false;
   if(x&&x+g->width+1>limit-8){w=std::max(w,x);x=0;y+=line;}
   if(y+line+4>heightLimit)break;
   glyphs.push_back({uint16_t(c),x,y});x+=g->width+1;
  }
  w=std::max(w,x);const int width=std::min(limit,w+8),height=std::min(heightLimit,y+line+4);
  if(width<3||height<3||uint64_t(width)*height>1024*1024)return false;
  const auto ink=external::localui::rgb565(uint32_t(GetRValue(color_))<<16|uint32_t(GetGValue(color_))<<8|GetBValue(color_));
  pixels_.assign(size_t(width)*height,0xff000000u);
  for(int i=0;i<width;++i)pixels_[i]=pixels_[size_t(height-1)*width+i]=ink;
  for(int j=0;j<height;++j)pixels_[size_t(j)*width]=pixels_[size_t(j)*width+width-1]=ink;
  for(auto p:glyphs){auto*g=font_.glyph(read,p.ch);if(!g)return false;const uint32_t tint=g->missing?external::localui::missingColor(ink):ink;
   for(int j=0;j<g->rows&&p.y+j+2<height-1;++j)for(int i=0;i<g->width&&p.x+i+4<width-1;++i)
    if(g->ink[size_t(j)*g->width+i])pixels_[size_t(p.y+j+2)*width+p.x+i+4]=tint;
  }
  width_=width;height_=height;return true;
 }
 cursorcoordinates::Domain domain_{};DPI_AWARENESS_CONTEXT context_=nullptr;
 static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
  if(m==WM_NCCREATE){SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)b)->lpCreateParams));return TRUE;}
  auto*self=reinterpret_cast<Overlay*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(m==WM_NCHITTEST)return HTTRANSPARENT;if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
  if(m==WM_ERASEBKGND)return 1;
  if(m==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT r{};GetClientRect(w,&r);
   if(self&&self->native_&&!self->pixels_.empty()){
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=self->width_;info.bmiHeader.biHeight=-self->height_;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    StretchDIBits(dc,0,0,r.right,r.bottom,0,0,self->width_,self->height_,self->pixels_.data(),&info,DIB_RGB_COLORS,SRCCOPY);
   }else{
    FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));HBRUSH border=CreateSolidBrush(self?self->color_:RGB(255,255,0));FrameRect(dc,&r,border);DeleteObject(border);InflateRect(&r,-4,-2);
    auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,self?self->color_:RGB(255,255,0));
    if(self)DrawTextW(dc,self->text_.c_str(),-1,&r,DT_LEFT|DT_TOP|DT_NOPREFIX|DT_WORDBREAK);
    SelectObject(dc,old);
   }EndPaint(w,&ps);return 0;}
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
 void close(){if(window_){overlaystack::forget(window_);DestroyWindow(window_);window_=nullptr;}text_.clear();width_=height_=maxWidth_=0;native_=false;retryAt_=0;font_.reset();pixels_.clear();}
 bool present(const Shared*shared,POINT anchor,const cursorcoordinates::Rect&bounds,cursorcoordinates::Domain domain,DPI_AWARENESS_CONTEXT context,external::ReadSession&reader){
  TooltipPacket packet{};POINT actual{};
  if(!bounds.valid()||!readPacket(shared,packet)||!GetPhysicalCursorPos(&actual)||
    std::abs(int64_t(actual.x)-packet.x)>3||std::abs(int64_t(actual.y)-packet.y)>3)return false;
  if(!ensure(domain,context))return false;
  const int limit=std::min(bounds.width(),1024);const auto now=GetTickCount();
  const bool changed=text_!=packet.text||color_!=packet.color||maxWidth_!=limit||height_>bounds.height()||!width_;
  if(changed){text_=packet.text;color_=packet.color;maxWidth_=limit;native_=false;retryAt_=0;}
  // Only a changed tip or a pending font triggers a snapshot import. Renew
  // the existing resource lease while pending; never fetch game bytes here.
  if(!native_){reader.subscribeDisplay(worldframe::Resources);
   if(!retryAt_||int32_t(now-retryAt_)>=0){retryAt_=now+250;native_=nativeRaster(reader,limit,bounds.height());if(native_)InvalidateRect(window_,nullptr,FALSE);}
  }
  if(changed&&!native_){
   HDC dc=GetDC(window_);if(!dc)return false;
   auto old=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));RECT r{0,0,std::max(1,limit-8),0};
   DrawTextW(dc,text_.c_str(),-1,&r,DT_CALCRECT|DT_LEFT|DT_NOPREFIX|DT_WORDBREAK);
   SelectObject(dc,old);ReleaseDC(window_,dc);
   width_=std::min(bounds.width(),int(r.right-r.left)+8);height_=std::min(bounds.height(),int(r.bottom-r.top)+4);
   if(width_<=0||height_<=0)return false;InvalidateRect(window_,nullptr,FALSE);
  }
  int x=anchor.x+12,y=anchor.y+16;
  if(x+width_>bounds.right)x=anchor.x-width_-12;
  if(y+height_>bounds.bottom)y=anchor.y-height_-16;
  x=std::clamp(x,bounds.left,bounds.right-width_);y=std::clamp(y,bounds.top,bounds.bottom-height_);
  return overlaystack::place(window_,overlaystack::Layer::Cursor,x,y,width_,height_,SWP_NOACTIVATE|SWP_SHOWWINDOW)!=FALSE;
 }
};
struct Frame {
 Overlay&overlay;bool visible=false;
 explicit Frame(Overlay&o):overlay(o){}
 ~Frame(){if(!visible)overlay.hide();}
 void present(const Shared*s,POINT anchor,const cursorcoordinates::Rect&bounds,cursorcoordinates::Domain d,DPI_AWARENESS_CONTEXT c,external::ReadSession&r){visible=overlay.present(s,anchor,bounds,d,c,r);}
};
}
