#pragma once
#include "game_archive.h"
#include <map>
#include <sstream>
namespace external { namespace assets {
// Small read-only INI view for art lookup. Values retain their original text;
// sections/keys are case independent like the original loader.
class ArtINI {
 std::map<std::string,std::map<std::string,std::string>> sections_;
 std::shared_ptr<const ArtINI> shared_;
 ArchiveByteBank::Bytes source_;
 static std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");return a==s.npos?std::string{}:s.substr(a,b-a+1);}
public:
 void clear(){sections_.clear();shared_.reset();source_.reset();}
 bool parsePinned(ArchiveByteBank::Bytes bytes);
 const std::shared_ptr<const ArtINI>& parsedPin()const{return shared_;}
 void parse(const std::vector<uint8_t>&data){if(shared_){sections_=shared_->sections_;shared_.reset();source_.reset();}std::istringstream input(std::string(data.begin(),data.end()));std::string line,section;
  while(std::getline(input,line)){if(line.size()>16384)continue;auto comment=line.find(';');if(comment!=line.npos)line.resize(comment);line=trim(line);if(line.empty())continue;
   if(line.front()=='['&&line.back()==']'){section=name(trim(line.substr(1,line.size()-2)));continue;}
   auto equal=line.find('=');if(section.empty()||equal==line.npos)continue;auto key=name(trim(line.substr(0,equal)));if(!key.empty())sections_[section][key]=trim(line.substr(equal+1));
  }
 }
 bool find(const std::string&s,const std::string&k,std::string&out)const{if(shared_)return shared_->find(s,k,out);out.clear();auto i=sections_.find(name(s));if(i==sections_.end())return false;auto j=i->second.find(name(k));if(j==i->second.end())return false;out=j->second;return true;}
 std::string get(const std::string&s,const std::string&k)const{std::string out;find(s,k,out);return out;}
 // Disk diagnostics can enumerate Rules type sections without inventing IDs
 // or touching any native type table.
 std::vector<std::string> sectionValues(const std::string&s)const{
  if(shared_)return shared_->sectionValues(s);
  std::vector<std::string> values;auto it=sections_.find(name(s));
  if(it!=sections_.end())for(const auto&kv:it->second)if(!kv.second.empty())values.push_back(kv.second);
  return values;
 }
 bool yes(const std::string&s,const std::string&k)const{auto v=name(get(s,k));return v=="YES"||v=="TRUE"||v=="1";}
 size_t storageBytes()const{
  size_t result=sizeof(ArtINI);
  for(const auto&section:sections_){
   result+=sizeof(section)+section.first.capacity()+4*sizeof(void*);
   for(const auto&kv:section.second)result+=sizeof(kv)+kv.first.capacity()+kv.second.capacity()+4*sizeof(void*);
  }
  return result;
 }
};
// Keyed by the exact immutable archive-byte owner, not just a name,
// PID, hash or game frame. File overrides therefore get distinct parses.
class ParsedIniBank {
 using Bytes=ArchiveByteBank::Bytes;
 using Pin=std::shared_ptr<const ArtINI>;
 struct Entry {Pin parsed;size_t bytes;uint64_t used;};
 std::mutex mutex_;
 std::map<Bytes,Entry,std::owner_less<Bytes>> entries_;
 std::set<Bytes,std::owner_less<Bytes>> building_;
 size_t bytes_=0;uint64_t serial_=0;
 static constexpr size_t Budget=32u*1024u*1024u;
 struct Flight{ParsedIniBank&bank;const Bytes&key;~Flight(){std::lock_guard<std::mutex>lock(bank.mutex_);bank.building_.erase(key);}};
public:
 Pin acquire(const Bytes&bytes){
  if(!bytes)return {};
  {
   std::lock_guard<std::mutex>lock(mutex_);
   auto hit=entries_.find(bytes);if(hit!=entries_.end()){hit->second.used=++serial_;return hit->second.parsed;}
   if(!building_.insert(bytes).second)return {}; // another worker is parsing; no wait
  }
  Flight flight{*this,bytes};auto parsed=std::make_shared<ArtINI>();parsed->parse(*bytes);
  const size_t cost=parsed->storageBytes()+bytes->size();
  if(cost>Budget)return parsed;
  std::vector<Pin> retired;
  {
   std::lock_guard<std::mutex>lock(mutex_);
   while(!entries_.empty()&&(entries_.size()>=32||cost>Budget-bytes_)){
    auto oldest=std::min_element(entries_.begin(),entries_.end(),[](const auto&a,const auto&b){return a.second.used<b.second.used;});
    retired.push_back(std::move(oldest->second.parsed));bytes_-=oldest->second.bytes;entries_.erase(oldest);
   }
   entries_.emplace(bytes,Entry{parsed,cost,++serial_});bytes_+=cost;
  }
  return parsed;
 }
};
inline ParsedIniBank& parsedIniBank(){static ParsedIniBank bank;return bank;}
inline bool ArtINI::parsePinned(ArchiveByteBank::Bytes bytes){
 if(!bytes){clear();return true;}
 if(shared_&&source_==bytes)return true;
 clear();auto parsed=parsedIniBank().acquire(bytes);
 if(!parsed)return false;
 shared_=std::move(parsed);source_=std::move(bytes);return true;
}
}}
