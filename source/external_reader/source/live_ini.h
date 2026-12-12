#pragma once
#include "art_metadata.h"
#include <cstring>
#include <utility>
namespace external { namespace assets {
// YR 1.001 CCINI layout, derived from YRpp d9795546 (CCINIClass,
// GenericList and IndexClass). Read-only; unsupported layouts fail closed.
// A live INI is not necessarily the final map/extension-modified type state.
class LiveINI {
 struct Index {uint32_t table=0;int32_t count=0,capacity=0;};
 struct Value {bool found=false;std::string text;};
 uint32_t root_=0;uint64_t generation_=0;Index rootIndex_{};bool indexed_=false;
 bool boundedPresentation_=false,indexFailed_=false;
 uint64_t presentationNow_=0,retryInterval_=0,failedAt_=0;
 uint64_t indexBuilds_=0,indexFailures_=0,indexFailureReuses_=0;
 uint64_t rootFailures_=0,tableFailures_=0,sectionFailures_=0,raceFailures_=0,ambiguousSections_=0,fastFailureReuses_=0;
 // Negative admission is reused only inside one bounded presentation of
 // the exact pinned world AND resource content revision. Mutable reads and
 // diagnostic/provenance collection retain the normal checked read path.
 std::weak_ptr<const void> failedEpoch_,failedIndexEpoch_;
 uint32_t failedObject_=0;uint64_t failedGeneration_=0,failedStamp_=0;
 void clearFailedEpoch(){failedEpoch_.reset();failedObject_=0;failedGeneration_=failedStamp_=0;}
 template<class Read>static auto epochOwner(Read&r,int)->decltype(std::shared_ptr<const void>(r.sealedResourceEpoch())){return r.sealedResourceEpoch();}
 template<class Read>static std::shared_ptr<const void> epochOwner(Read&,long){return {};}
 std::map<std::string,uint32_t> sections_;
 std::vector<uint32_t> sectionTable_;size_t sectionCursor_=1;uint64_t failedProgress_=0;
 std::map<std::pair<std::string,std::string>,uint64_t> failedValues_;
 template<class Read>static auto progress(Read&r,int)->decltype(uint64_t(r.progress())){return uint64_t(r.progress());}
 template<class Read>static uint64_t progress(Read&,long){return 0;}
 std::map<std::pair<std::string,std::string>,Value> values_;
 // One immutable publication may serve many palette/art queries for the
 // same section. Index its key pointers once, not once per requested key.
 struct KeyIndex {Index header{};bool complete=false;std::map<std::string,uint32_t> pointers;};
 uint64_t keyProgress_=0;std::map<uint32_t,KeyIndex> keyIndexes_;
 static bool range(uint32_t p,size_t n){return p>=0x10000&&uint64_t(p)+n<=0x80000000ull;}
 static bool same(const Index&a,const Index&b){return a.table==b.table&&a.count==b.count&&a.capacity==b.capacity;}
 static bool validIndex(const Index&out){
  if(out.count<0||out.count>16384||out.capacity<out.count||out.capacity>65536)return false;
  return !out.count||range(out.table,size_t(out.count)*8);
 }
 template<class Read>static bool index(Read&read,uint32_t p,Index&out){
  return range(p,12)&&read(p,&out,12)&&validIndex(out);
 }
 template<class Read>static bool string(Read&read,uint32_t p,size_t limit,std::string&out){
  return resourceName(read,p,limit,out);
 }
 template<class Read>static bool table(Read&read,uint32_t at,Index&header,std::vector<uint32_t>&data){
  if(!index(read,at,header))return false;data.resize(size_t(header.count)*2);
  if(!data.empty()&&!read(header.table,data.data(),data.size()*4))return false;
  Index after;return index(read,at,after)&&same(header,after);
 }
 template<class Read>bool root(Read&read,uint32_t object,Index&header){
  if(!range(object,0x58))return false;
  uint32_t vt=0;
  // Render-only opt-in: coalesce the adjacent root fields into one read.
  // Keep both identity checks; an inaccessible intervening range must not
  // change the legacy result, so a failed bulk read uses the narrow reads.
  if(boundedPresentation_&&retryInterval_){
   unsigned char raw[0x34];
   if(read(object,raw,sizeof raw)){
    static_assert(sizeof(Index)==12,"unexpected INI index layout");
    std::memcpy(&vt,raw,sizeof vt);std::memcpy(&header,raw+0x28,sizeof header);
    return vt==0x7E1AF4&&validIndex(header);
   }
  }
  return read(object,&vt,4)&&vt==0x7E1AF4&&index(read,object+0x28,header);
 }
 template<class Read>bool unchanged(Read&read,uint32_t object,const Index&header){
  Index after;return root(read,object,after)&&same(header,after);
 }
public:
 static constexpr uint32_t RulesPointer=0x887048,ArtObject=0x887180;
 struct IndexDiagnostics {
  uint64_t builds=0,failures=0,failureReuses=0,rootFailures=0,tableFailures=0,sectionFailures=0,raceFailures=0,ambiguousSections=0,fastFailureReuses=0;
  IndexDiagnostics operator+(const IndexDiagnostics&o)const{return {builds+o.builds,failures+o.failures,failureReuses+o.failureReuses,rootFailures+o.rootFailures,tableFailures+o.tableFailures,sectionFailures+o.sectionFailures,raceFailures+o.raceFailures,ambiguousSections+o.ambiguousSections,fastFailureReuses+o.fastFailureReuses};}
 };
 IndexDiagnostics indexDiagnostics()const{return {indexBuilds_,indexFailures_,indexFailureReuses_,rootFailures_,tableFailures_,sectionFailures_,raceFailures_,ambiguousSections_,fastFailureReuses_};}
 // Opt-in only for a bounded render presentation. Mutable queries still
 // probe the live root/index; exact sealed failures may skip that redundant
 // probe in this pass. By default retry at the next pass; render callers
 // may opt into a bounded cooldown for the same failed index identity.
 // A new root/header/generation or clear() invalidates the failed attempt.
 // Other users retain immediate retry after any failed lookup.
 void beginPresentation(uint64_t now=0,uint64_t retryInterval=0){
  boundedPresentation_=true;presentationNow_=now;retryInterval_=retryInterval;clearFailedEpoch();
  if(!retryInterval_||now<failedAt_||now-failedAt_>=retryInterval_)indexFailed_=false;
 }
 void clear(){clearFailedEpoch();failedIndexEpoch_.reset();root_=0;generation_=0;rootIndex_={};indexed_=false;indexFailed_=false;failedAt_=0;sections_.clear();sectionTable_.clear();sectionCursor_=1;failedProgress_=0;failedValues_.clear();values_.clear();keyIndexes_.clear();keyProgress_=0;}
 template<class Read>bool get(Read read,uint32_t object,uint64_t generation,const std::string&section,const std::string&key,std::string&out){
  out.clear();if(section.empty()||key.empty()||section.size()>127||key.size()>127)return false;
  const uint64_t published=progress(read,0);
  const auto epoch=boundedPresentation_&&published&&!indexed_?epochOwner(read,0):std::shared_ptr<const void>{};
  if(epoch&&failedObject_==object&&failedGeneration_==generation&&failedStamp_==published&&failedEpoch_.lock()==epoch){
   ++fastFailureReuses_;++indexFailureReuses_;return false;
  }
  auto rememberFailure=[&]{
   if(epoch&&progress(read,0)==published&&epochOwner(read,0)==epoch){failedEpoch_=epoch;failedObject_=object;failedGeneration_=generation;failedStamp_=published;}
  };
  Index header;if(!root(read,object,header)){clear();++rootFailures_;rememberFailure();return false;}
  if(object!=root_||generation!=generation_||!same(header,rootIndex_)){clear();root_=object;generation_=generation;rootIndex_=header;}
  if(published!=keyProgress_){keyIndexes_.clear();keyProgress_=published;}
  if(!indexed_){
   if((published&&failedProgress_==published&&(!epoch||failedIndexEpoch_.lock()==epoch))||(!published&&boundedPresentation_&&indexFailed_)){++indexFailureReuses_;rememberFailure();return false;}
   ++indexBuilds_;
   auto fail=[&](uint64_t&reason){++reason;++indexFailures_;indexFailed_=true;failedAt_=presentationNow_;failedIndexEpoch_=epoch;rememberFailure();return false;};
   // Resume only within a versioned, immutable publication. A failed
   // section does not throw away the preceding thousands of section names.
   failedProgress_=published;
   if(!published||sectionTable_.empty()){sections_.clear();sectionCursor_=1;
    Index captured;if(!table(read,object+0x28,captured,sectionTable_)||!same(header,captured)){sectionTable_.clear();return fail(tableFailures_);}
   }
   for(;sectionCursor_<sectionTable_.size();sectionCursor_+=2){
    uint32_t p=sectionTable_[sectionCursor_],np=0;std::string s;
    if(!range(p,0x40)||!read(p+0xC,&np,4)||!string(read,np,128,s)||s.empty())return fail(sectionFailures_);
    // The complete checked directory proves all other section names. A
    // duplicate is ambiguous ONLY for that name; never first/last wins.
    auto item=sections_.emplace(name(s),p);
    if(!item.second&&item.first->second){
     ++ambiguousSections_;
     if(!boundedPresentation_&&!published){sections_.clear();sectionTable_.clear();sectionCursor_=1;return fail(sectionFailures_);}
     item.first->second=0;
    }
   }
   if(!unchanged(read,object,header)){sections_.clear();sectionTable_.clear();sectionCursor_=1;return fail(raceFailures_);}
   sectionTable_.clear();failedProgress_=0;indexed_=true;indexFailed_=false;failedIndexEpoch_.reset();clearFailedEpoch();
  }
  auto query=std::make_pair(name(section),name(key));auto found=values_.find(query);
  if(found!=values_.end()){if(!unchanged(read,object,header))return false;out=found->second.text;return found->second.found;}
  if(published){auto failed=failedValues_.find(query);if(failed!=failedValues_.end()&&failed->second==published){++indexFailureReuses_;return false;}
   if(failedValues_.size()>=8192)failedValues_.clear();failedValues_[query]=published;
  }
  auto si=sections_.find(query.first);if(si==sections_.end()||!si->second)return false;
  uint32_t sectionPtr=si->second;std::vector<uint32_t> entries;Index captured;
  Value result;
  if(published){
   // A failed key directory is shared by all queries of this section for
   // this exact publication; a new stamp makes that failure retryable.
   if(keyIndexes_.size()>=256&&!keyIndexes_.count(sectionPtr))keyIndexes_.clear();
   auto inserted=keyIndexes_.try_emplace(sectionPtr);auto&cached=inserted.first->second;
   if(inserted.second){
    if(!table(read,sectionPtr+0x2C,captured,entries))return false;
    for(size_t i=1;i<entries.size();i+=2){uint32_t p=entries[i],kv[2]{};std::string k;
     if(!range(p,0x14)||!read(p+0xC,kv,8)||!string(read,kv[0],128,k))return false;
     // Duplicate names are ambiguous only for that key, never first-wins.
     auto item=cached.pointers.emplace(name(k),kv[1]);if(!item.second)item.first->second=0;
    }
    Index after;if(!index(read,sectionPtr+0x2C,after)||!same(captured,after)||!unchanged(read,object,header)||progress(read,0)!=published)return false;
    cached.header=captured;cached.complete=true;
   }
   if(!cached.complete){++indexFailureReuses_;return false;}
   if(!index(read,sectionPtr+0x2C,captured)||!same(captured,cached.header)){keyIndexes_.erase(sectionPtr);return false;}
   auto found=cached.pointers.find(query.second);
   if(found!=cached.pointers.end()){if(!found->second||!string(read,found->second,4096,result.text))return false;result.found=true;}
  }else{
   if(!table(read,sectionPtr+0x2C,captured,entries))return false;
   for(size_t i=1;i<entries.size();i+=2){uint32_t p=entries[i],kv[2]{};std::string k;
    if(!range(p,0x14)||!read(p+0xC,kv,8)||!string(read,kv[0],128,k))return false;
    if(name(k)!=query.second)continue;
    if(result.found||!string(read,kv[1],4096,result.text))return false;
    result.found=true;
   }
  }
  if(result.found){auto a=result.text.find_first_not_of(" \t\r\n"),b=result.text.find_last_not_of(" \t\r\n");
   result.text=a==result.text.npos?std::string{}:result.text.substr(a,b-a+1);
  }
  Index after;uint32_t namePointer=0;std::string sectionName;
  if(!index(read,sectionPtr+0x2C,after)||!same(captured,after)||!unchanged(read,object,header)||
     !read(sectionPtr+0xC,&namePointer,4)||!string(read,namePointer,128,sectionName)||name(sectionName)!=query.first)return false;
  if(published&&progress(read,0)!=published)return false;
  failedValues_.erase(query);if(values_.size()>=8192)values_.clear();values_[query]=result;out=result.text;return result.found;
 }
};
// File fallback is used only when the live key is unavailable. An explicitly
// empty live value remains empty instead of reviving a stale value on disk.
template<class Read>class EffectiveINI {
 Read read_;uint32_t address_;bool indirect_;uint64_t generation_=0;ArtINI disk_;LiveINI live_;
public:
 EffectiveINI(Read read,uint32_t address,bool indirect=false):read_(read),address_(address),indirect_(indirect){}
 void clear(){disk_.clear();live_.clear();}
 void parse(const std::vector<uint8_t>&bytes){disk_.parse(bytes);}
 bool parsePinned(ArchiveByteBank::Bytes bytes){return disk_.parsePinned(std::move(bytes));}
 void generation(uint64_t n){generation_=n;}
 void beginPresentation(uint64_t now=0,uint64_t retryInterval=0){live_.beginPresentation(now,retryInterval);}
 LiveINI::IndexDiagnostics indexDiagnostics()const{return live_.indexDiagnostics();}
 bool live(const std::string&s,const std::string&k,std::string&out){
  uint32_t object=address_;if(indirect_&&!read_(address_,&object,4))return false;
  return live_.get(read_,object,generation_,s,k,out);
 }
 std::string get(const std::string&s,const std::string&k){std::string out;return live(s,k,out)?out:disk_.get(s,k);}
 bool yes(const std::string&s,const std::string&k){auto v=name(get(s,k));return v=="YES"||v=="TRUE"||v=="1";}
};
}}
