#pragma once
#include "world_frame.h"
#include <windows.h>
#include <cwchar>
#include <string>
#include <map>
#include <memory>
#include <vector>

namespace worldframe { namespace artwork {
// One append-only, world-scoped raw-art bank. Only Runtime's Scene worker
// creates/writes it. Host opens FILE_MAP_READ; it never requests ranges.
constexpr uint32_t Capacity=64u*1024u*1024u,MaxEntries=32768,Magic=0x41525431;
struct Entry {uint32_t address,bytes,offset;};
struct Header {Key world;volatile LONG count;uint32_t magic,used;Entry entries[MaxEntries];};
inline std::wstring mappingName(const Key&k){
 wchar_t name[256];
 swprintf(name,256,L"Local\\RA2Toolbox.Art1.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X.%08X",
  k.pid,k.owner,k.match,k.scenario,k.cells,k.house,k.cellCount,uint32_t(k.session),k.generationLow,k.generationHigh,k.connectionLow,k.connectionHigh);
 return name;
}
class Mapping {
protected:
 HANDLE handle_=nullptr;Header*head_=nullptr;Key key_{};
 std::map<uint32_t,Entry> index_;
 uint32_t seen_=0;
 uint8_t* data()const{return reinterpret_cast<uint8_t*>(head_)+sizeof(Header);}
 void sync(){
  if(!head_)return;const LONG n=head_->count;MemoryBarrier();
  if(n<0||uint32_t(n)>MaxEntries)return;
  for(;seen_<uint32_t(n);++seen_){
   const Entry e=head_->entries[seen_];
   if(!range(e.address,e.bytes)||e.offset>Capacity||e.bytes>Capacity-e.offset)continue;
   auto it=index_.find(e.address);
   if(it==index_.end()||it->second.bytes<=e.bytes)index_[e.address]=e;
  }
 }
 const Entry* covering(uint32_t p,size_t n)const{
  auto it=index_.upper_bound(p);
  // Resource entries are contiguous blobs, with occasional smaller header
  // entries inside them. Permit overlap without stitching unrelated bytes.
  while(it!=index_.begin()){--it;const auto&e=it->second;
   if(uint64_t(p)+n<=uint64_t(e.address)+e.bytes)return &e;
   if(uint64_t(p)-e.address>8u*1024u*1024u)break;
  }return nullptr;
 }
public:
 Mapping()=default;Mapping(const Mapping&)=delete;Mapping&operator=(const Mapping&)=delete;
 ~Mapping(){close();}
 void close(){
  if(head_)UnmapViewOfFile(head_);if(handle_)CloseHandle(handle_);
  head_=nullptr;handle_=nullptr;key_={};seen_=0;index_.clear();
 }
};
class Reader:public Mapping {
 Key tried_{};uint32_t retryAt_=0;
public:
 bool read(const Key&key,uint32_t p,void*out,size_t n){
  if(!out||!range(p,n)||!key.pid||!key.match)return false;
  if(!head_||!key_.sameWorld(key)){
   const auto now=GetTickCount();if(tried_.sameWorld(key)&&int32_t(now-retryAt_)<0)return false;
   tried_=key;retryAt_=now+50;close();const auto name=mappingName(key);
   handle_=OpenFileMappingW(FILE_MAP_READ,FALSE,name.c_str());
   if(!handle_)return false;
   head_=static_cast<Header*>(MapViewOfFile(handle_,FILE_MAP_READ,0,0,sizeof(Header)+Capacity));
   if(!head_||head_->magic!=Magic||!head_->world.sameWorld(key)){close();return false;}
   key_=key;
  }
  sync();const auto*e=covering(p,n);if(!e)return false;
  std::memcpy(out,data()+e->offset+(p-e->address),n);return true;
 }
};
class Writer:public Mapping {
public:
 bool bind(const Key&key){
  if(head_&&key_.sameWorld(key))return true;
  close();const auto name=mappingName(key);
  handle_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,
     DWORD(sizeof(Header)+Capacity),name.c_str());
  if(!handle_)return false;const bool existing=GetLastError()==ERROR_ALREADY_EXISTS;
  head_=static_cast<Header*>(MapViewOfFile(handle_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Header)+Capacity));
  if(!head_){close();return false;}
  if(!existing){head_->world=key;head_->used=0;head_->count=0;MemoryBarrier();head_->magic=Magic;}
  if(head_->magic!=Magic||!head_->world.sameWorld(key)){close();return false;}
  key_=key;sync();return true;
 }
 template<class Read>bool capture(Read read,uint32_t p,size_t n){
  if(!head_||!range(p,n)||n>8u*1024u*1024u)return false;
  if(covering(p,n))return true;
  if(seen_>=MaxEntries||head_->used>Capacity||n>Capacity-head_->used)return false;
  const uint32_t offset=head_->used;
  if(!read(p,data()+offset,n))return false;
  const Entry e{p,uint32_t(n),offset};
  head_->entries[seen_]=e;head_->used+=uint32_t(n);MemoryBarrier();
  InterlockedExchange(&head_->count,LONG(seen_+1));
  auto i=index_.find(p);if(i==index_.end()||i->second.bytes<=n)index_[p]=e;++seen_;
  return true;
 }
 bool contains(uint32_t p,size_t n)const{return head_&&covering(p,n);}
 uint32_t entries()const{return seen_;}
 uint32_t bytes()const{return head_?head_->used:0;}
};
}}
