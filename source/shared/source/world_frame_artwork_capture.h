#pragma once
#include "world_frame.h"
#include <set>
#include <tuple>
#include <deque>
#include <vector>

namespace worldframe { namespace artwork {
enum Kind:uint32_t {Shape,Tile,Voxel,Name};
struct Root {
 Kind kind;uint32_t address,second=0;
 bool operator<(const Root&o)const{return std::tie(kind,address,second)<std::tie(o.kind,o.address,o.second);}
};
inline uint16_t half(const uint8_t*p){uint16_t v=0;std::memcpy(&v,p,2);return v;}
inline uint32_t word(const uint8_t*p){uint32_t v=0;std::memcpy(&v,p,4);return v;}
constexpr size_t MaxArt=8u*1024u*1024u;
// Capture only the actual resource's validated byte extent. In particular,
// never copy arbitrary neighboring heap pages into the long-lived bank.
template<class Read,class Bank>bool captureName(Read read,Bank&bank,uint32_t p){
 if(bank.contains(p,1))return true;
 for(size_t n=1;n<=128;++n){
  uint8_t c=0;if(!read(p+uint32_t(n-1),&c,1))return false;
  if(!c)return bank.capture(read,p,n);
 }return false;
}
template<class Read,class Bank>bool captureShape(Read read,Bank&bank,uint32_t p){
 uint8_t h[8]{};if(!range(p,16)||!read(p,h,sizeof h))return false;
 // File reference wrappers are mutable loader bindings. They are part of
 // the current world observation, never retained in the immutable art bank.
 if(half(h)==0xffff)return false;
 const unsigned count=half(h+6);
 if(half(h)||!half(h+2)||half(h+2)>2048||!half(h+4)||half(h+4)>2048||!count||count>8192)return false;
 const size_t directory=8+size_t(count)*24;
 if(bank.contains(p,directory))return true;
 std::vector<uint8_t> headers(directory);if(!read(p,headers.data(),headers.size()))return false;
 if(std::memcmp(h,headers.data(),8))return false;
 // SHP offsets refer to one contiguous allocation. Determine each stored
 // frame's actual end from its row lengths (without pixel decompression).
 uint32_t lastOffset=0;for(unsigned i=0;i<count;++i){const auto*f=headers.data()+8+i*24;if(half(f+4)&&half(f+6))lastOffset=std::max(lastOffset,word(f+20));}
 size_t end=directory;
 for(unsigned i=0;i<count;++i){
  const auto*f=headers.data()+8+i*24;
  const size_t w=half(f+4),height=half(f+6);const uint32_t off=word(f+20);
  if(!off||!w||!height)continue;
  if(w>2048||height>2048||off<directory||off>=MaxArt)return false;
  size_t at=off;
  if(word(f+8)&2){
   // Only the final extent needs RLE inspection. For earlier frames, the
   // following frame offset already proves their bytes are in the blob.
   if(off<lastOffset){end=std::max(end,size_t(lastOffset));continue;}
   for(size_t row=0;row<height;++row){
    uint16_t len=0;if(at>MaxArt-2||!range(p,at+2)||!read(p+uint32_t(at),&len,2)||len<2||len>8192||len>MaxArt-at)return false;
    at+=len;
   }
  }else{if(w*height>MaxArt-at)return false;at+=w*height;}
  end=std::max(end,at);
 }
 return end<=MaxArt&&bank.capture(read,p,end);
}
template<class Read,class Bank>bool captureTile(Read read,Bank&bank,uint32_t p,unsigned sub){
 uint32_t h[4]{};if(!range(p,sizeof h)||!read(p,h,sizeof h)||!h[0]||!h[1]||h[0]>64||h[1]>64||h[2]!=60||h[3]!=30)return false;
 const size_t dir=16+size_t(h[0])*h[1]*4;
 if(!bank.capture(read,p,dir))return false;
 uint32_t frame=0;if(!read(p+16+(sub%(h[0]*h[1]))*4,&frame,4))return false;
 if(!frame)return true;
 uint8_t header[52]{};if(!read(frame,header,sizeof header))return false;
 const auto flags=word(header+36);size_t end=52+900*((flags&2)?2:1);
 if(flags&1){
  const auto w=word(header+28),h=word(header+32),offset=word(header+8),z=word(header+16);
  if(!w||!h||w>512||h>512||offset<end||offset>MaxArt||size_t(w)*h>MaxArt-offset)return false;
  end=std::max(end,size_t(offset)+size_t(w)*h);
  if((flags&2)&&z){if(z<52+1800||z>MaxArt||size_t(w)*h>MaxArt-z)return false;end=std::max(end,size_t(z)+size_t(w)*h);}
 }
 return bank.capture(read,frame,end);
}
template<class Read,class Bank>bool captureVoxel(Read read,Bank&bank,uint32_t p,uint32_t hva){
 uint32_t lib[7]{},motion[4]{};
 if(!read(p,lib,sizeof lib)||!read(hva,motion,sizeof motion)||uint8_t(lib[0])||uint8_t(motion[0])||
    !lib[1]||lib[1]>32||lib[2]!=lib[1]||!lib[3]||lib[3]>MaxArt||motion[1]!=lib[1]||
    !motion[2]||motion[2]>4096||uint64_t(motion[1])*motion[2]*48>MaxArt)return false;
 return bank.capture(read,p,sizeof lib)&&bank.capture(read,hva,sizeof motion)&&
  bank.capture(read,lib[5],size_t(lib[2])*164)&&bank.capture(read,lib[6],lib[3])&&
  bank.capture(read,motion[3],size_t(motion[1])*motion[2]*48);
}
class Pending {
 Key world_{};std::set<Root> known_;struct Job{Root root;unsigned failures=0;uint32_t retryAt=0;};std::deque<Job> queue_;
public:
 void reset(){world_={};known_.clear();queue_.clear();}
 void collect(const Key&key,const std::vector<Root>&roots){
  if(!world_.sameWorld(key)){world_=key;known_.clear();queue_.clear();}
  for(const auto&r:roots)if(r.address>=0x10000&&known_.size()<16384&&known_.insert(r).second)queue_.push_back({r,0,0});
 }
 template<class Read,class Bank,class Clock>void work(Read read,Bank&bank,Clock clock){
  const auto start=clock();const auto max=std::min<size_t>(8,queue_.size());
  for(size_t i=0;i<max&&!queue_.empty()&&uint32_t(clock()-start)<4;++i){
   Job job=queue_.front();queue_.pop_front();const Root r=job.root;
   if(job.failures&&int32_t(clock()-job.retryAt)<0){queue_.push_back(job);continue;}
   bool ok=false;
   // Successfully captured roots are never read again. Transient failures
   // receive at most two delayed retries; no consumer feedback is involved.
   switch(r.kind){
    case Shape:ok=captureShape(read,bank,r.address);break;
    case Tile:ok=captureTile(read,bank,r.address,r.second);break;
    case Voxel:ok=captureVoxel(read,bank,r.address,r.second);break;
    case Name:ok=captureName(read,bank,r.address);break;
   }
   if(!ok&&++job.failures<3){job.retryAt=clock()+500*job.failures;queue_.push_back(job);}
  }
 }
 size_t pending()const{return queue_.size();}
};
}}
