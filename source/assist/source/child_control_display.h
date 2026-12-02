#pragma once
// Independent child selection. Original mobile DrawHealthBar geometry and
// resident SHP resources; never touch CurrentObjects or native Selected flags.
// VERA20k 3d42426b: ui_overlays.rs 1050..1055, 1320..1393;
// procedural_drawing_oracle/unit_health.meta.json (6F64A0).
namespace childdisplay {
namespace nf=external::nativefeedback;
struct Ref {uint32_t id=0,pointer=0;DWORD failedAt=0;bool failed=false;};
struct Actor {Ref ref;int x=0,y=0,z=0,hp=0,strength=0,delta=0,kind=0;DWORD observedAt=0;};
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
static std::vector<Actor> actors;
static std::vector<uint32_t> ordered;
static uint32_t selectionMatch=0,selectionHouse=0,selectionPid=0,feedbackTarget=0,feedbackID=0;
static int feedbackFrame=-1;
static DWORD sampledAt=0,metadataAt=0,typeCacheAt=0;
static bool metadataReady=false,typeCacheReady=false;
struct TypeInfo{int strength=0,delta=0;};
static std::map<uint32_t,TypeInfo> typeCache;
static bool dragging=false;
static pointerinput::Intent dragStart{};
static uint32_t dragGeneration=0;
static void endDrag(){dragging=false;}
static void clear(){
 selected.clear();actors.clear();ordered.clear();selectionMatch=selectionHouse=selectionPid=feedbackTarget=feedbackID=0;feedbackFrame=-1;sampledAt=metadataAt=typeCacheAt=0;metadataReady=typeCacheReady=false;typeCache.clear();endDrag();
}
static void beginDrag(const pointerinput::Intent&i,uint32_t generation){dragStart=i;dragGeneration=generation;dragging=true;}
static void capture(const pointerinput::Mailbox&b){
 clear();selectionMatch=b.intent.match;selectionHouse=b.intent.house;selectionPid=pid;
 const int n=std::clamp(b.accepted,0,pointerinput::ChildSelectionCapacity);
 for(int i=0;i<n;++i)if(b.sourceTokens[i]&&b.sourceTokens[i+pointerinput::ChildSelectionCapacity])
  selected.push_back({b.sourceTokens[i],b.sourceTokens[i+pointerinput::ChildSelectionCapacity]});
}
static void order(const pointerinput::Mailbox&b,int frame){
 if(selectionMatch!=b.intent.match||selectionHouse!=b.intent.house||selectionPid!=pid)return;
 feedbackTarget=b.sourceTokens[0];feedbackID=b.sourceTokens[1];feedbackFrame=frame;
 ordered.clear();for(int i=0;i<std::clamp(b.accepted,0,pointerinput::ChildSelectionCapacity);++i)ordered.push_back(b.sourceTokens[2+i]);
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
static double yellow=.5,red=.25,zscale=external::Projection{}.zScale;
static int nativeRect[4]{};
// Keep only a short-lived visual observation on a failed read; a successfully
// read dead/reused object is removed immediately. No retained data is used by Runtime.
static constexpr DWORD DisplayGraceMs=100, UnreadableRefExpiryMs=1000;
static void sample(DWORD now){
 // Small cohorts can follow the high-refresh overlay without multiplying
 // full-roster work. Large groups retain a bounded observation cadence.
 const DWORD interval=selected.size()<=8?6:selected.size()<=16?12:selected.size()<=32?20:33;
 if(sampledAt&&DWORD(now-sampledAt)<interval)return;
 sampledAt=now;
 auto expire=[&](){actors.erase(std::remove_if(actors.begin(),actors.end(),[&](const Actor&a){return DWORD(now-a.observedAt)>DisplayGraceMs;}),actors.end());};
 uint32_t house=0,rules=0;double conditions[2]{};int rect[4]{};
 if(!read(0xA83D4C,&house,4)){expire();return;}
 if(house!=selectionHouse){clear();return;}
 // Rules and projection geometry change much less frequently than position.
 // Refresh transactionally; an unsuccessful refresh does not publish partial
 // metadata or renew the lifetime of the previous successful observation.
 if(!metadataReady||DWORD(now-metadataAt)>=100){
  if(!read(0x8871E0,&rules,4)||!nf::range(rules,0x1710)||!read(rules+0x1700,conditions,sizeof conditions)||
     !std::isfinite(conditions[0])||!std::isfinite(conditions[1])||conditions[1]<0||conditions[0]>1||conditions[1]>conditions[0]||
     !read(0x886FA0,rect,sizeof rect)||rect[2]<=0||rect[3]<=0){expire();return;}
  memcpy(nativeRect,rect,sizeof rect);
  yellow=conditions[0];red=conditions[1];zscale=external::projectionZScale(read);
  metadataAt=now;metadataReady=true;
 }
 if(!typeCacheReady||DWORD(now-typeCacheAt)>=250){
  typeCache.clear();typeCacheAt=now;typeCacheReady=true;
 }
 // Retain both vector capacities across samples instead of allocating and
 // freeing one cohort buffer at each render cadence.
 static std::vector<Actor> next;next.clear();next.reserve(selected.size());
 auto keep=[&](const Ref&ref){
  for(const auto&a:actors)if(a.ref.id==ref.id&&a.ref.pointer==ref.pointer&&DWORD(now-a.observedAt)<=DisplayGraceMs){next.push_back(a);break;}
 };
 size_t retained=0;
 for(size_t n=0;n<selected.size();++n){
  Ref ref=selected[n];
  // One bounded contiguous selected-object observation, no roster scan.
  std::array<uint8_t,0x6C8> raw{};
  if(!read(ref.pointer,raw.data(),raw.size())){
   if(!ref.failed){ref.failed=true;ref.failedAt=now;}
   selected[retained++]=ref;keep(ref); // unknown read: retain identity, not stale pixels
   continue;
  }
  ref.failed=false;ref.failedAt=0;
  auto word=[&](size_t n){uint32_t v=0;memcpy(&v,raw.data()+n,4);return v;};
  const uint32_t vt=word(0),id=word(0x10),owner=word(0x21C);
  const int kind=vt==0x7E22A4?0:vt==0x7EB058?1:-1;
  if(kind<0||id!=ref.id||owner!=house||int32_t(word(0x6C))<=0||!raw[0x90])continue;
  selected[retained++]=ref;
  if(!word(kind?0x2DC:0x2D4))continue; // temporarily detached, not a selection cancellation
  // Off-map/limbo is not destruction: keep the selection, hide the bar.
  // Native selected objects already have their own bar.
  if(!raw[0x74]||raw[0x81]||raw[0x83])continue;
  uint32_t type=word(kind?0x6C0:0x6C4);
  auto found=typeCache.find(type);
  if(found==typeCache.end()){
   TypeInfo t;
   if(!nf::range(type,0x3E4)||!read(type+0xA0,&t.strength,4)||!read(type+0x3E0,&t.delta,4)){keep(ref);continue;}
   if(t.strength<=0||t.delta<-2048||t.delta>2048)continue;
   found=typeCache.emplace(type,t).first;
  }
  const auto&t=found->second;
  next.push_back({ref,int32_t(word(0x9C)),int32_t(word(0xA0)),int32_t(word(0xA4)),int32_t(word(0x6C)),t.strength,t.delta,kind,now});
 }
 selected.resize(retained);
 actors.swap(next);
}
static Drawing drawing(const nativeviewhost::Transform&transform){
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
 if(selected.empty())return out;
 sample(GetTickCount());
 if(actors.empty())return out;
 const bool barsReady=art.prepare(pid,epoch);
 auto rect=transform.active?transform.physical:nativeviewportprojection::Rect{nativeRect[0],nativeRect[1],nativeRect[2],nativeRect[3]};
 if(!nativeviewportprojection::valid(rect))return out;
 out.clip={rect.x,rect.y,rect.w,rect.h};
 const auto logical=transform.active?transform.logical:rect;
 const double sx=double(rect.w)/logical.w,sy=double(rect.h)/logical.h;
 external::Projection projection{snap.cameraX,snap.cameraY,logical.w,logical.h,zscale};
 const bool showLines=feedbackTarget&&feedbackFrame>=0&&incoming.frame>=feedbackFrame&&incoming.frame-feedbackFrame<25;
 double tx=0,ty=0;uint32_t lineColor=0,verify=0;uint8_t linesEnabled=0;
 external::mainview::View nativeView{};nativeView.cameraX=snap.cameraX;nativeView.cameraY=snap.cameraY;
 const bool endpoint=showLines&&read(0x843108,&linesEnabled,1)&&linesEnabled==1&&
  (!feedbackID||(read(feedbackTarget+0x10,&verify,4)&&verify==feedbackID))&&
  nf::actionPoint(read,feedbackTarget,nativeView,zscale,tx,ty)&&nf::actionColor(read,feedbackID?8:3,lineColor);
 for(const auto&a:actors){
  int x=0,y=0;if(!external::project(projection,a.x,a.y,a.z,x,y))continue;
  const double ratio=double(a.hp)/a.strength;const int max=a.kind==1?8:17;
  const int filled=std::clamp(int(std::min(1.,ratio)*max),1,max),color=ratio<=red?2:ratio<=yellow?1:0;
  if(barsReady){
  const auto&r=art.bar(a.kind==1,color,filled);
  if(r.pixels){
   const int l=rect.x+int(std::floor((x+r.x)*sx)),t=rect.y+int(std::floor((y+a.delta+r.y)*sy));
   const int rr=rect.x+int(std::ceil((x+r.x+r.w)*sx)),bb=rect.y+int(std::ceil((y+a.delta+r.y+r.h)*sy));
   if(nf::intersect({l,t,rr-l,bb-t},{rect.x,rect.y,rect.w,rect.h}).valid())out.bars.push_back({l,t,rr-l,bb-t,r.w,r.h,r.pixels});
  }
  }
  if(endpoint&&std::find(ordered.begin(),ordered.end(),a.ref.id)!=ordered.end()){
   double x0=x*sx,y0=y*sy,x1=tx*sx,y1=ty*sy;
   if(nf::clipStroke(x0,y0,x1,y1,rect.w,rect.h))out.lines.push_back({rect.x+int(std::lround(x0)),rect.y+int(std::lround(y0)),rect.x+int(std::lround(x1)),rect.y+int(std::lround(y1)),lineColor});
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
