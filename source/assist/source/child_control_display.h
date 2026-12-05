#pragma once
// Independent child selection. Original mobile DrawHealthBar geometry and
// resident SHP resources; never touch CurrentObjects or native Selected flags.
// VERA20k 3d42426b: ui_overlays.rs 1050..1055, 1320..1393;
// procedural_drawing_oracle/unit_health.meta.json (6F64A0).
namespace childdisplay {
namespace nf=external::nativefeedback;
using Ref=external::childoverlay::Ref;
struct Raster {int x=0,y=0,w=0,h=0;std::shared_ptr<const std::vector<uint32_t>> pixels;};
struct Bar {int x=0,y=0,w=0,h=0,sourceW=0,sourceH=0;std::shared_ptr<const std::vector<uint32_t>> pixels;
 bool operator==(const Bar&b)const{return x==b.x&&y==b.y&&w==b.w&&h==b.h&&sourceW==b.sourceW&&sourceH==b.sourceH&&pixels==b.pixels;}
};
struct Drawing {
 std::vector<Bar> bars;std::vector<nf::Stroke> lines;std::vector<nf::Primitive> bands;nf::Rect clip;
 bool empty()const{return bars.empty()&&lines.empty()&&bands.empty();}
 bool operator==(const Drawing&b)const{return bars==b.bars&&lines==b.lines&&bands==b.bands&&clip.x==b.clip.x&&clip.y==b.clip.y&&clip.w==b.clip.w&&clip.h==b.clip.h;}
};
static std::vector<Ref> selected;
static std::vector<uint32_t> ordered;
static uint32_t selectionMatch=0,selectionHouse=0,selectionPid=0,feedbackTarget=0,feedbackID=0;
static int feedbackFrame=-1;
static uint32_t selectionRevision=0;
static void childDisplayChanged(){if(!++selectionRevision)++selectionRevision;}
static bool dragging=false;
static pointerinput::Intent dragStart{};
static uint32_t dragGeneration=0;
static void endDrag(){dragging=false;}
static void clear(){
 if(!selected.empty()||feedbackTarget)childDisplayChanged();
 selected.clear();ordered.clear();selectionMatch=selectionHouse=selectionPid=feedbackTarget=feedbackID=0;
 feedbackFrame=-1;endDrag();
}
static void beginDrag(const pointerinput::Intent&i,uint32_t generation){dragStart=i;dragGeneration=generation;dragging=true;}
static void capture(const pointerinput::Mailbox&b){
 clear();selectionMatch=b.intent.match;selectionHouse=b.intent.house;selectionPid=pid;
 const int n=std::clamp(b.accepted,0,pointerinput::ChildSelectionCapacity);
 for(int i=0;i<n;++i)if(b.sourceTokens[i]&&b.sourceTokens[i+pointerinput::ChildSelectionCapacity])
  selected.push_back({b.sourceTokens[i],b.sourceTokens[i+pointerinput::ChildSelectionCapacity]});
 childDisplayChanged();
}
static void order(const pointerinput::Mailbox&b,int frame){
 if(selectionMatch!=b.intent.match||selectionHouse!=b.intent.house||selectionPid!=pid)return;
 feedbackTarget=b.sourceTokens[0];feedbackID=b.sourceTokens[1];feedbackFrame=frame;
 ordered.clear();for(int i=0;i<std::clamp(b.accepted,0,pointerinput::ChildSelectionCapacity);++i)ordered.push_back(b.sourceTokens[2+i]);
 childDisplayChanged();
}
static void configure(external::presentation::Options&options){
 if(!extra.childControlExperiment||selectionPid!=pid||selectionMatch!=commandMatch()||selected.empty())return;
 auto&request=options.children;
 request.match=selectionMatch;request.house=selectionHouse;request.revision=selectionRevision;
 request.count=uint32_t(selected.size());std::copy(selected.begin(),selected.end(),request.selected.begin());
 request.target=feedbackTarget;request.targetId=feedbackID;request.orderFrame=feedbackFrame;
 request.orderedCount=uint32_t(ordered.size());std::copy(ordered.begin(),ordered.end(),request.ordered.begin());
}
static bool read(uint32_t at,void*out,size_t bytes){return nf::range(at,bytes)&&externalReader.readFresh(at,out,bytes);}
struct Assets {
 uint32_t process=0,epoch=0;bool ready=false;DWORD attemptedAt=0;bool attempted=false;
 external::voxel::Image backgrounds[2],fills[3];
 Raster bars[2][3][18];
 void clear(){*this={};}
 bool prepare(uint32_t p,uint32_t m){
  if(process!=p||epoch!=m){clear();process=p;epoch=m;}
  if(ready)return true;
  const DWORD now=GetTickCount();
  if(attempted&&DWORD(now-attemptedAt)<250)return false;
  attempted=true;attemptedAt=now;
  uint32_t border=0,pips=0,convert=0,table=0,bpp=0;int shades=0;
  std::array<int,6> fmt{};
  if(!read(0xAC1478,&border,4)||!read(0xAC147C,&pips,4)||!read(0x87F6C4,&convert,4)||
     !nf::range(convert,0x174)||!read(convert+4,&bpp,4)||bpp!=2||
     !read(convert+0x16C,&shades,4)||shades!=53||!read(convert+0x170,&table,4)||
     !nf::range(table,size_t(shades)*512)||!read(0x8A0DD0,fmt.data(),sizeof fmt))return false;
  const bool rgb555=fmt==std::array<int,6>{{10,3,0,3,5,3}};
  if(!rgb555&&fmt!=std::array<int,6>{{11,3,0,3,5,2}})return false;
  // Native plain 53-shade Convert, brightness=1000, A=127. This is row 26,
  // not the full-intensity palette; transparent index 0 remains transparent.
  std::array<uint16_t,256> raw{};std::array<uint32_t,256> colors{};
  if(!read(table+26*512,raw.data(),sizeof raw))return false;
  for(unsigned i=1;i<256;++i){unsigned v=raw[i];colors[i]=0xff000000u|(((v>>fmt[0])<<fmt[1]&255u)<<16)|(((v>>fmt[4])<<fmt[5]&255u)<<8)|((v>>fmt[2])<<fmt[3]&255u);}
  for(int i=0;i<2;++i)if(!external::voxel::sprite(read,border,colors,backgrounds[i],i,nullptr,255))return false;
  for(int i=0;i<3;++i)if(!external::voxel::sprite(read,pips,colors,fills[i],16+i,nullptr,255))return false;
  for(const auto&im:backgrounds)if(im.width>128||im.height>32)return false;
  for(const auto&im:fills)if(im.width>16||im.height>16)return false;
  ready=true;return true;
 }
 const Raster& bar(bool infantry,int color,int filled){
  auto&r=bars[infantry?1:0][color][filled];if(r.pixels)return r;
  const auto&bg=backgrounds[infantry?1:0];const auto&pip=fills[color];
  const int bx=infantry?11:1,by=infantry?-25:-26,px=infantry?-5:-15,py=infantry?-24:-25;
  const int l=std::min(bx+bg.x,px+pip.x),t=std::min(by+bg.y,py+pip.y);
  const int rr=std::max(bx+bg.x+bg.width,px+2*(filled-1)+pip.x+pip.width);
  const int bb=std::max(by+bg.y+bg.height,py+pip.y+pip.height);
  nf::Canvas c;if(!c.reset(rr-l,bb-t))return r;
  auto stamp=[&](const external::voxel::Image&i,int x,int y){for(int yy=0;yy<i.height;++yy)for(int xx=0;xx<i.width;++xx){const auto pixel=i.pixels[size_t(yy)*i.width+xx];if(pixel>>24)c.dot(x+i.x-l+xx,y+i.y-t+yy,pixel);}};
  stamp(bg,bx,by);for(int n=0;n<filled;++n)stamp(pip,px+2*n,py);
  r={l,t,c.width,c.height,std::make_shared<const std::vector<uint32_t>>(std::move(c.pixels))};return r;
 }
};
static Assets art;
static Drawing drawing(const nativeviewhost::Transform&transform,const worldframe::ViewportFrame*viewport){
 Drawing out;
 if(!extra.childControlExperiment||!shared||!enabled){clear();return out;}
 const uint32_t epoch=commandMatch();
 if(selectionMatch&&((epoch&&selectionMatch!=epoch)||selectionPid!=pid)){clear();return out;}
 if(!foregroundGame()||snap.chat||!commandFresh(GetTickCount())||!epoch){endDrag();return out;}
 if(dragging){
  if(dragStart.match!=epoch||dragGeneration!=transform.generation||dragStart.inputSerial!=gameinput::pointerCancelSerial(hook)||!(GetAsyncKeyState(VK_XBUTTON1)&0x8000)){endDrag();}
  else {POINT cursor{};RECT client{};if(GetCursorPos(&cursor)&&ScreenToClient(game,&cursor)&&GetClientRect(game,&client)&&client.right>0&&client.bottom>0&&snap.width>0&&snap.height>0){
   const int x=int(int64_t(cursor.x)*snap.width/client.right),y=int(int64_t(cursor.y)*snap.height/client.bottom);
   nf::Band band{true,{dragStart.x,dragStart.y,x,y}};
   const auto clip=nativeviewhost::clip(transform,snap.width,snap.height);
   // The existing native band raster uses a white one-pixel strip.
   auto strips=nf::bandStrips(band,{0,0,snap.width,snap.height},1.,1.);
   for(auto q:strips){q=nf::intersect(q,{clip.x,clip.y,clip.w,clip.h});if(q.valid())out.bands.push_back({q,0xffffffffu});}
  }}
 }
 if(selected.empty()||!viewport||!viewport->display.visible()||!viewport->view.valid()||
    viewport->view.transform!=transform||viewport->world.match!=epoch)return out;
 if(viewport->view.house!=selectionHouse){clear();return out;}
 const auto&sample=viewport->children;
 if(sample.match!=epoch||sample.house!=selectionHouse||sample.revision!=selectionRevision||
    sample.frame<0||sample.frame>viewport->view.frame||sample.count>sample.memberCount||
    sample.memberCount>selected.size())return out;
 const auto members=sample.members.begin()+sample.memberCount;
 if(sample.memberCount!=selected.size()){
  selected.erase(std::remove_if(selected.begin(),selected.end(),[&](const Ref&ref){
   return std::find(sample.members.begin(),members,ref.id)==members;
  }),selected.end());
 }
 if(!sample.count)return out;
 const bool barsReady=art.prepare(pid,epoch);
 const auto rect=viewport->view.physical();
 if(!nativeviewportprojection::valid(rect))return out;
 out.clip={rect.x,rect.y,rect.w,rect.h};
 const auto logical=transform.active?transform.logical:rect;
 const double sx=double(rect.w)/logical.w,sy=double(rect.h)/logical.h;
 const auto&v=viewport->view;
 external::Projection projection{v.cameraX,v.cameraY,logical.w,logical.h,sample.zScale};
 const bool endpoint=sample.lineColor&&feedbackFrame>=0&&v.frame>=feedbackFrame&&v.frame-feedbackFrame<25;
 const double tx=sample.endpointX-v.cameraX,ty=sample.endpointY-v.cameraY;
 for(unsigned n=0;n<sample.count;++n){
  const auto&a=sample.units[n];int x=0,y=0;
  if(!external::project(projection,a.x,a.y,a.z,x,y))continue;
  if(barsReady&&a.filled>=1&&a.filled<=(a.infantry?8:17)&&a.color<=2){
   const auto&r=art.bar(a.infantry!=0,a.color,a.filled);
   if(r.pixels){
    const int l=rect.x+int(std::floor((x+r.x)*sx)),t=rect.y+int(std::floor((y+a.delta+r.y)*sy));
    const int rr=rect.x+int(std::ceil((x+r.x+r.w)*sx)),bb=rect.y+int(std::ceil((y+a.delta+r.h)*sy));
    if(nf::intersect({l,t,rr-l,bb-t},{rect.x,rect.y,rect.w,rect.h}).valid())out.bars.push_back({l,t,rr-l,bb-t,r.w,r.h,r.pixels});
   }
  }
  if(endpoint&&a.order){
   double x0=x*sx,y0=y*sy,x1=tx*sx,y1=ty*sy;
   if(nf::clipStroke(x0,y0,x1,y1,rect.w,rect.h))out.lines.push_back({rect.x+int(std::lround(x0)),rect.y+int(std::lround(y0)),rect.x+int(std::lround(x1)),rect.y+int(std::lround(y1)),sample.lineColor});
  }
 }
 return out;
}
template<class Include>static void bounds(const Drawing&d,Include include){
 for(const auto&b:d.bars)include(b.x,b.y,b.w,b.h);
 for(const auto&p:d.bands)include(p.rect.x,p.rect.y,p.rect.w,p.rect.h);
 for(const auto&l:d.lines)include(std::min(l.x0,l.x1)-2,std::min(l.y0,l.y1)-2,std::abs(l.x1-l.x0)+5,std::abs(l.y1-l.y0)+5);
}
static void draw(Gdiplus::Graphics&g,const Drawing&d){
 if(d.empty())return;
 auto state=g.Save();if(d.clip.valid())g.SetClip(Gdiplus::Rect(d.clip.x,d.clip.y,d.clip.w,d.clip.h),Gdiplus::CombineModeIntersect);g.SetSmoothingMode(Gdiplus::SmoothingModeNone);g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
 for(const auto&l:d.lines){Gdiplus::Pen p(Gdiplus::Color(l.color),1.f);Gdiplus::SolidBrush b{Gdiplus::Color(l.color)};g.DrawLine(&p,l.x0,l.y0,l.x1,l.y1);g.FillRectangle(&b,l.x0-1,l.y0-1,3,3);g.FillRectangle(&b,l.x1-1,l.y1-1,3,3);}
 for(const auto&b:d.bars){
  // Raster dimensions are retained independently of viewport scaling.
  if(!b.pixels||b.w<1||b.h<1)continue;
  Gdiplus::Bitmap image(b.sourceW,b.sourceH,b.sourceW*4,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(const_cast<uint32_t*>(b.pixels->data())));
  g.DrawImage(&image,Gdiplus::Rect(b.x,b.y,b.w,b.h),0,0,b.sourceW,b.sourceH,Gdiplus::UnitPixel);
 }
 for(const auto&p:d.bands){Gdiplus::SolidBrush b{Gdiplus::Color(p.color)};g.FillRectangle(&b,p.rect.x,p.rect.y,p.rect.w,p.rect.h);}
 g.Restore(state);
}
}
