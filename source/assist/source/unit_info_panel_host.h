#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <algorithm>
#include <cstdint>
#include <array>
#include <memory>
#include <utility>
#include "../../external_reader/source/unit_info_panel_model.h"
#include "../../shared/source/overlay_stack.h"
#include "../../shared/source/overlay_dpi_win.h"
#include "unit_info_panel_cameos.h"
#include "host_cameo_worker.h"
#include "unit_info_panel_layout.h"

// RA2 Toolbox's original unit panel implementation. No MO source/assets,
// engine hooks, game events or game-memory reads live in this UI object.
// Page/collapse and explicit mode actions are accepted. Expanded single-unit views
// show passenger Cameos automatically; folding hides the cargo with the panel.
namespace unitpanelhost {
class Panel {
 HWND window_=nullptr;
 // One back buffer per panel HWND. This is purely local UI rendering;
 // no game data is cached here. Resize transactionally on extent changes.
 struct PaintBuffer {
  HDC dc=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ previous=nullptr;
  int width=0,height=0;bool valid=false;
  PaintBuffer()=default;
  PaintBuffer(const PaintBuffer&)=delete;
  PaintBuffer& operator=(const PaintBuffer&)=delete;
  ~PaintBuffer(){reset();}
  void reset(){
   if(dc&&previous)SelectObject(dc,previous);
   if(bitmap)DeleteObject(bitmap);
   if(dc)DeleteDC(dc);
   dc=nullptr;bitmap=nullptr;previous=nullptr;width=height=0;valid=false;
  }
  bool ensure(HDC target,int w,int h){
   if(w<=0||h<=0)return false;
   if(dc&&width==w&&height==h)return true;
   HDC next=CreateCompatibleDC(target);
   if(!next)return false;
   BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
   info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;
   info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
   void*bits=nullptr;
   HBITMAP image=CreateDIBSection(target,&info,DIB_RGB_COLORS,&bits,nullptr,0);
   if(!image){DeleteDC(next);return false;}
   HGDIOBJ old=SelectObject(next,image);
   if(!old||old==HGDI_ERROR){DeleteObject(image);DeleteDC(next);return false;}
   reset();
   dc=next;bitmap=image;previous=old;width=w;height=h;
   return true;
  }
 } paintBuffer_;
 external::unitpanel::Model model_{};
 uint64_t signature_=0;DWORD lastGoodAt_=0;uint32_t cameoRevision_=0;
 bool folded_=false;
 int page_=0,focused_=-1,width_=390,height_=40; // logical 96-DPI layout
 int pixelW_=390,pixelH_=40;overlaydpi::Scale dpi_{};
 int magnetronMode_=unitmodes::Hidden;void(*magnetronChanged_)(int)=nullptr;
 int aswMode_=unitmodes::Hidden;void(*aswChanged_)(int)=nullptr;
 int dolphinMode_=unitmodes::Hidden;void(*dolphinChanged_)(int)=nullptr;
 int unitMode_=-1;void(*unitChanged_)(int)=nullptr;
 bool modeRoom_=false,modeReady_=false,modeInputReady_=false;
 bool attackEnabled_=false,infiniteEnabled_=false,dropEnabled_=false,aswEnabled_=false,dolphinEnabled_=false;
 bool buttonAllowed(int row,int mode)const{return row==0?unitmodes::stanceAllowed(mode,attackEnabled_):row==1?unitmodes::magnetronAllowed(mode,infiniteEnabled_,dropEnabled_):row==2?unitmodes::specialAllowed(mode,aswEnabled_):row==3?unitmodes::dolphinAllowed(mode,dolphinEnabled_):false;}
 bool showUnitModes()const{return modeRoom_&&unitChanged_&&panelmetrics::groundModes(model_);}
 bool showMagModes()const{return modeRoom_&&magnetronMode_>=unitmodes::Mixed&&magnetronChanged_;}
 bool showASWModes()const{return modeRoom_&&aswMode_>=unitmodes::Mixed&&aswChanged_;}
 bool showDolphinModes()const{return modeRoom_&&dolphinMode_>=unitmodes::Mixed&&dolphinChanged_;}
 int modeHeight()const{return panelmetrics::modeHeight(showUnitModes(),showMagModes(),showASWModes(),showDolphinModes());}
 static constexpr int Header=38,Footer=30;
 static std::wstring name(const std::array<uint16_t,40>&src){
  std::wstring value;for(uint16_t c:src){if(!c)break;if(c>=32)value.push_back(wchar_t(c));}
  return value.empty()?L"未知单位":value;
 }
 static constexpr int CellW=panelmetrics::CellW,CellH=panelmetrics::CellH,ButtonW=26,Pad=7,Gap=1;
 int entries()const{return panelmetrics::entries(model_,!folded_);}
 int perPage()const{return panelmetrics::perPage(model_);}
 int pages()const{return panelmetrics::pages(model_,!folded_);}
 int slots()const{return panelmetrics::slots(model_,!folded_,page_);}
 int cols()const{return panelmetrics::cols(slots());}
 int rows()const{return panelmetrics::rows(slots());}
 int wantedWidth()const{
  if(folded_)return ButtonW+3;
  const int gridWidth=ButtonW+Pad*2+5+cols()*CellW+(cols()-1)*Gap;
  return modeHeight()?std::max(gridWidth,panelmetrics::ModeRowsWidth):gridWidth;
 }
 int wantedHeight()const{
  if(folded_)return ButtonW+3;
  // Preserve the outer border and 20px pagination strip (previously
  // clipped by the five-pixel top offset of the inset grid).
  return Pad*2+rows()*CellH+(rows()-1)*Gap+(pages()>1?22:0)+6+modeHeight();
 }
 // Paint-local text resources: no GDI+ objects survive shutdown or window
 // recreation. Repeated badges share the same font and string format.
 struct TextPainter {
  Gdiplus::Graphics& graphics;
  Gdiplus::FontFamily family{L"Microsoft YaHei UI"};
  Gdiplus::StringFormat format;
  struct Entry {int size=0;bool strong=false;std::unique_ptr<Gdiplus::Font> font;};
  std::array<Entry,8> fonts{};
  explicit TextPainter(Gdiplus::Graphics&g):graphics(g){
   format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
  }
  void label(const std::wstring&s,float x,float y,int size,Gdiplus::Color color,bool strong=false){
   if(s.empty())return;
   Gdiplus::Font*font=nullptr;
   Entry*empty=nullptr;
   for(auto&entry:fonts){
    if(entry.font&&entry.size==size&&entry.strong==strong){font=entry.font.get();break;}
    if(!entry.font&&!empty)empty=&entry;
   }
   std::unique_ptr<Gdiplus::Font> transient;
   if(!font){
    auto created=std::make_unique<Gdiplus::Font>(&family,float(size),
      strong?Gdiplus::FontStyleBold:Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
    font=created.get();
    if(empty){empty->size=size;empty->strong=strong;empty->font=std::move(created);}
    else transient=std::move(created);
   }
   Gdiplus::SolidBrush brush(color);
   graphics.DrawString(s.c_str(),-1,font,Gdiplus::PointF(x,y),&format,&brush);
  }
 };
 static Gdiplus::Color tint(int kind){
  switch(kind){case 0:return {255,128,189,255};case 1:return {255,132,218,163};
   case 2:return {255,226,174,115};case 3:return {255,193,151,225};
   default:return {255,170,180,190};}
 }
 static void box(Gdiplus::Graphics&g,float x,float y,float w,float h,Gdiplus::Color c){
  Gdiplus::SolidBrush b(c);g.FillRectangle(&b,x,y,w,h);
 }
 static void outline(Gdiplus::Graphics&g,int x,int y,int w,int h,Gdiplus::Color color){
  Gdiplus::Pen pen(color,1);g.DrawRectangle(&pen,x,y,w-1,h-1);
 }
 void cameo(Gdiplus::Graphics&g,TextPainter&text,uint32_t type,int kind,int x,int y,
            const std::array<uint16_t,40>&nm,int w=CellW,int h=CellH){
  if(const auto*icon=hostcameo::manager().get(type)){
   auto*buf=reinterpret_cast<BYTE*>(const_cast<uint32_t*>(icon->argb.data()));
   Gdiplus::Bitmap bmp(um::IW,um::IH,um::IW*4,PixelFormat32bppARGB,buf);
   g.DrawImage(&bmp,Gdiplus::Rect(x,y,w,h),0,0,um::IW,um::IH,Gdiplus::UnitPixel);
  }else{
   box(g,float(x),float(y),float(w),float(h),Gdiplus::Color(255,32,42,52));
   box(g,float(x+3),float(y+3),float(w-6),float(h-6),tint(kind));
   text.label(name(nm).substr(0,1),float(x+w/2-10),float(y+h/2-13),w==CellW?20:16,
         Gdiplus::Color(255,21,28,35),true);
  }
 }
 void paint(Gdiplus::Graphics&g){
  using namespace Gdiplus;
  g.SetSmoothingMode(SmoothingModeNone);
  g.SetInterpolationMode(InterpolationModeNearestNeighbor);
  g.SetPixelOffsetMode(PixelOffsetModeHalf);
  g.Clear(Color(255,10,12,15));
  g.ScaleTransform(float(dpi_.sx()),float(dpi_.sy()));
  TextPainter text(g);
  // Compact 60x48 vehicle cameo grid. Passenger icons use a smaller nested
  // 44x36 raster, and are never drawn while the panel is folded.
  const int fx=2,fy=height_-ButtonW-1;
  box(g,float(fx),float(fy),ButtonW-2,ButtonW-2,Color(255,47,55,66));
  outline(g,fx,fy,ButtonW-2,ButtonW-2,Color(255,159,165,175));
  text.label(folded_?L"▸":L"◂",float(fx+5),float(fy+2),17,
        Color(255,230,222,147),true);
  if(folded_)return;
  int bx=ButtonW+4,by=Pad-2;
  const int slotCount=slots(),columns=panelmetrics::cols(slotCount),
    rowCount=panelmetrics::rows(slotCount),pageCount=pages();
  int gw=Pad*2+columns*CellW+(columns-1)*Gap;
  int gh=Pad*2+rowCount*CellH+(rowCount-1)*Gap;
  box(g,float(bx),float(by),float(gw),float(gh),Color(255,11,14,18));
  outline(g,bx,by,gw,gh,Color(255,127,135,146));
  const int gx=bx+Pad,gy=by+Pad;
  for(int slot=0;slot<slotCount;++slot){
   int col=slot%columns,row=slot/columns;
   const int x=gx+col*(CellW+Gap),y=gy+row*(CellH+Gap);
   box(g,float(x),float(y),CellW,CellH,Color(255,37,42,50));
   if(model_.selected==1){
    if(slot==1){ // MO's second info tile, no pseudo-cameo.
     const auto&u=model_.single;
     const int hp=std::max(0,u.health),maxHP=std::max(1,u.strength);
     text.label(L"HP "+std::to_wstring(hp),float(x+4),float(y+2),10,Color(255,238,246,247),true);
     box(g,float(x+4),float(y+20),52,5,Color(255,73,74,80));
     box(g,float(x+4),float(y+20),52*std::clamp(float(hp)/maxHP,0.f,1.f),5,
         hp<maxHP/3?Color(255,230,81,72):Color(255,95,203,105));
     text.label(u.level>=2?L"精英":u.level?L"老兵":L"普通",float(x+3),float(y+29),10,
           Color(255,231,211,126));
    }else if(slot==0){
     const auto&u=model_.single;
     cameo(g,text,u.type,u.kind,x,y,u.name);
    }else{ // Passenger Cameos are visible whenever the whole panel is expanded.
     const auto&u=model_.passenger[page_*panelmetrics::CargoPerPage+slot-2];
     cameo(g,text,u.type,u.kind,
       x+(CellW-panelmetrics::PassengerCameoW)/2,
       y+(CellH-panelmetrics::PassengerCameoH)/2,u.name,
       panelmetrics::PassengerCameoW,panelmetrics::PassengerCameoH);
    }
   }else{
    const auto&u=model_.groups[page_*9+slot];
    cameo(g,text,u.type,u.kind,x,y,u.name);
    if(u.count>1){
     const std::wstring n=L"x"+std::to_wstring(u.count);
     const int badgeW=std::min(41,12+int(n.size())*7);
     box(g,float(x+CellW-badgeW),float(y+CellH-17),float(badgeW),16,Color(235,12,12,15));
     text.label(n,float(x+CellW-badgeW+3),float(y+CellH-17),12,Color(255,255,241,187),true);
    }
   }
   outline(g,x,y,CellW,CellH,slot==focused_?Color(255,242,220,115):Color(255,89,97,107));
  }
  int footer=by+gh+2;
  // The old "i" details footer repeated information already shown in the
  // HP tile and did not explain cargo. The +/− action now controls cargo
  // rows directly; no redundant footer is reserved.
  if(pageCount>1){
   box(g,float(bx),float(footer),float(gw),20,Color(255,26,30,39));
   text.label(L"◀",float(bx+5),float(footer+1),12,Color(255,230,220,143),true);
   text.label(std::to_wstring(page_+1)+L"/"+std::to_wstring(pageCount),
         float(bx+gw/2-9),float(footer+3),10,Color(255,239,242,245));
   text.label(L"▶",float(bx+gw-22),float(footer+1),12,Color(255,230,220,143),true);
  }
  int my=footer+(pageCount>1?22:0);
  const auto modeButton=[&](int i,const wchar_t*label,bool chosen,bool mag,bool enabled){
   const int x=bx+i*(panelmetrics::ModeW+panelmetrics::ModeGap);
   const Color bg=!enabled?Color(255,34,38,44):mag?(chosen?Color(255,77,130,151):Color(255,42,72,89)):
      (chosen?Color(255,73,92,108):Color(255,45,52,63));
   const Color border=!enabled?Color(255,70,75,82):mag?(chosen?Color(255,184,230,242):Color(255,100,149,168)):
      (chosen?Color(255,191,221,235):Color(255,103,113,126));
   box(g,float(x),float(my),panelmetrics::ModeW,panelmetrics::ModeH,bg);
   outline(g,x,my,panelmetrics::ModeW,panelmetrics::ModeH,border);
   const int chars=int(std::wstring(label).size());
   text.label(label,float(x+(panelmetrics::ModeW-chars*11)/2),float(my+4),11,
      enabled?Color(255,234,244,249):Color(255,117,123,132),chosen);
  };
  if(showUnitModes()){
   const wchar_t*labels[]={L"攻击",L"警戒",L"区域警戒",L"无害"};
   for(int i=0;i<4;++i)modeButton(i,labels[i],unitMode_==i&&buttonAllowed(0,i),false,modeReady_&&buttonAllowed(0,i));
   my+=panelmetrics::ModePitch;
  }
  if(showMagModes()){
   const wchar_t*labels[]={L"正常",L"无限吸",L"自动砸",L"组合"};
   for(int i=0;i<4;++i)modeButton(i,labels[i],magnetronMode_==i&&buttonAllowed(1,i),true,modeReady_&&buttonAllowed(1,i));
   my+=panelmetrics::ModePitch;
  }
  if(showASWModes()){const wchar_t*labels[]={L"正常",L"远距反潜"};for(int i=0;i<2;++i)modeButton(i,labels[i],aswMode_==i&&buttonAllowed(2,i),true,modeReady_&&buttonAllowed(2,i));my+=panelmetrics::ModePitch;}
  if(showDolphinModes()){const wchar_t*labels[]={L"正常",L"自动穿刺",L"向前"};for(int i=0;i<3;++i)modeButton(i,labels[i],dolphinMode_==i&&buttonAllowed(3,i),true,modeReady_&&buttonAllowed(3,i));}
 }
 void invalidate(){
  paintBuffer_.valid=false;
  if(window_)InvalidateRect(window_,nullptr,FALSE);
 }
 void click(int x,int y,bool right=false){
  const int oldPage=page_,oldFocus=focused_;
  if(x<ButtonW+3){
   const int foldY=height_-ButtonW-1;
   // The single fold control collapses the whole panel, including cargo.
   if(y>=foldY&&y<foldY+ButtonW-2){
    folded_=!folded_;page_=0;focused_=-1;invalidate();
   }
   return;
  }
  if(folded_)return;
  int bx=ButtonW+4,by=Pad-2;
  const int gh=Pad*2+rows()*CellH+(rows()-1)*Gap;
  int footer=by+gh+2;
  const int modeTop=footer+(pages()>1?22:0);
  if(modeHeight()&&y>=modeTop){
   const auto hit=panelmetrics::modeHit(x,y,bx,modeTop,showUnitModes(),showMagModes(),showASWModes(),showDolphinModes());
   if(!right&&modeInputReady_&&buttonAllowed(hit.row,hit.index)){
    if(hit.row==0&&hit.index>=0&&unitChanged_)unitChanged_(hit.index);
    else if(hit.row==1&&hit.index>=0&&magnetronChanged_)magnetronChanged_(hit.index);
    else if(hit.row==2&&hit.index>=0&&aswChanged_)aswChanged_(hit.index);
    else if(hit.row==3&&hit.index>=0&&dolphinChanged_)dolphinChanged_(hit.index);
   }
   return; // Gaps/disabled buttons never leak into pagination or grid.
  }
  if(pages()>1&&y>=footer&&y<footer+20){
   if(x<bx+40)page_=(page_+pages()-1)%pages();
   else if(x>bx+Pad*2+cols()*CellW+(cols()-1)*Gap-42)page_=(page_+1)%pages();
   focused_=-1;
  }else{
   const int gx=bx+Pad,gy=by+Pad;
   if(x>=gx&&y>=gy){
    int c=(x-gx)/(CellW+Gap),row=(y-gy)/(CellH+Gap);
    int cell=row*cols()+c;
    if(c<cols()&&cell>=0&&cell<slots()&&
       (x-gx)%(CellW+Gap)<CellW&&(y-gy)%(CellH+Gap)<CellH)
     focused_=cell; // visual focus only: no game selection or cargo command
   }
  }
  if(page_!=oldPage||focused_!=oldFocus)invalidate();
 }
 void wheel(int delta){
  if(!delta||folded_||pages()<2)return;
  page_=(page_+(delta>0?pages()-1:1))%pages();
  invalidate();
 }
 static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
  auto*self=reinterpret_cast<Panel*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(msg==WM_NCCREATE){
   auto*cs=reinterpret_cast<CREATESTRUCTW*>(lp);
   SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
   return TRUE;
  }
  if(msg==WM_NCDESTROY&&self){
   self->paintBuffer_.reset();
   if(self->window_==w)self->window_=nullptr;
   SetWindowLongPtrW(w,GWLP_USERDATA,0);
  }
  if(self&&(msg==WM_THEMECHANGED||msg==WM_SYSCOLORCHANGE||msg==WM_SETTINGCHANGE||
            msg==WM_FONTCHANGE||msg==WM_DISPLAYCHANGE||msg==WM_DPICHANGED))self->invalidate();
  if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
  if(msg==WM_ERASEBKGND)return TRUE;
  if(msg==WM_LBUTTONDOWN){if(self)self->click(self->dpi_.hitX(short(LOWORD(lp))),self->dpi_.hitY(short(HIWORD(lp))));return 0;}
  if(msg==WM_RBUTTONDOWN){if(self)self->click(self->dpi_.hitX(short(LOWORD(lp))),self->dpi_.hitY(short(HIWORD(lp))),true);return 0;}
  if(msg==WM_MOUSEWHEEL){if(self)self->wheel(GET_WHEEL_DELTA_WPARAM(wp));return 0;}
  if(msg==WM_PAINT){
   PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);
   if(self&&dc){
    RECT r{};GetClientRect(w,&r);int cw=r.right,ch=r.bottom;
    if(cw>0&&ch>0){
     if(self->paintBuffer_.ensure(dc,cw,ch)){
      HDC mem=self->paintBuffer_.dc;
      if(!self->paintBuffer_.valid){
       {Gdiplus::Graphics g(mem);self->paint(g);}
       self->paintBuffer_.valid=true;
      }
      if(!BitBlt(dc,0,0,cw,ch,mem,0,0,SRCCOPY)){
       self->paintBuffer_.valid=false;
       Gdiplus::Graphics g(dc);self->paint(g);
      }
     }else{
      // A failed resize must not blit a stale, incorrectly sized surface.
      Gdiplus::Graphics g(dc);self->paint(g);
     }
    }
   }
   EndPaint(w,&ps);return 0;
  }
  return DefWindowProcW(w,msg,wp,lp);
 }
 bool ensure(){
  if(window_)return true;
  WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;
  wc.lpszClassName=L"RA2ToolboxUnitInfoPanel01";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
  window_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
   wc.lpszClassName,L"",WS_POPUP,0,0,pixelW_,pixelH_,nullptr,nullptr,wc.hInstance,this);
  if(!window_)return false;
  SetLayeredWindowAttributes(window_,0,242,LWA_ALPHA);
  return true;
 }
