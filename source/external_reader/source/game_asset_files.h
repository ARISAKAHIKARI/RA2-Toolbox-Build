#pragma once
#include "game_archive.h"
#include <windows.h>
namespace external { namespace assets {
// Share one completed resource observation across Host consumers. The
// directory contains no process pointers; its live-index discovery must
// nevertheless be scoped to the exact connection and match.
struct SourceObservation {
 DirectoryBank::Pin directory;
 uint64_t fingerprint=0,metadata=0;
 uint32_t observed=0;
 bool complete=false,pending=false;
};
class SourceObservationBank {
public:
 using Key=std::tuple<std::wstring,uint32_t,uint32_t,uint64_t>;
private:
 std::mutex mutex_;
 std::map<Key,SourceObservation> entries_;
 std::set<Key> building_;
 struct Flight {SourceObservationBank&bank;const Key&key;~Flight(){std::lock_guard<std::mutex>lock(bank.mutex_);bank.building_.erase(key);}};
public:
 template<class Observe>SourceObservation acquire(const Key&key,uint32_t now,Observe observe){
  // Legacy readers without a connection generation cannot safely share
  // process-derived observations across PID reuse.
  if(!std::get<3>(key))return observe();
  {
   std::lock_guard<std::mutex>lock(mutex_);
   auto hit=entries_.find(key);
   if(hit!=entries_.end()&&uint32_t(now-hit->second.observed)<(hit->second.complete?5000u:500u))return hit->second;
   if(!building_.insert(key).second){SourceObservation pending;pending.pending=true;return pending;}
  }
  Flight flight{*this,key};auto result=observe();
  // Cache a failed observation briefly, not its precedence as truth.
  // Multiple Host workers must not perform the same incomplete index walk.
  if(result.complete||(!result.pending&&!result.directory)){
   std::lock_guard<std::mutex>lock(mutex_);
   if(entries_.size()>=16&&!entries_.count(key)){
    auto oldest=std::max_element(entries_.begin(),entries_.end(),[&](const auto&a,const auto&b){
     return uint32_t(now-a.second.observed)<uint32_t(now-b.second.observed);
    });entries_.erase(oldest);
   }
   entries_[key]=result;
  }
  return result;
 }
};
inline SourceObservationBank& sourceObservations(){static SourceObservationBank bank;return bank;}
// Installation-only provisional views must never poison the authoritative
// live-index observation bank, even when the same process/epoch is used.
inline SourceObservationBank& diskSourceObservations(){static SourceObservationBank bank;return bank;}
class Files {
 std::wstring root;DirectoryBank::Pin directory;uint32_t last=0,epoch=0,process=0,interval_=5000;uint64_t fingerprint=0,metadataFingerprint=0,connection_=0;
 bool pending_=false,complete_=false,attempted_=false,diskOnly_=false;
 // Positive alternate-copy cache; installation/resource revision scopes it.
 uint64_t alternateRevision_=0;
 std::map<std::string,ArchiveByteBank::Bytes> validAlternates_;
 template<class R>static auto connection(R&r,int)->decltype(uint64_t(r.generation())){return uint64_t(r.generation());}
 template<class R>static uint64_t connection(R&,long){return 0;}
 template<class R,class F>static auto readIndexName(R&r,F,uint32_t p,size_t limit,std::string&out,int)->decltype(r.cstring(p,limit,out)){return r.cstring(p,limit,out);}
 template<class R,class F>static bool readIndexName(R&,F read,uint32_t p,size_t limit,std::string&out,long){return resourceNameFallback(read,p,limit,out);}
 struct LooseStamp {
  uint64_t size=0,modified=0,created=0;bool exists=false;
  bool operator==(const LooseStamp&o)const{return size==o.size&&modified==o.modified&&created==o.created&&exists==o.exists;}
  bool cacheable()const{return exists&&size&&modified;}
 };
 LooseStamp looseStamp(const std::string&nm)const{
  if(!safe(nm))return {};WIN32_FILE_ATTRIBUTE_DATA a{};
  const auto p=root+std::wstring(nm.begin(),nm.end());
  if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&a)||(a.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return {};
  return {(uint64_t(a.nFileSizeHigh)<<32)|a.nFileSizeLow,
   (uint64_t(a.ftLastWriteTime.dwHighDateTime)<<32)|a.ftLastWriteTime.dwLowDateTime,
   (uint64_t(a.ftCreationTime.dwHighDateTime)<<32)|a.ftCreationTime.dwLowDateTime,true};
 }
 bool read(const std::string&nm,uint64_t offset,void*out,size_t n)const{
  if(!safe(nm)||n>8*1024*1024)return false;std::wstring p=root+std::wstring(nm.begin(),nm.end());HANDLE f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;
  LARGE_INTEGER pos;pos.QuadPart=offset;DWORD got=0;bool ok=SetFilePointerEx(f,pos,nullptr,FILE_BEGIN)&&ReadFile(f,out,DWORD(n),&got,nullptr)&&got==n;CloseHandle(f);return ok;
 }
public:
 void clear(){validAlternates_.clear();alternateRevision_=0;root.clear();directory.reset();last=epoch=process=0;fingerprint=metadataFingerprint=connection_=0;pending_=complete_=attempted_=diskOnly_=false;interval_=5000;}
 template<class Reader>void update(Reader&r,uint32_t pid,uint32_t match,bool diskOnly=false,bool requireVerified=false){
  const uint32_t now=GetTickCount();const auto generation=connection(r,0);
  if(pid==process&&match==epoch&&connection_==generation&&diskOnly_==diskOnly&&attempted_&&uint32_t(now-last)<interval_)return;
  if(pid!=process||match!=epoch||connection_!=generation||diskOnly_!=diskOnly)clear();process=pid;epoch=match;connection_=generation;diskOnly_=diskOnly;
  attempted_=true;last=now;
  wchar_t path[32768]{};DWORD n=32768;
  if(!r.imagePath(path,&n)){pending_=true;interval_=250;return;}
  std::wstring nextRoot=path;size_t slash=nextRoot.find_last_of(L"\\/");
  if(slash==std::wstring::npos){pending_=true;interval_=250;return;}
  nextRoot.resize(slash+1);
  if(root!=nextRoot){directory.reset();fingerprint=metadataFingerprint=0;complete_=false;root=std::move(nextRoot);}
  auto observe=[&]()->SourceObservation{
  struct Stamp {Slice slice;uint64_t time;};std::vector<Stamp> stamps;
  WIN32_FIND_DATAW info{};HANDLE search=FindFirstFileW((root+L"*.mix").c_str(),&info);if(search!=INVALID_HANDLE_VALUE){do{if(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;std::wstring w=info.cFileName;if(w.size()>127||std::any_of(w.begin(),w.end(),[](wchar_t c){return c>127;}))continue;stamps.push_back({{std::string(w.begin(),w.end()),0,(uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow},(uint64_t(info.ftLastWriteTime.dwHighDateTime)<<32)|info.ftLastWriteTime.dwLowDateTime});}while(stamps.size()<512&&FindNextFileW(search,&info));FindClose(search);}
  std::sort(stamps.begin(),stamps.end(),[](const auto&a,const auto&b){return a.slice.file<b.slice.file;});
  bool observedAll=true;
  struct ObservedRead {
   Reader*reader;bool*complete;
   bool operator()(uint32_t p,void*out,size_t n)const{const bool ok=reader->readFresh(p,out,n);*complete=*complete&&ok;return ok;}
   bool cstring(uint32_t p,size_t limit,std::string&out)const{
    // Judge the semantic string result, not a failed speculative block.
    auto exact=[&](uint32_t at,void*dest,size_t n){return reader->readFresh(at,dest,n);};
    const bool ok=Files::readIndexName(*reader,exact,p,limit,out,0);*complete=*complete&&ok;return ok;
   }
  };
  std::vector<LiveIndex> decoded;
  if(!diskOnly)decoded=indices(ObservedRead{&r,&observedAll});
  if(requireVerified&&!observedAll)return {{},0,0,now,false,false};
  // Re-scan metadata, but do not repeat RSA/Blowfish and index reads every five
  // seconds while the installation and game's decoded directory are unchanged.
  uint64_t next=14695981039346656037ull;auto fold=[&](const void*p,size_t n){const auto*b=static_cast<const uint8_t*>(p);for(size_t i=0;i<n;++i){next^=b[i];next*=1099511628211ull;}};
  // A disk-only directory can have different precedence/mounts; namespace
  // its archive-byte and directory fingerprints away from native views.
  if(diskOnly){const char domain[]="disk-cameo-baseline";fold(domain,sizeof domain);}
  std::vector<Slice> files;for(const auto&s:stamps){fold(s.slice.file.c_str(),s.slice.file.size()+1);fold(&s.slice.size,sizeof s.slice.size);fold(&s.time,sizeof s.time);files.push_back(s.slice);}
  for(const auto&i:decoded){fold(i.name.c_str(),i.name.size()+1);uint32_t count=uint32_t(i.entries.size());fold(&count,sizeof count);fold(i.entries.data(),i.entries.size()*sizeof(Entry));}
  // Loose INI/CSF files outrank archived resources, but their metadata
  // changes do not require rebuilding all MIX indices. Publish a separate
  // revision so cached parsed Art/Rules and cameo mappings are invalidated.
  uint64_t metadata=14695981039346656037ull;
  auto foldMetadata=[&](const void*p,size_t n){const auto*b=static_cast<const uint8_t*>(p);for(size_t i=0;i<n;++i){metadata^=b[i];metadata*=1099511628211ull;}};
  for(const wchar_t*nm:{L"RULESMD.INI",L"RULES.INI",L"ARTMD.INI",L"ART.INI",L"RA2MD.CSF",L"RA2.CSF"}){
   WIN32_FILE_ATTRIBUTE_DATA attr{};const auto p=root+nm;
   const bool exists=GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&attr)&&!(attr.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY);
   foldMetadata(&exists,sizeof exists);if(exists){foldMetadata(&attr.ftLastWriteTime,sizeof attr.ftLastWriteTime);foldMetadata(&attr.nFileSizeHigh,sizeof attr.nFileSizeHigh);foldMetadata(&attr.nFileSizeLow,sizeof attr.nFileSizeLow);}
  }
  if(observedAll&&complete_&&next==fingerprint&&directory&&directory->count())
   return {directory,next,metadata,now,true,false};
  const auto result=archiveDirectories().acquire({root,next},[&](Directory&target){
   bool complete=observedAll;
   target.build(std::move(files),std::move(decoded),[&](auto&nm,uint64_t at,void*out,size_t n){
    const bool ok=read(nm,at,out,n);complete=complete&&ok;return ok;
   },diskOnly);return complete;
  });
  return {result.directory,next,metadata,now,observedAll&&result.complete,result.pending};
  };
  const auto result=(diskOnly?diskSourceObservations():sourceObservations()).acquire({root,pid,match,generation},now,observe);
  pending_=result.pending||!result.complete;
  if(!result.complete&&complete_&&directory){
   // Retain the last verified same-identity index and revision until a
   // complete replacement arrives. Do not promote a partial observation.
   interval_=result.pending?250:1000;return;
  }
  if(result.pending){interval_=250;return;}
  complete_=result.complete;
  directory=result.directory;metadataFingerprint=result.metadata;
  // A private partial directory may serve the old compatibility fallback,
  // but must not fill the global archive byte bank with partial precedence.
  fingerprint=result.complete?result.fingerprint:0;
  last=result.observed;interval_=result.complete?5000:1000;
 }
 std::wstring diagnosticLocations(const std::string&nm)const{
  if(!safe(nm))return L"unsafe";
  std::wstring result;const auto loose=looseStamp(nm);
  if(loose.exists)result=L"loose:"+std::wstring(nm.begin(),nm.end())+L"@0+"+std::to_wstring(loose.size);
  if(directory)for(const auto&hit:directory->locations(nm)){
   if(result.size()>700)break;if(!result.empty())result+=L",";
   result+=std::wstring(hit.second.file.begin(),hit.second.file.end())+L"/"+std::wstring(hit.first.begin(),hit.first.end())+L"@"+std::to_wstring(hit.second.offset)+L"+"+std::to_wstring(hit.second.size);
  }
  return result.empty()?L"not-indexed":result;
 }
 std::wstring diagnosticArchiveInventory()const{
  if(!directory)return L"no-directory";std::wstring out;
  auto append=[&](const std::string&s){if(out.size()<6000){if(!out.empty())out+=L",";out+=std::wstring(s.begin(),s.end());}};
  for(const auto&n:directory->mountedNames())append(n);
  for(const auto&n:directory->mountFailures())append("FAILED:"+n);
  return out;
 }
 size_t count()const{return directory?directory->count():0;}
 bool verified()const{return complete_;}
 DirectoryBank::Pin directoryPin()const{return directory;}
 bool pending()const{return pending_;}
 uint64_t revision()const{return fingerprint^(metadataFingerprint*0x9e3779b97f4a7c15ull)^(uint64_t(process)<<32)^epoch;}
 ArchiveByteBank::Bytes pin(const std::string&nm){
  if(root.empty()||!safe(nm))return {};
  const auto loose=looseStamp(nm);
  static const Directory emptyDirectory;
  const auto&source=directory?*directory:emptyDirectory;
  const auto readFile=[&](auto&file,uint64_t at,void*p,size_t n){return read(file,at,p,n);};
  if(loose.exists){
   // A newly created loose override always wins over a cached MIX member.
   // Only stable, nonzero timestamps are trusted for reusable file bytes.
   // Verify both bookends before publishing a new owner.
   if(!loose.size)return {};
   const auto loadLoose=[&](std::vector<uint8_t>&bytes){
    return source.load(nm,bytes,readFile,loose.size)&&looseStamp(nm)==loose;
   };
   if(loose.cacheable()){
    // ':' cannot appear in safe resource names, so this namespace cannot
    // collide with an archived name even if both revision values match.
    ArchiveByteBank::Key key{root,loose.modified,"loose:"+name(nm)+":"+std::to_string(loose.created)+":"+std::to_string(loose.size)};
    auto bytes=archiveBytes().load(key,loadLoose);
    return looseStamp(nm)==loose?bytes:ArchiveByteBank::Bytes{};
   }
   auto bytes=std::make_shared<std::vector<uint8_t>>();
   return loadLoose(*bytes)?ArchiveByteBank::Bytes(bytes):ArchiveByteBank::Bytes{};
  }
  const ArchiveByteBank::Key key{root,fingerprint,name(nm)};
  if(fingerprint&&pending_){
   // Previously pinned bytes remain valid for the retained revision, but
   // do not read new archive offsets until the current directory is verified.
   return archiveBytes().get(key);
  }
  if(fingerprint){
   auto bytes=archiveBytes().load(key,[&](std::vector<uint8_t>&out){return source.load(nm,out,readFile,0)&&!looseStamp(nm).exists;});
   return looseStamp(nm).exists?ArchiveByteBank::Bytes{}:bytes;
  }
  auto data=std::make_shared<std::vector<uint8_t>>();
  if(!source.load(nm,*data,readFile,0)||looseStamp(nm).exists)return {};
  return data;
 }
 // Positive UI metadata fallback: enumerate independent archived INI copies.
 // Do not change normal resource precedence or touch native game memory.
 std::vector<ArchiveByteBank::Bytes> pinMetadataCopies(const std::string&nm){
  std::vector<ArchiveByteBank::Bytes> out;
  if(!safe(nm))return out;
  if(auto first=pin(nm))out.push_back(first);
  if(!directory||pending_||!fingerprint)return out;
  for(const auto&hit:directory->locations(nm)){
   if(out.size()>=32)break;
   const auto&s=hit.second;if(!s.size||s.size>8*1024*1024)continue;
   ArchiveByteBank::Key key{root,fingerprint,"ini-copy:"+name(s.file)+":"+std::to_string(s.offset)+":"+std::to_string(s.size)};
   auto bytes=archiveBytes().load(key,[&](std::vector<uint8_t>&data){data.resize(size_t(s.size));return read(s.file,s.offset,data.data(),data.size());});
   if(bytes&&std::none_of(out.begin(),out.end(),[&](const auto&p){return p==bytes||*p==*bytes;}))out.push_back(bytes);
  }
  return out;
 }
 bool load(const std::string&nm,SharedBytes&out){auto bytes=pin(nm);if(!bytes)return false;out=SharedBytes(std::move(bytes));return true;}
 // Validate only consumer-specific resources, never globally redefine MIX
 // precedence. A verified alternate stays reusable until material revision
 // changes. Failed refreshes do not poison the primary byte bank.
 template<class Valid>bool loadValidated(const std::string&nm,std::vector<uint8_t>&out,Valid valid){
  if(!safe(nm))return false;
  if(alternateRevision_!=revision()){validAlternates_.clear();alternateRevision_=revision();}
  const auto key=name(nm);const auto loose=looseStamp(nm);
  if(!loose.exists){auto hit=validAlternates_.find(key);if(hit!=validAlternates_.end()){out=*hit->second;return true;}}
  auto primary=pin(nm);
  if(primary&&valid(nm,*primary)){out=*primary;return true;}
  if(!directory||pending_)return false;
  std::vector<uint8_t> bytes;
  if(!directory->loadValidated(nm,bytes,[&](auto&file,uint64_t at,void*p,size_t n){return read(file,at,p,n);},valid,bool(primary)&&!loose.exists))return false;
  if(!loose.exists&&looseStamp(nm)==loose){
   if(validAlternates_.size()>=512)validAlternates_.erase(validAlternates_.begin());
   validAlternates_[key]=std::make_shared<const std::vector<uint8_t>>(bytes);
  }
  out=std::move(bytes);return true;
 }
 // Legacy callers that require an owned/mutable buffer opt into a copy.
 bool load(const std::string&nm,std::vector<uint8_t>&out){auto bytes=pin(nm);if(!bytes)return false;out=*bytes;return true;}
};
// Installation and the published native directory are independent domains.
// Live inventory changes must not invalidate the installation directory.
// A verified live (or retained verified) entry wins; an unverified partial
// mount list cannot hide a working disk entry. Neither layer reads game bytes
// when looking up a file. The callers choose which evidence to use for names.
class LayeredFiles {
 Files published_,installation_;
public:
 void clear(){published_.clear();installation_.clear();}
 void clearPublished(){published_.clear();}
 template<class Live,class Disk>void update(Live&live,Disk&disk,uint32_t pid,uint32_t match){
  installation_.update(disk,pid,match,true);
  published_.update(live,pid,match,false,true);
 }
 template<class Disk>void updateInstallation(Disk&disk,uint32_t pid,uint32_t match){
  installation_.update(disk,pid,match,true);
 }
 template<class Valid>bool loadValidated(const std::string&nm,std::vector<uint8_t>&out,Valid valid){
  if(published_.verified()&&published_.loadValidated(nm,out,valid))return true;
  if(installation_.loadValidated(nm,out,valid))return true;
  return !published_.verified()&&published_.loadValidated(nm,out,valid);
 }
 Files& installation(){return installation_;}
 const Files& installation()const{return installation_;}
 bool pending()const{return published_.pending()||!published_.verified();}
 size_t count()const{return std::max(published_.count(),installation_.count());}
 DirectoryBank::Pin directoryPin()const{return published_.verified()?published_.directoryPin():installation_.directoryPin();}
 uint64_t revision()const{
  // Both inputs are material revisions, not publication serial numbers.
  return published_.revision()^(installation_.revision()*0xD6E8FEB86659FD93ull);
 }
 ArchiveByteBank::Bytes pin(const std::string&nm){
  if(published_.verified())if(auto bytes=published_.pin(nm))return bytes;
  if(auto bytes=installation_.pin(nm))return bytes;
  return published_.verified()?ArchiveByteBank::Bytes{}:published_.pin(nm);
 }
 bool load(const std::string&nm,SharedBytes&out){auto bytes=pin(nm);if(!bytes)return false;out=SharedBytes(std::move(bytes));return true;}
 bool load(const std::string&nm,std::vector<uint8_t>&out){auto bytes=pin(nm);if(!bytes)return false;out=*bytes;return true;}
};
}}
