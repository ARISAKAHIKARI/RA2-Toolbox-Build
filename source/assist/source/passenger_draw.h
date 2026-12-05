#include "passenger_motion.h"
#include "native_viewport_host.h"
static passengers::Motion passengerMotion;
static worldframe::Token passengerSource;
static std::weak_ptr<const worldframe::Snapshot> passengerAttempt;
static std::vector<external::passengers::Bubble> passengerBubbles;
static uint32_t passengerOptions=0;
static int passengerX=0,passengerY=0,passengerFrame=-1;
static void clearPassengerDisplay(){
 passengerMotion.clear();passengerSource.reset();passengerAttempt.reset();passengerBubbles.clear();
}
struct PassengerVisual {
 uint32_t id=0,color=0;float left=0,top=0,anchor=0;int width=0,height=0;bool danger=false;std::vector<std::wstring> lines;
 bool operator==(const PassengerVisual&o)const{return id==o.id&&color==o.color&&left==o.left&&top==o.top&&width==o.width&&height==o.height&&anchor==o.anchor&&danger==o.danger&&lines==o.lines;}
};
static std::vector<PassengerVisual> passengerView(uint32_t renderNow,const nativeviewhost::Transform&transform,const worldframe::Token&source){
 std::vector<PassengerVisual> out;
 if(!enabled||snap.chat||!source||(!extra.passengerBubbles&&!extra.dangerPassengers)){
  clearPassengerDisplay();return out;
 }
 const uint32_t options=uint32_t(extra.passengerBubbles)|(uint32_t(extra.dangerPassengers)<<1)|
  (uint32_t(extra.passengerOwn)<<2)|(uint32_t(extra.passengerAlways)<<3)|(uint32_t(extra.passengerDangerOnly)<<4);
 if(passengerOptions!=options||(passengerSource&&!source->key.sameWorld(passengerSource->key))){
  clearPassengerDisplay();passengerOptions=options;
 }
 const auto area=nativeviewhost::clip(transform,snap.width-160,snap.height);
 if(passengerAttempt.lock()!=source){
  passengerAttempt=source;
  external::radar::FrameScope scope(externalReader,source->key.match,source,
   worldframe::HostVisualBase|worldframe::HostVisualPassengers|worldframe::HostVisualCombat);
  if(scope){
   auto read=[](uint32_t at,void*out,size_t size){return externalReader.read(at,out,size);};
   const external::Projection projection{snap.cameraX,snap.cameraY,
    transform.active?transform.logical.w:snap.width-160,transform.active?transform.logical.h:snap.height,
    external::projectionZScale(read)};
   auto sample=external::passengers::sampleChecked(read,source->key.house,projection,extra.passengerBubbles,
    extra.dangerPassengers,extra.passengerOwn,extra.passengerAlways,extra.passengerBubbles&&extra.passengerDangerOnly);
   if(sample.complete&&externalReader.worldFrameComplete()){
    passengerBubbles=std::move(sample.bubbles);passengerSource=source;
    passengerX=projection.cameraX;passengerY=projection.cameraY;passengerFrame=externalData->frame;
   }
  }
 }
 if(!passengerSource)return out;
 passengerMotion.projection(transform.generation);
 const auto*anchors=passengerMotion.update(passengerBubbles,passengerSource->key.match,passengerFrame,
  passengerSource->key.tick,renderNow,passengerX,passengerY);
 for(size_t index=0;index<passengerBubbles.size();++index){const auto&b=passengerBubbles[index];const auto&anchor=anchors[index];
  PassengerVisual v;v.id=b.id;v.color=b.color;v.danger=b.dangerous;size_t longest=0;
  const size_t limit=size_t(std::max(2,std::min(10,(area.h-48)/17)));
  const size_t visible=b.groups.size()>limit?limit-1:b.groups.size();
  for(size_t i=0;i<visible;++i){const auto&group=b.groups[i];std::wstring line(reinterpret_cast<const wchar_t*>(group.name));if(line.size()>18)line=line.substr(0,17)+L"…";line+=L" ×"+std::to_wstring(group.count);longest=std::max(longest,line.size());v.lines.push_back(std::move(line));}
  if(b.groups.size()>visible){const auto remaining=b.groups.size()-visible;v.lines.push_back(L"另有 "+std::to_wstring(remaining)+L" 类乘员");longest=std::max(longest,v.lines.back().size());}
  v.width=std::clamp(int(longest)*12+16,70,282);v.height=int(v.lines.size())*17+12;
  float x=anchor.x+float(passengerX-snap.cameraX),y=anchor.y+float(passengerY-snap.cameraY);if(!nativeviewhost::localPoint(transform,x,y))continue;
  auto bounds=passengers::bounds(x-area.x,y-area.y,v.width,v.height,area.w);v.left=bounds.left+area.x;v.top=bounds.top+area.y;v.anchor=bounds.anchor+area.x;out.push_back(std::move(v));
 }return out;
}
static void drawPassengerBubble(Graphics&g,const PassengerVisual&b){
 SolidBrush bg(Color(230,17,25,35)),ink(Color(b.color));Pen outline(Color(b.danger?255:210,b.danger?255:140,b.danger?190:170,b.danger?75:195),1.f);
 PointF tail[]={{float(b.anchor-4),float(b.top+b.height-1)},{float(b.anchor+4),float(b.top+b.height-1)},{float(b.anchor),float(b.top+b.height+5)}};
 g.FillPolygon(&bg,tail,3);g.FillRectangle(&bg,float(b.left),float(b.top),float(b.width),float(b.height));g.DrawRectangle(&outline,float(b.left),float(b.top),float(b.width),float(b.height));
 g.FillRectangle(&ink,float(b.left+1),float(b.top+1),2.f,float(b.height-2));
 for(size_t i=0;i<b.lines.size();++i)drawText(g,b.lines[i],float(b.left+8),float(b.top+5+i*17),12.f,Color(255,240,244,249));
}
