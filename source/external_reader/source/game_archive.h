#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <tuple>
#include <list>
#include <mutex>
#include <memory>
#include "mix_crypto.h"
namespace external { namespace assets {
// Host-only shared archive bytes. Identity includes the installation and
// actual archive-index fingerprint; neither a game frame nor a pointer is
// a resource identity. Pins remain immutable across cache eviction.
class ArchiveByteBank {
public:
 using Key=std::tuple<std::wstring,uint64_t,std::string>;
 using Bytes=std::shared_ptr<const std::vector<uint8_t>>;
private:
 struct Entry{Bytes bytes;std::list<Key>::iterator used;};
 std::mutex mutex_;
 std::map<Key,Entry> entries_;
 std::map<Key,std::weak_ptr<std::mutex>> flights_;
 unsigned flightSweep_=0;
 std::list<Key> lru_;
 size_t bytes_=0,budget_;
 void touch(std::map<Key,Entry>::iterator i){lru_.splice(lru_.end(),lru_,i->second.used);}
public:
 explicit ArchiveByteBank(size_t budget=256u*1024u*1024u):budget_(budget){}
 // Serialize only the first load of this exact asset, never different
 // resource identities or the entire render bank. No disk IO under mutex_.
 template<class Load>Bytes load(const Key&key,Load read){
  if(auto hit=get(key))return hit;
  std::shared_ptr<std::mutex> flight;
  {
   std::lock_guard<std::mutex>lock(mutex_);
   if(++flightSweep_%256==0){
    for(auto i=flights_.begin();i!=flights_.end();){
     if(i->second.expired())i=flights_.erase(i);else ++i;
    }
   }
   auto&weak=flights_[key];flight=weak.lock();
   if(!flight){flight=std::make_shared<std::mutex>();weak=flight;}
  }
  std::lock_guard<std::mutex> lane(*flight);
  if(auto hit=get(key))return hit;
  auto data=std::make_shared<std::vector<uint8_t>>();
  if(!read(*data))return {};
  return put(key,std::move(data));
 }
 Bytes get(const Key&key){
  std::lock_guard<std::mutex>lock(mutex_);auto i=entries_.find(key);
  if(i==entries_.end())return {};touch(i);return i->second.bytes;
 }
 Bytes put(const Key&key,Bytes data){
  if(!data)return {};
  std::lock_guard<std::mutex>lock(mutex_);
  auto i=entries_.find(key);if(i!=entries_.end()){touch(i);return i->second.bytes;}
  if(data->size()>budget_||data->empty())return data;
  // Also bound entries independently of byte sizes.
  while(!lru_.empty()&&(data->size()>budget_-bytes_||entries_.size()>=32768)){
   auto old=entries_.find(lru_.front());bytes_-=old->second.bytes->size();
   entries_.erase(old);lru_.pop_front();
  }
  lru_.push_back(key);entries_.emplace(key,Entry{data,std::prev(lru_.end())});bytes_+=data->size();return data;
 }
};
inline ArchiveByteBank& archiveBytes(){static ArchiveByteBank bank;return bank;}
// A retained source owns a read-only pin rather than a private byte vector.
// Clearing or replacing a pin never modifies bytes held by another reader.
class SharedBytes {
 ArchiveByteBank::Bytes bytes_;
public:
 SharedBytes()=default;
 explicit SharedBytes(ArchiveByteBank::Bytes bytes):bytes_(std::move(bytes)){}
 SharedBytes&operator=(std::vector<uint8_t> bytes){
  bytes_=bytes.empty()?ArchiveByteBank::Bytes{}:std::make_shared<const std::vector<uint8_t>>(std::move(bytes));return *this;
 }
 const ArchiveByteBank::Bytes&pin()const{return bytes_;}
 const std::vector<uint8_t>&view()const{static const std::vector<uint8_t>empty;return bytes_?*bytes_:empty;}
 const uint8_t*data()const{return view().data();}
 size_t size()const{return view().size();}
 bool empty()const{return view().empty();}
 void clear(){bytes_.reset();}
};
inline std::string name(std::string s){for(auto&c:s)if(c>='a'&&c<='z')c-=32;return s;}
inline bool safe(const std::string&s){return !s.empty()&&s.size()<128&&s.find_first_of("/\\:")==std::string::npos&&s!="."&&s!="..";}
// MIX node names may include the game's installation path. Use only the
// basename as an archive identity; disk access remains confined to game root.
// Read immutable resource names in page-bounded blocks. Fall back to exact
// bytes only if a resource terminator lies next to inaccessible storage.
// Never use this helper to supplement an incomplete dynamic world snapshot.
template<class Read>bool resourceNameFallback(Read read,uint32_t address,size_t limit,std::string&out){
 out.clear();if(address<0x10000||!limit||limit>8192)return false;
 for(size_t done=0;done<limit;){
  if(uint64_t(address)+done>=0x80000000ull)return false;
  const auto at=address+uint32_t(done);
  const auto count=std::min({size_t(64),limit-done,size_t(4096-(at&4095u))});
  char bytes[64]{};
  if(read(at,bytes,count)){
   const auto*end=static_cast<const char*>(std::memchr(bytes,0,count));
   if(end){out.append(bytes,size_t(end-bytes));return true;}
   out.append(bytes,count);done+=count;
  }else{
   // A bounded resource may publish only through its terminator. Once a
   // wide read fails, finish this block with exact bytes, rather than retry
   // the same oversized range at every successive character.
   for(size_t i=0;i<count;++i){
    char c=0;if(!read(at+uint32_t(i),&c,1))return false;
    if(!c)return true;out.push_back(c);
   }
   done+=count;
  }
 }
 return false;
}
// A publication-aware reader knows the true end of the string. The
// legacy callback remains for disk/synthetic fixtures and other readers.
template<class Read>auto resourceNameImpl(Read&read,uint32_t address,size_t limit,std::string&out,int)
 ->decltype(read.cstring(address,limit,out)){return read.cstring(address,limit,out);}
template<class Read>bool resourceNameImpl(Read&read,uint32_t address,size_t limit,std::string&out,long){return resourceNameFallback(read,address,limit,out);}
template<class Read>bool resourceName(Read read,uint32_t address,size_t limit,std::string&out){return resourceNameImpl(read,address,limit,out,0);}
inline std::string archiveName(std::string s){auto p=s.find_last_of("/\\");if(p!=std::string::npos)s.erase(0,p+1);return safe(s)?name(s):std::string{};}
inline std::vector<std::string> standardArchives(){
 std::vector<std::string> out={"RA2MD.MIX","RA2.MIX","LANGMD.MIX","LANGUAGE.MIX","CACHEMD.MIX","CACHE.MIX","LOCALMD.MIX","LOCAL.MIX","CONQMD.MIX","CONQUER.MIX","GENERICMD.MIX","GENERIC.MIX","CAMEOMD.MIX","CAMEO.MIX","ISOGENMD.MIX","ISOGEN.MIX"};
 const char*theaters[][4]={{"TEMPERAT","ISOTEMP","ISOTEM","TEM"},{"SNOW","ISOSNOW","ISOSNO","SNO"},{"URBAN","ISOURB","ISOURB","URB"},{"DESERT","ISODES","ISODES","DES"},{"URBANN","ISOUBN","ISOUBN","UBN"},{"LUNAR","ISOLUN","ISOLUN","LUN"}};
 for(auto&t:theaters){for(int i:{0,1,3})out.emplace_back(std::string(t[i])+".MIX");for(int i:{0,2})out.emplace_back(std::string(t[i])+"MD.MIX");}return out;
}
inline uint32_t word(const uint8_t*p){uint32_t n;memcpy(&n,p,4);return n;}
inline uint32_t hash(std::string s){s=name(s);size_t n=s.size(),r=n%4;if(r){s.push_back(char(r));while(s.size()%4)s.push_back(s[n-r]);}uint32_t c=~0u;for(uint8_t b:s){c^=b;for(int i=0;i<8;++i)c=(c>>1)^(0xedb88320u&uint32_t(-int(c&1)));}return ~c;}
struct Entry {uint32_t id=0,offset=0,size=0;};
struct LiveIndex {std::string name;std::vector<Entry> entries;};
struct Slice {std::string file;uint64_t offset=0,size=0;};
struct Archive {std::string name;Slice slice;uint32_t start=0;int priority=0;std::vector<Entry> entries;bool truncatedNameDatabase=false;};
// The encrypted MIX directory is already decoded by the game. Only that
// bounded index is sampled; resource bytes always come from the original file.
// No call into the game loader and no dependency on loaded SHP/VXL/TMP data.
template<class Read>std::vector<LiveIndex> indices(Read read){
 auto get=[&](uint32_t p){uint32_t n=0;read(p,&n,4);return n;};std::vector<LiveIndex> out;std::set<uint32_t> seen;
 uint32_t p=get(0xABEFD8+8);for(int n=0;n<512&&p>=0x10000&&seen.insert(p).second;++n){
  uint32_t next=get(p+4),filename=get(p+12),count=get(p+20),entries=get(p+32);if(!next)break;
  std::string text;const bool ok=resourceName(read,filename,1023,text);
  auto nm=ok?archiveName(text):std::string{};if(!nm.empty()&&count&&count<=65535&&entries>=0x10000){LiveIndex index;index.name=nm;index.entries.resize(count);if(read(entries,index.entries.data(),count*sizeof(Entry))&&get(p+32)==entries&&get(p+20)==count)out.push_back(std::move(index));}p=next;
 }return out;
}
inline int priority(const std::string&n){int serial=0;if(n.size()>8)for(size_t i=8;i<n.size()&&i<11&&n[i]>='0'&&n[i]<='9';++i)serial=serial*10+n[i]-'0';if(n.rfind("EXPANDMD",0)==0)return 50000+serial;if(n.rfind("ECACHEMD",0)==0)return 40000+serial;if(n=="RA2MD.MIX")return 30000;if(n=="RA2.MIX")return 10000;return 20000;}
class Directory {
 std::vector<Archive> archives;std::vector<LiveIndex> live;
 std::vector<std::string> mountFailures_;
 static bool locateIn(const Archive&a,const std::string&nm,Slice&out){
  uint32_t id=hash(nm);auto it=std::lower_bound(a.entries.begin(),a.entries.end(),id,[](auto&e,uint32_t n){return e.id<n;});
  if(it==a.entries.end()||it->id!=id)return false;out={a.slice.file,a.slice.offset+a.start+it->offset,it->size};return true;
 }
 template<class Read>bool encrypted(Archive&a,Read read){
  if(a.slice.size<92)return false;uint8_t source[80],key[56],first[8];
  if(!read(a.slice.file,a.slice.offset+4,source,80)||!read(a.slice.file,a.slice.offset+84,first,8))return false;
  mixcrypto::key(source,key);mixcrypto::Blowfish fish(key);fish.decrypt(first,8);
  unsigned count=unsigned(first[0])|(unsigned(first[1])<<8);if(!count)return false;
  unsigned size=(6+count*12+7)&~7u;a.start=84+size;if(a.start>a.slice.size)return false;
  std::vector<uint8_t> bytes(size);if(!read(a.slice.file,a.slice.offset+84,bytes.data(),size))return false;fish.decrypt(bytes.data(),size);
  a.entries.resize(count);memcpy(a.entries.data(),bytes.data()+6,count*12);return true;
 }
 template<class Read>void customNames(const Archive&a,std::vector<std::string>&names,Read read)const{
  Slice db;if(!locateIn(a,"LOCAL MIX DATABASE.DAT",db)||db.size<52||db.size>1024*1024)return;
  std::vector<uint8_t> bytes(size_t(db.size));if(!read(db.file,db.offset,bytes.data(),bytes.size()))return;
  const uint8_t signature[]={0x58,0x43,0x43,0x20,0x62,0x79,0x20,0x4f,0x6c,0x61,0x66,0x20,0x76,0x61,0x6e,0x20,0x64,0x65,0x72,0x20,0x53,0x70,0x65,0x6b,0x1a,0x04,0x17,0x27,0x10,0x19,0x80,0};
  if(memcmp(bytes.data(),signature,sizeof signature))return;
  unsigned count=word(bytes.data()+48);if(count>65535)return;size_t at=52;std::vector<std::string> found;
  for(unsigned i=0;i<count;++i){size_t start=at;while(at<bytes.size()&&bytes[at])++at;if(at==bytes.size())return;
   if(at-start<128){std::string nm(reinterpret_cast<char*>(bytes.data()+start),at-start);nm=name(nm);if(safe(nm)&&nm.size()>4&&nm.compare(nm.size()-4,4,".MIX")==0)found.push_back(std::move(nm));}++at;
  }
  names.insert(names.end(),found.begin(),found.end());
 }
public:
 void clear(){archives.clear();live.clear();mountFailures_.clear();}
 template<class Read>bool mount(const std::string&nm,Slice file,int rank,Read read){
  uint8_t header[10]{};if(!safe(nm)||file.size<10||!read(file.file,file.offset,header,10))return false;
  unsigned flags=word(header);bool classic=(flags&65535)!=0,encrypted=!classic&&(flags&0x20000);Archive a;a.name=name(nm);a.slice=file;a.priority=rank;
  if(encrypted){
   if(!this->encrypted(a,read)){
    // Compatibility fallback for custom game-decoded directories. Never use
    // an ambiguous basename shared by several live archive nodes.
    const LiveIndex*index=nullptr;for(const auto&i:live)if(i.name==a.name){if(index)return false;index=&i;}
    if(!index||index->entries.empty()||index->entries.size()>65535)return false;
    a.entries=index->entries;a.start=84+((6+a.entries.size()*12+7)&~size_t(7));
   }
  }
  else{unsigned at=classic?0:4,count=header[at]|unsigned(header[at+1])<<8;if(!count||count>65535)return false;a.start=at+6+count*12;if(a.start>file.size)return false;a.entries.resize(count);if(!read(file.file,file.offset+at+6,a.entries.data(),count*12))return false;}
  if(a.start>file.size)return false;
  // XCC's optional filename database may be truncated at EOF while all
  // actual game payloads are intact (observed in real LANGUAGE/LANGMD).
  // Accept only that exact metadata record, never arbitrary short assets.
  const uint64_t body=file.size-a.start;
  for(auto it=a.entries.begin();it!=a.entries.end();){
   const uint64_t end=uint64_t(it->offset)+it->size;
   if(end<=body){++it;continue;}
   if(a.truncatedNameDatabase||it->id!=hash("LOCAL MIX DATABASE.DAT")||
      it->offset>body||body-it->offset<52||it->size>1024*1024)return false;
   // Must be the final non-overlapping resource, with a real XCC header.
   for(auto other=a.entries.begin();other!=a.entries.end();++other)
    if(other!=it&&uint64_t(other->offset)+other->size>it->offset)return false;
   uint8_t db[52]{};
   const uint8_t signature[]={0x58,0x43,0x43,0x20,0x62,0x79,0x20,0x4f,0x6c,0x61,0x66,0x20,0x76,0x61,0x6e,0x20,0x64,0x65,0x72,0x20,0x53,0x70,0x65,0x6b,0x1a,0x04,0x17,0x27,0x10,0x19,0x80,0};
   if(!read(file.file,file.offset+a.start+it->offset,db,sizeof db)||
      memcmp(db,signature,sizeof signature)||word(db+32)!=it->size)return false;
   a.truncatedNameDatabase=true;
   it=a.entries.erase(it); // no consumer may read the invalid extent
  }
  if(a.entries.empty())return false;
  std::sort(a.entries.begin(),a.entries.end(),[](auto&a,auto&b){return a.id<b.id;});archives.push_back(std::move(a));return true;
 }
 bool locate(std::string nm,Slice&out)const{for(const auto&a:archives)if(locateIn(a,nm,out))return true;return false;}
 std::vector<std::pair<std::string,Slice>> locations(const std::string&nm)const{
  std::vector<std::pair<std::string,Slice>> out;std::set<std::tuple<std::string,uint64_t,uint64_t>> seen;
  for(const auto&a:archives){Slice s;if(locateIn(a,nm,s)&&seen.emplace(s.file,s.offset,s.size).second)out.emplace_back(a.name,s);}
  return out;
 }
 // Only explicitly validated UI assets use this path. Generic world artwork
 // keeps native precedence. Invalid higher-priority copies cannot mask a
 // usable lower-priority cameo with the very same filename.
 template<class Read,class Valid>bool loadValidated(const std::string&nm,std::vector<uint8_t>&out,Read read,Valid valid,bool skipFirst=false)const{
  if(!safe(nm))return false;
  std::set<std::tuple<std::string,uint64_t,uint64_t>> seen;
  for(const auto&a:archives){Slice s;if(!locateIn(a,nm,s)||!seen.emplace(s.file,s.offset,s.size).second)continue;
   if(skipFirst){skipFirst=false;continue;}
   if(!s.size||s.size>8*1024*1024)continue;
   std::vector<uint8_t> bytes(size_t(s.size),0);
   if(read(s.file,s.offset,bytes.data(),bytes.size())&&valid(nm,bytes)){out=std::move(bytes);return true;}
  }return false;
 }
 template<class Read>void build(std::vector<Slice> files,std::vector<LiveIndex> decoded,Read read,bool recoverDiskCameos=false){
  clear();archives.reserve(512);live=std::move(decoded);std::sort(files.begin(),files.end(),[](auto&a,auto&b){int x=priority(name(a.file)),y=priority(name(b.file));return x==y?name(a.file)>name(b.file):x>y;});
  using Identity=std::tuple<std::string,uint64_t,uint64_t>;std::set<Identity> mounted;
  auto attach=[&](const std::string&nm,const Slice&s,int rank){auto id=Identity{name(s.file),s.offset,s.size};if(archives.size()>=512||!mounted.insert(id).second)return false;if(mount(nm,s,rank,read))return true;if(mountFailures_.size()<128)mountFailures_.push_back(s.file+"/"+nm);return false;};
  for(const auto&f:files)attach(name(f.file),f,priority(name(f.file)));
  auto standard=standardArchives();for(const auto&i:live)standard.push_back(i.name);
  size_t first=0,end=archives.size();
  for(int depth=0;depth<4&&first<end;++depth){
   for(size_t i=first;i<end;++i){const auto&a=archives[i];auto names=standard;customNames(a,names,read);
    std::sort(names.begin(),names.end());names.erase(std::unique(names.begin(),names.end()),names.end());
    for(const auto&nm:names){Slice s;if(locateIn(a,nm,s))attach(nm,s,a.priority);}
   }
   first=end;end=archives.size();
  }
  // Some localized/repacked language archives omit the XCC name database
  // or rename the cameo subarchive. Recover only candidates whose actual
  // index contains a known RA2/YR cameo. Never use this discovery on the
  // native/render path or interpret arbitrary payloads as resources.
  if(recoverDiskCameos){
   auto evidence=[&](const Archive&a){
    Slice hit;unsigned count=0;
    for(const char*n:{"GIICON.SHP","ADOGICON.SHP","NWEPICON.SHP","INITICON.SHP","BRUTICON.SHP","YCLNICON.SHP"})
     if(locateIn(a,n,hit)&&hit.size>=32&&hit.size<=1024*1024)++count;
    return count>=2;
   };
   bool base=false,yr=false;Slice hit;
   for(const auto&a:archives){base|=locateIn(a,"GIICON.SHP",hit)||locateIn(a,"ADOGICON.SHP",hit);yr|=locateIn(a,"INITICON.SHP",hit)||locateIn(a,"BRUTICON.SHP",hit);}
   if(!base||!yr){
    const size_t parents=archives.size();unsigned probes=0,attempts=0;
    for(size_t i=0;i<parents&&probes<4096&&attempts<64;++i){
     const auto&a=archives[i];
     if(a.name.rfind("LANG",0)!=0)continue;
     for(const auto&e:a.entries){
      if(probes>=4096||attempts>=64||archives.size()>=512)break;
      if(e.size<128||e.size>32u*1024u*1024u)continue;
      Slice candidate{a.slice.file,a.slice.offset+a.start+e.offset,e.size};
      Identity key{name(candidate.file),candidate.offset,candidate.size};
      if(mounted.count(key))continue;
      uint8_t h[10]{};++probes;if(!read(candidate.file,candidate.offset,h,sizeof h))continue;
      const auto flags=word(h);const bool classic=(flags&65535)!=0;
      if(!classic&&flags!=0&&flags!=0x10000&&flags!=0x20000&&flags!=0x30000)continue;
      if(classic||!(flags&0x20000)){
       const unsigned at=classic?0:4,count=unsigned(h[at])|(unsigned(h[at+1])<<8);
       const uint64_t start=at+6ull+12ull*count,body=word(h+at+2);
       if(count<2||start+body>candidate.size||candidate.size-start-body>20)continue;
      }
      ++attempts;
      const std::string label="RECOVERED-CAMEO-"+std::to_string(e.id)+".MIX";
      if(!mount(label,candidate,a.priority,read))continue;
      if(!evidence(archives.back())){archives.pop_back();continue;}
      mounted.insert(std::move(key));
     }
    }
   }
  }
  // A child is identified by its file extent, not its basename. An expansion's
  // LOCALMD.MIX must override individual files without hiding base-only files
  // in RA2MD.MIX's different LOCALMD.MIX.
  std::stable_sort(archives.begin(),archives.end(),[](auto&a,auto&b){return a.priority>b.priority;});
 }
 template<class Read>bool load(const std::string&nm,std::vector<uint8_t>&out,Read read,uint64_t looseSize)const{
  out.clear();if(!safe(nm))return false;Slice s;if(looseSize)s={nm,0,looseSize};else if(!locate(nm,s))return false;
  if(!s.size||s.size>8*1024*1024)return false;std::vector<uint8_t> bytes(size_t(s.size),0);if(!read(s.file,s.offset,bytes.data(),bytes.size()))return false;out=std::move(bytes);return true;
 }
 std::vector<std::string> mountedNames()const{std::vector<std::string> out;for(const auto&a:archives)out.push_back(a.slice.file+"/"+a.name+"("+std::to_string(a.entries.size())+")"+(a.truncatedNameDatabase?"[XCC-DB-TRUNCATED]":""));return out;}
 const std::vector<std::string>& mountFailures()const{return mountFailures_;}
 size_t count()const{return archives.size();}
 size_t storageBytes()const{
  size_t bytes=sizeof(Directory)+archives.capacity()*sizeof(Archive)+live.capacity()*sizeof(LiveIndex);
  for(const auto&a:archives)bytes+=a.entries.capacity()*sizeof(Entry)+a.name.capacity()+a.slice.file.capacity();
  for(const auto&i:live)bytes+=i.entries.capacity()*sizeof(Entry)+i.name.capacity();
  return bytes;
 }
};
// Completed archive indices are immutable installation resources. A
// consumer never waits for another consumer's disk IO; on a concurrent
// cold miss it retries acquisition instead of building the same directory.
class DirectoryBank {
public:
 using Key=std::pair<std::wstring,uint64_t>;
 using Pin=std::shared_ptr<const Directory>;
 struct Acquisition {Pin directory;bool pending=false,complete=false;};
private:
 struct Entry {Pin directory;size_t bytes;uint64_t used;};
 std::mutex mutex_;
 std::map<Key,Entry> entries_;
 std::set<Key> building_;
 size_t bytes_=0,budget_;uint64_t serial_=0;
 struct Flight {
  DirectoryBank&bank;const Key&key;
  ~Flight(){std::lock_guard<std::mutex>lock(bank.mutex_);bank.building_.erase(key);}
 };
public:
 explicit DirectoryBank(size_t budget=64u*1024u*1024u):budget_(budget){}
 template<class Build>Acquisition acquire(const Key&key,Build build){
  {
   std::lock_guard<std::mutex>lock(mutex_);
   auto found=entries_.find(key);
   if(found!=entries_.end()){found->second.used=++serial_;return {found->second.directory,false,true};}
   if(!building_.insert(key).second)return {{},true};
  }
  Flight flight{*this,key};
  auto next=std::make_shared<Directory>();
  // Incomplete or unreadable directories remain private to the caller,
  // never poisoning other contexts' shared resource cache.
  if(!build(*next)||!next->count())return {next,false};
  const auto bytes=next->storageBytes();
  if(bytes>budget_)return {next,false,true};
  std::vector<Pin> retired;
  {
   std::lock_guard<std::mutex>lock(mutex_);
   while(!entries_.empty()&&(entries_.size()>=8||bytes>budget_-bytes_)){
    auto oldest=std::min_element(entries_.begin(),entries_.end(),[](const auto&a,const auto&b){return a.second.used<b.second.used;});
    retired.push_back(std::move(oldest->second.directory));bytes_-=oldest->second.bytes;entries_.erase(oldest);
   }
   entries_.emplace(key,Entry{next,bytes,++serial_});bytes_+=bytes;
  }
  return {next,false,true};
 }
};
inline DirectoryBank& archiveDirectories(){static DirectoryBank bank;return bank;}
}}