public:
 void modePermissions(bool attack,bool infinite,bool drop,bool asw,bool dolphin=false){if(attackEnabled_!=attack||infiniteEnabled_!=infinite||dropEnabled_!=drop||aswEnabled_!=asw||dolphinEnabled_!=dolphin){attackEnabled_=attack;infiniteEnabled_=infinite;dropEnabled_=drop;aswEnabled_=asw;dolphinEnabled_=dolphin;invalidate();}}
 void unitMode(int mode,void(*changed)(int)){
  const bool change=unitMode_!=mode||unitChanged_!=changed;unitMode_=mode;unitChanged_=changed;
  if(change)invalidate();
 }
 void dolphinMode(int mode,void(*changed)(int)){const bool dirty=mode!=dolphinMode_||changed!=dolphinChanged_;dolphinMode_=mode;dolphinChanged_=changed;if(dirty)invalidate();}
 void aswMode(int mode,void(*changed)(int)){const bool dirty=mode!=aswMode_||changed!=aswChanged_;aswMode_=mode;aswChanged_=changed;if(dirty)invalidate();}
 void magnetronMode(int mode,void(*changed)(int)){magnetronChanged_=changed;mode=std::clamp(mode,int(unitmodes::Hidden),int(unitmodes::Combined));if(mode!=magnetronMode_){magnetronMode_=mode;invalidate();}}
 bool needsCameoResources(DWORD now,uint32_t match)const{
  if(!match||model_.match!=match||!lastGoodAt_||DWORD(now-lastGoodAt_)>=550||folded_||model_.selected<=0||model_.groupCount<=0)return false;
  const auto&assets=hostcameo::manager();
  if(model_.selected==1){
   if(assets.needsResources(model_.single.type,now))return true;
   const int first=std::max(0,page_)*panelmetrics::CargoPerPage;
   for(int i=first;i<std::min(model_.passengerCount,first+panelmetrics::CargoPerPage);++i)if(assets.needsResources(model_.passenger[i].type,now))return true;
  }else{
   const int first=std::max(0,page_)*9;
   for(int i=first;i<std::min(model_.groupCount,first+9);++i)if(assets.needsResources(model_.groups[i].type,now))return true;
  }
  return false;
 }
 void refreshCameos(const external::unitpanel::Model&model,
        std::shared_ptr<const external::ProcessConnection> connection,
        const worldframe::Token&source,DWORD now,void(*renewResources)()){
  auto&assets=hostcameo::manager();
  if(!source||source->key.match!=model.match)return;
  assets.identity(std::move(connection),model.match,source->key.scenario,source->key.cells);assets.poll(now);
  // Read immutable metadata from the already pinned tactical source. No
  // new process reads, no change to the wire layout, no localized name guess.
  auto observe=[&](uint32_t type){
   char id[24]{};
   if(type>=0x10000&&type<0x7fffffe8u&&source->read(type+0x24,id,23)&&id[0])
    assets.observeType(type,id);
  };
  for(int i=0;i<model.groupCount;++i)observe(model.groups[i].type);
  if(model.selected==1){observe(model.single.type);for(int i=0;i<model.passengerCount;++i)observe(model.passenger[i].type);}
  if(cameoRevision_!=assets.revision()){cameoRevision_=assets.revision();invalidate();}
  if(folded_||model.selected<=0||model.groupCount<=0)return;
  // The producer's lease is 250ms; pending decode retries wait 500ms or more.
  // Renew from the visible panel independently of the worker/request gate.
  bool needed=false;
  if(model.selected==1){
   needed=assets.needsResources(model.single.type,now);
   const int first=std::max(0,page_)*panelmetrics::CargoPerPage;
   for(int i=first;i<std::min(model.passengerCount,first+panelmetrics::CargoPerPage);++i)needed|=assets.needsResources(model.passenger[i].type,now);
  }else{
   const int first=std::max(0,page_)*9;
   for(int i=first;i<std::min(model.groupCount,first+9);++i)needed|=assets.needsResources(model.groups[i].type,now);
  }
  if(needed&&renewResources)renewResources();
  // Visible page first; one miss in flight, no time-based artificial delay
  // after successful loading. No synchronous fallback on the caller.
  if(model.selected==1){
   if(assets.request(model.single.type,now))return;
   const int first=std::max(0,page_)*panelmetrics::CargoPerPage;
   for(int i=first;i<std::min(model.passengerCount,first+panelmetrics::CargoPerPage);++i)
    if(assets.request(model.passenger[i].type,now))return;
  }else{
   const int first=std::max(0,page_)*9;
   for(int i=first;i<std::min(model.groupCount,first+9);++i)
    if(assets.request(model.groups[i].type,now))return;
  }
 }
 void hide(){lastGoodAt_=0;modeReady_=modeInputReady_=false;if(window_&&IsWindowVisible(window_))ShowWindow(window_,SW_HIDE);}
 void miss(uint32_t match=0){modeInputReady_=false;if((!match||match==model_.match)&&lastGoodAt_&&DWORD(GetTickCount()-lastGoodAt_)<550)return;hide();}
 void destroy(){if(window_){DestroyWindow(window_);window_=nullptr;}paintBuffer_.reset();hostcameo::manager().retire();model_={};signature_=0;}
 void update(const external::unitpanel::Model&model,int x,int bottom,int availableWidth,int availableHeight,overlaydpi::Scale monitorDpi,bool modeInputReady=true,bool modeDisplayReady=true){
  if(model.selected==0){hide();return;} // confirmed empty, not a transient read miss
  const int available=monitorDpi.fitWidth(availableWidth);
  if(model.selected<0||model.groupCount<=0||available<150||availableHeight<=0){miss();return;}
  if(!ensure())return;
  lastGoodAt_=GetTickCount();
  const bool room=available>=panelmetrics::ModeRowsWidth;
  modeInputReady_=modeInputReady;
  if(modeReady_!=modeDisplayReady||room!=modeRoom_){modeReady_=modeDisplayReady;modeRoom_=room;invalidate();}
  const uint64_t key=model.visualSignature();
  const bool differentUnit=model_.match!=model.match||model_.selected!=model.selected||
    (model.selected==1&&model_.single.id!=model.single.id);
  if(differentUnit){page_=0;focused_=-1;invalidate();}
  if(key!=signature_){model_=model;signature_=key;invalidate();}
  const int clamped=external::unitpanel::clampPage(page_,entries(),perPage());
  if(page_!=clamped){page_=clamped;invalidate();}
  // The same DPI is used for layout, rendering and inverse mouse hit-tests.
  // The battlefield anchor is a preconverted client/screen point, not a DIP.
  const int newWidth=wantedWidth(),newHeight=wantedHeight();
  const auto dpi=overlaydpi::fitPanel(monitorDpi,newWidth,newHeight,availableWidth,availableHeight);
  const int newPixelW=dpi.width(newWidth),newPixelH=dpi.height(newHeight);
  if(newPixelW>availableWidth||newPixelH>availableHeight){hide();return;}
  if(newWidth!=width_||newHeight!=height_||dpi_!=dpi||pixelW_!=newPixelW||pixelH_!=newPixelH){
   width_=newWidth;height_=newHeight;pixelW_=newPixelW;pixelH_=newPixelH;dpi_=dpi;invalidate();
  }
  // Preserve game focus and never turn the panel into a gameplay click.
  RECT last{};const bool visible=IsWindowVisible(window_)!=FALSE;
  const bool same=visible&&GetWindowRect(window_,&last)&&last.left==x&&
    last.top==bottom-pixelH_&&last.right-last.left==pixelW_&&last.bottom-last.top==pixelH_;
  if(!same)overlaystack::place(window_,overlaystack::Layer::UnitPanel,
    x,bottom-pixelH_,pixelW_,pixelH_,SWP_NOACTIVATE|SWP_SHOWWINDOW);
 }
};
inline Panel panel;
} // namespace unitpanelhost
