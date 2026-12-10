#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace assist::entrycohort {
// The local fast path has a fixed upper bound. Larger games use the normal
// exact worker sample instead of growing a live traversal on the callback.
constexpr int MaxMembers=64;
using Members=std::array<uint32_t,MaxMembers>;
// Current, pointer-only membership for a bounded local capacity proof. The
// complete native vector is needed to account for incoming seats, but a
// missing unrelated UID or an old candidate publication is not a reason to
// reject that proof. Consumers validate only relevant actor identities.
class LiveMembers {
 struct Header {uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
 Header header_{};int frame_=-1;
 static constexpr uint32_t Vector=0xA8EC78,Frame=0xA8ED84;
public:
 static constexpr int Capacity=16384;
 std::array<uint32_t,Capacity> pointers{};
 int size()const{return frame_>=0?header_.count:0;}
 const uint32_t* begin()const{return pointers.data();}
 const uint32_t* end()const{return begin()+size();}
 bool contains(uint32_t pointer)const{return pointer&&std::find(begin(),end(),pointer)!=end();}
 template<class Read>bool current(Read read,int frame)const{
  Header after{};int now=-1;
  return frame_==frame&&frame>=0&&read(Vector,&after,sizeof after)&&
   after.items==header_.items&&after.count==header_.count&&after.capacity==header_.capacity&&
   read(Frame,&now,sizeof now)&&now==frame;
 }
 template<class Read>bool capture(Read read,int frame){
  frame_=-1;int now=-1;
  if(frame<0||!read(Frame,&now,sizeof now)||now!=frame||!read(Vector,&header_,sizeof header_)||
     header_.count<0||header_.count>Capacity||header_.capacity<header_.count||header_.capacity>262144||
     (header_.count&&(header_.items<0x10000u||uint64_t(header_.items)+uint64_t(header_.count)*4>=0x80000000ull)))return false;
  if(header_.count&&!read(header_.items,pointers.data(),size_t(header_.count)*4))return false;
  frame_=frame;if(!current(read,frame)){frame_=-1;return false;}return true;
 }
};

template<class Read,class Frozen,class Lookup>
bool verify(Read read,Frozen frozen,Lookup lookup,uint32_t items,int count,Members&live){
 if(count<=0||count>MaxMembers||items<0x10000)return false;
 struct Vector {uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
 constexpr uint32_t TechnoVector=0xA8EC78;
 Vector before{},after{};
 Members captured{};
 live.fill(0);
 const auto bytes=sizeof(uint32_t)*count;
 if(!read(TechnoVector,&before,sizeof before)||before.items!=items||before.count!=count||
    before.capacity<count||before.capacity>262144||
    !frozen(items,captured.data(),bytes)||!read(items,live.data(),bytes)||live!=captured)return false;
 for(int i=0;i<count;++i){
  const uint32_t pointer=live[i];if(!pointer)continue;
  uint32_t id=0;if(pointer<0x10000||!read(pointer+0x10,&id,sizeof id)||!id||lookup(id)!=pointer)return false;
 }
 return read(TechnoVector,&after,sizeof after)&&after.items==items&&after.count==count&&after.capacity==before.capacity;
}
}
