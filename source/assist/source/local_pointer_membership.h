#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace assist::localmembership {
// A read-only membership proof, not a UID index or discovery source. A
// consumer still has to verify its own frozen pointer + UID and live state.
class Pointers {
 static constexpr int Capacity=16384;
 std::array<uint32_t,Capacity> pointers_{};
 int count_=0;
 bool valid_=false;
public:
 void clear(){count_=0;valid_=false;}
 bool valid()const{return valid_;}
 template<class Read>bool capture(Read read,int frame){
  clear();
  struct Header{uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
  Header before{},after{};int start=-1,end=-1;
  if(frame<0||!read(0xA8ED84,&start,sizeof start)||start!=frame||
     !read(0xA8EC78,&before,sizeof before)||before.count<0||before.count>Capacity||
     before.capacity<before.count||before.capacity>262144||
     (before.count&&(before.items<0x10000||uint64_t(before.items)+uint64_t(before.count)*4>=0x80000000ull)))return false;
  if(before.count&&!read(before.items,pointers_.data(),size_t(before.count)*sizeof(uint32_t)))return false;
  if(!read(0xA8EC78,&after,sizeof after)||after.items!=before.items||after.count!=before.count||
     after.capacity!=before.capacity||!read(0xA8ED84,&end,sizeof end)||end!=start)return false;
  count_=before.count;
  std::sort(pointers_.begin(),pointers_.begin()+count_);
  valid_=true;return true;
 }
 bool contains(uint32_t pointer)const{
  return valid_&&pointer>=0x10000&&pointer<0x80000000u&&
   std::binary_search(pointers_.begin(),pointers_.begin()+count_,pointer);
 }
};
}
