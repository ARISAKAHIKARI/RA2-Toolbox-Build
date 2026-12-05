#include "passenger_motion.h"
#include "native_viewport_host.h"
static passengers::Motion passengerMotion;
static void clearPassengerDisplay(){passengerMotion.clear();}
struct PassengerVisual {
 uint32_t id=0,color=0;float left=0,top=0,anchor=0;int width=0,height=0;bool danger=false;std::vector<std::wstring> lines;
 bool operator==(const PassengerVisual&o)const{return id==o.id&&color==o.color&&left==o.left&&top==o.top&&width==o.width&&height==o.height&&anchor==o.anchor&&danger==o.danger&&lines==o.lines;}
};
static std::vector<PassengerVisual> passengerView(uint32_t renderNow,const nativeviewhost::Transform&transform,const worldframe::Token&source){
 using external::presentation::Tactical;
 std::vector<PassengerVisual> out;
 if(!enabled||snap.chat||!source||!source->tacticalDisplay||(!extra.passengerBubbles&&!extra.dangerPassengers)){
  clearPassengerDisplay();return out;
 }
 const auto&view=*source->tacticalDisplay;
 if(!(view.complete&Tactical::Passengers)){clearPassengerDisplay();return out;}
 const auto area=nativeviewhost::clip(transform,view.state.width-160,view.state.height);
 passengerMotion.projection(transform.generation);
 std::vector<external::passengers::Bubble> bubbles;
 bubbles.reserve(view.cargo.count);
 for(size_t i=0;i<view.cargo.count&&i<view.cargo.bubbles.size();++i){
  const auto&b=view.cargo.bubbles[i];
  bubbles.push_back({b.id,b.color,b.x,b.y,b.dangerous,{}});
 }
 // The retained group has its own observation time and camera basis.
 const auto&cargo=view.cargo;
 const bool stamped=cargo.frame>=0&&cargo.tick;
 const int cameraX=stamped?cargo.cameraX:view.state.cameraX,cameraY=stamped?cargo.cameraY:view.state.cameraY;
 const auto*anchors=passengerMotion.update(bubbles,source->key.match,stamped?cargo.frame:view.state.frame,
  stamped?cargo.tick:view.state.sampledTick,renderNow,cameraX,cameraY);
 for(size_t index=0;index<bubbles.size();++index){const auto&b=view.cargo.bubbles[index];const auto&anchor=anchors[index];
  PassengerVisual v;v.id=b.id;v.color=b.color;v.danger=b.dangerous;size_t longest=0;
  const size_t limit=size_t(std::max(2,std::min(10,(area.h-48)/17)));
  const size_t visible=b.groupCount>limit?limit-1:b.groupCount;
  for(size_t i=0;i<visible;++i){const auto&group=b.groups[i];std::wstring line(reinterpret_cast<const wchar_t*>(group.name));if(line.size()>18)line=line.substr(0,17)+L"…";line+=L" ×"+std::to_wstring(group.count);longest=std::max(longest,line.size());v.lines.push_back(std::move(line));}
  if(b.groupCount>visible){const auto remaining=b.groupCount-visible;v.lines.push_back(L"另有 "+std::to_wstring(remaining)+L" 类乘员");longest=std::max(longest,v.lines.back().size());}
  v.width=std::clamp(int(longest)*12+16,70,282);v.height=int(v.lines.size())*17+12;
  float x=anchor.x+float(cameraX-snap.cameraX),y=anchor.y+float(cameraY-snap.cameraY);if(!nativeviewhost::localPoint(transform,x,y))continue;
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
