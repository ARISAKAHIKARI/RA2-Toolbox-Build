#include "../source/local_pointer_membership.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
using namespace assist;
int main(){
 struct Header{uint32_t vt,items;int capacity;uint32_t flags;int count,step;};
 Header header{1,0x40000,16384,0,16384,16};
 std::vector<uint32_t> pointers(16384);
 for(int n=0;n<16384;++n)pointers[n]=0x100000u+uint32_t(16383-n)*32u;
 auto proof=std::make_unique<localmembership::Pointers>();
 int frame=71,headers=0,frames=0,reads=0;bool failArray=false,swapHeader=false,advanceFrame=false;
 auto read=[&](uint32_t at,void*out,size_t n){
  ++reads;
  if(at==0xA8ED84&&n==sizeof frame){int f=frame;if(++frames==2&&advanceFrame)++f;std::memcpy(out,&f,n);return true;}
  if(at==0xA8EC78&&n==sizeof header){auto h=header;if(++headers==2&&swapHeader)++h.items;std::memcpy(out,&h,n);return true;}
  if(at==header.items&&n==pointers.size()*sizeof(uint32_t)&&!failArray){std::memcpy(out,pointers.data(),n);return true;}
  return false;
 };
 auto capture=[&](){headers=frames=reads=0;return proof->capture(read,frame);};
 assert(capture()&&reads==5&&proof->contains(0x100000)&&proof->contains(pointers.front())&&!proof->contains(0x200000));
 const auto old=pointers.front();pointers.front()=0x200000;
 // Same count is not a stable identity; a later observation gets new bytes.
 assert(capture()&&reads==5&&!proof->contains(old)&&proof->contains(0x200000));
 failArray=true;assert(!capture()&&!proof->valid()&&!proof->contains(0x200000));failArray=false;
 swapHeader=true;assert(!capture()&&!proof->contains(0x100000));swapHeader=false;
 advanceFrame=true;assert(!capture()&&!proof->contains(0x100000));advanceFrame=false;
 header.count=16385;assert(!capture()&&!proof->valid());header.count=16384;
 assert(capture());proof->clear();assert(!proof->valid()&&!proof->contains(0x100000));
 header.count=0;assert(capture()&&reads==4&&!proof->contains(0x100000));
 std::puts("PASS 16K pointer-only membership: 5 bulk/header/frame reads, no UID field scan, failed/changed roster and frame invalidate proof");
}
