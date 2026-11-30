#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
namespace assist { namespace mopatrol {
// Read-only native PlanningToken/Node admission. Unknown memory is never an
// empty graph. All consumed bytes are re-read before a decision is returned.
struct Actor {uint32_t pointer=0,id=0;};
struct Path {uint32_t token=0;std::vector<uint32_t> nodes;int pending=-1,length=-1,start=-1;};
// Exact expected MegaMission fields, not a mouse-action classifier. This
// allows a native action decoder to preserve all three distinct references.
struct NodeOrder {
 uint32_t target=0,destination=0,nearest=0;
 uint8_t mission=0,targetTag=0,destinationTag=0,nearestTag=0;
 static NodeOrder move(uint32_t cell,bool closed=false){
  return {0,cell,cell,uint8_t(closed?29:2),0,11,11};
 }
 static NodeOrder attack(uint32_t target,bool object){
  return {target,0,0,1,uint8_t(object?0x34:11),0,0};
 }
 bool matches(uint32_t m,uint32_t t,uint32_t tt,uint32_t d,uint32_t dt,uint32_t n,uint32_t nt)const{
  return m==mission&&t==target&&tt==targetTag&&d==destination&&dt==destinationTag&&n==nearest&&nt==nearestTag;
 }
};
template<class Read>class Capture {
 Read read_;struct Block {uint32_t at;std::vector<uint8_t> bytes;};std::vector<Block> blocks_;size_t bytes_=0;
public:
 explicit Capture(Read read):read_(read){}
 bool read(uint32_t at,void*out,size_t size){
  if(at<0x10000||uint64_t(at)+size>0x100000000ull||blocks_.size()>=65536||bytes_+size>16*1024*1024)return false;
  Block b{at,std::vector<uint8_t>(size)};if(!read_(at,b.bytes.data(),size))return false;
  std::memcpy(out,b.bytes.data(),size);bytes_+=size;blocks_.push_back(std::move(b));return true;
 }
 template<class T>bool value(uint32_t at,T&out){return read(at,&out,sizeof out);}
 bool vector(uint32_t at,std::vector<uint32_t>&out,int limit){
  std::array<uint8_t,24>b{};if(!read(at,b.data(),b.size()))return false;uint32_t items=0;int capacity=0,count=0;
  std::memcpy(&items,b.data()+4,4);std::memcpy(&capacity,b.data()+8,4);std::memcpy(&count,b.data()+16,4);
  if(count<0||count>limit||capacity<count||capacity>1048576||(count&&items<0x10000))return false;
  out.resize(size_t(count));return !count||read(items,out.data(),out.size()*4);
 }
 bool path(Actor actor,uint32_t house,Path&out){
  uint32_t id=0,owner=0;out={};if(!value(actor.pointer+0x10,id)||id!=actor.id||!value(actor.pointer+0x21C,owner)||owner!=house||!value(actor.pointer+0x514,out.token))return false;
  if(!out.token)return true;uint32_t back=0;int states[3]{};
  if(!value(out.token,back)||back!=actor.pointer||!vector(out.token+4,out.nodes,1024)||!read(out.token+0x8C,states,sizeof states))return false;
  out.pending=states[0];out.length=states[1];out.start=states[2];
  if(out.pending < -1||out.pending>int(out.nodes.size())||out.length < -1||out.length>int(out.nodes.size())||out.start < -1||out.start>=int(out.nodes.size()))return false;
  for(size_t i=0;i<out.nodes.size();++i)if(out.nodes[i]<0x10000||std::find(out.nodes.begin(),out.nodes.begin()+i,out.nodes[i])!=out.nodes.begin()+i)return false;
  return true;
 }
 bool stable(){std::vector<uint8_t> after;for(const auto&b:blocks_){after.resize(b.bytes.size());if(!read_(b.at,after.data(),after.size())||after!=b.bytes)return false;}return true;}
};
template<class Read>bool noOtherPending(Capture<Read>&c,uint32_t house,const Actor*actors,int count){
 std::vector<uint32_t>tokens;if(!c.vector(0xAC4C78,tokens,8192))return false;
 for(uint32_t token:tokens){uint32_t actor=0,owner=0,back=0;int pending=-1;
  if(!c.value(token,actor)||actor<0x10000||!c.value(actor+0x21C,owner)||!c.value(actor+0x514,back)||back!=token)return false;
  if(owner!=house)continue;bool selected=false;for(int i=0;i<count;++i)selected|=actors[i].pointer==actor;
  if(!selected&&(!c.value(token+0x8C,pending)||pending>=0||pending < -1))return false;
 }return true;
}
template<class Read>bool empty(Read read,uint32_t house,const Actor*actors,int count){
 if(!actors||count<1||count>1024)return false;Capture<Read> c(read);
 for(int i=0;i<count;++i){Path p;if(!c.path(actors[i],house,p)||!p.nodes.empty()||p.pending!=-1||p.length!=-1||p.start!=-1)return false;}
 return noOtherPending(c,house,actors,count)&&c.stable();
}
template<class Read,class Expected>bool routeExpected(Read read,uint32_t house,Actor actor,int count,Path&out,int loopStart,const Path*bound,Expected expected,unsigned*detail=nullptr){
 auto fail=[&](unsigned code){if(detail)*detail=code;return false;};if(detail)*detail=0;
 if(count<1||count>64||loopStart < -1||loopStart>=count)return fail(10);
 Capture<Read> c(read);Path next;
 if(!c.path(actor,house,next))return fail(11);
 if(!next.token)return fail(12);if(int(next.nodes.size())!=count)return fail(13);if(next.pending!=0)return fail(14);
 if(bound&&(next.token!=bound->token||next.nodes!=bound->nodes))return fail(15);
 if(loopStart>=0){if(next.start!=loopStart||next.length!=count-loopStart)return fail(16);}
 else if(next.start!=-1||next.length!=-1)return fail(16);
 for(int i=0;i<count;++i){std::vector<uint32_t>members;if(!c.vector(next.nodes[i],members,8192))return fail(17);bool found=false;
  for(auto member:members){uint32_t pair[2]{};if(!c.read(member,pair,sizeof pair))return fail(17);if(pair[0]!=actor.pointer)continue;if(found)return fail(18);found=true;
   std::array<uint8_t,30>event{};if(!c.read(pair[1],event.data(),event.size()))return fail(19);uint32_t id=0,destination=0,nearest=0,target=0;
   std::memcpy(&id,event.data()+7,4);std::memcpy(&target,event.data()+14,4);std::memcpy(&destination,event.data()+19,4);std::memcpy(&nearest,event.data()+24,4);
   if(event[0]!=4||id!=actor.id||event[11]!=0x34)return fail(20);
   if(!expected(i).matches(event[12],target,event[18],destination,event[23],nearest,event[28]))return fail(21);
  }if(!found)return fail(18);
 }
 if(!c.stable())return fail(22);out=std::move(next);return true;
}
// Typed routes require an explicit expected payload for every node (including
// any post-Connect conversion). This does not authorize a new event type.
template<class Read>bool routeOrders(Read read,uint32_t house,Actor actor,const NodeOrder*orders,int count,Path&out,int loopStart=-1,const Path*bound=nullptr,unsigned*detail=nullptr){
 if(!orders)return false;
 return routeExpected(read,house,actor,count,out,loopStart,bound,[&](int i){return orders[i];},detail);
}
template<class Read>bool route(Read read,uint32_t house,Actor actor,const uint32_t*cells,int count,Path&out,bool closed,const Path*bound=nullptr,bool aircraftOpen=false){
 if(!cells||(aircraftOpen?(closed||count<1||count>64):(count<4||count>16)))return false;
 // Existing ground-patrol policy: PlanConnect converts the full Move suffix.
 return routeExpected(read,house,actor,count,out,closed?0:-1,bound,[&](int i){return NodeOrder::move(cells[i],closed);});
}
template<class Read>bool exclusive(Read read,uint32_t house,const Actor*actors,int count){Capture<Read> c(read);return noOtherPending(c,house,actors,count)&&c.stable();}
}} // assist::mopatrol
