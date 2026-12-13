#pragma once
#include "live_ini.h"
#include <set>
#include <functional>
namespace external { namespace assets {
class CameoCatalog {
 ArtINI rules_,art_,baseRules_,baseArt_;std::vector<ArtINI> extraRules_,extraArt_;std::function<bool(bool,const std::string&,const std::string&,std::string&)> live_;uint64_t revision_=0;bool loaded_=false;
 static bool usable(const std::string&s){auto n=name(s);return !n.empty()&&n!="NONE"&&n!="<NONE>"&&n!="NONE.SHP"&&n!="<NONE>.SHP"&&n!="NONE.PCX"&&n!="<NONE>.PCX"&&safe(n);}
public:
 bool ready()const{return loaded_;}
 void live(std::function<bool(bool,const std::string&,const std::string&,std::string&)> read){live_=std::move(read);}
 void clear(){rules_.clear();art_.clear();baseRules_.clear();baseArt_.clear();extraRules_.clear();extraArt_.clear();revision_=0;loaded_=false;}
 template<class Load>void update(Load load,uint64_t revision){
  if(loaded_&&revision_==revision)return;clear();revision_=revision;std::vector<uint8_t> bytes;
  const bool rulesReady=(load("RULESMD.INI",bytes)||load("RULES.INI",bytes))&&!bytes.empty();
  if(rulesReady)rules_.parse(bytes);
  const bool artReady=(load("ARTMD.INI",bytes)||load("ART.INI",bytes))&&!bytes.empty();
  if(artReady)art_.parse(bytes);
  if(load("RULES.INI",bytes))baseRules_.parse(bytes);
  if(load("ART.INI",bytes))baseArt_.parse(bytes);
  loaded_=rulesReady&&artReady;
 }
 template<class Pin>void updatePinned(Pin pin,uint64_t revision){
  if(loaded_&&revision_==revision)return;
  if(revision_!=revision){clear();revision_=revision;}
  auto rules=pin("RULESMD.INI");if(!rules)rules=pin("RULES.INI");
  auto art=pin("ARTMD.INI");if(!art)art=pin("ART.INI");
  // parsePinned(nullptr) means a successful clear, not a successful load.
  // A cold or partially published archive lookup must retry on the SAME
  // revision rather than permanently caching an empty catalogue.
  const bool rulesReady=rules&&!rules->empty()&&rules_.parsePinned(std::move(rules));
  const bool artReady=art&&!art->empty()&&art_.parsePinned(std::move(art));
  baseRules_.parsePinned(pin("RULES.INI"));baseArt_.parsePinned(pin("ART.INI"));
  loaded_=rulesReady&&artReady;
 }
 // Independent lower-priority INIs only supply positive presentation candidates.
 void addPresentationMetadata(bool rules,ArchiveByteBank::Bytes bytes){
  if(!bytes||bytes->empty())return;ArtINI ini;
  // This method runs on the installation worker, not a paint/game thread.
  ini.parse(*bytes);(rules?extraRules_:extraArt_).push_back(std::move(ini));
 }
 // UI presentation is deliberately positive-only. A missing/None field is
 // not a tombstone: keep searching independent roots and the base INI.
 std::vector<std::string> presentationCandidates(const std::string&id,const std::string&nativeImage="",const std::string&nativeCameo="",bool forecast=false,bool elite=false)const{
  std::vector<std::string> out,roots,preferred;std::set<std::string> seen,files,pcxFiles;
  auto add=[&](const std::string&v){if(!usable(v))return;auto n=name(v);if(n.find('.')==n.npos)n+=".SHP";if(files.insert(n).second)out.push_back(std::move(n));};
  auto addPCX=[&](const std::string&v){if(!usable(v))return;auto n=name(v);if(n.size()<4||n.substr(n.size()-4)!=".PCX")return;if(pcxFiles.insert(n).second)preferred.push_back(std::move(n));};
  auto values=[&](bool rules,const std::string&section,const std::string&key){
   std::vector<std::string> result;std::string v;
   if(live_&&live_(rules,section,key,v)&&usable(v))result.push_back(v);
   if((rules?rules_:art_).find(section,key,v)&&usable(v))result.push_back(v);
   if((rules?baseRules_:baseArt_).find(section,key,v)&&usable(v))result.push_back(v);
   for(const auto&ini:rules?extraRules_:extraArt_)if(ini.find(section,key,v)&&usable(v))result.push_back(v);
   return result;
  };
  if(!forecast)add(nativeCameo);
  if(!forecast&&usable(nativeImage))roots.push_back(nativeImage);
  for(auto&v:values(true,id,"IMAGE"))roots.push_back(v);
  roots.push_back(id);
  if(forecast&&usable(nativeImage))roots.push_back(nativeImage);
  // Follow each independent Image alias with a bounded, cycle-safe search.
  auto visit=[&](auto&&self,const std::string&section,int depth)->void{
   if(depth>=8||seen.size()>=64||!usable(section)||!seen.insert(name(section)).second)return;
   // Ares explicitly supplied PCX wins over a retained native SHP name.
   for(auto&v:values(false,section,elite?"ALTCAMEOPCX":"CAMEOPCX"))addPCX(v);
   for(auto&v:values(false,section,"CAMEO")){addPCX(v);add(v);}
   for(auto&v:values(false,section,"IMAGE"))self(self,v,depth+1);
  };
  for(const auto&root:roots)visit(visit,root,0);
  if(forecast)add(nativeCameo);
  if(preferred.empty())return out;
  for(auto&file:out)if(pcxFiles.insert(file).second)preferred.push_back(std::move(file));
  return preferred;
 }
 std::string resolve(const std::string&id,const std::string&nativeImage,const std::string&nativeCameo,
                     bool elite=false,bool forecast=false)const{
  const auto candidates=presentationCandidates(id,nativeImage,nativeCameo,forecast,elite);
  if(!candidates.empty()&&candidates.front().size()>=4&&candidates.front().substr(candidates.front().size()-4)==".PCX")return candidates.front();
  auto current=name(nativeCameo);
  if(!forecast){
   if(current=="NONE"||current=="<NONE>")return {};
   if(usable(current)){if(current.find('.')==current.npos)current+=".SHP";return current;}
  }
  auto get=[&](bool rules,const std::string&s,const std::string&k,bool*present=nullptr){
   std::string out;bool found=(live_&&live_(rules,s,k,out));
   if(!found||(forecast&&out.empty())){
    std::string disk;
    if((rules?rules_:art_).find(s,k,disk)){out=std::move(disk);found=true;}
   }
   if(present)*present=found;
   return out;
  };
  // Upcoming types may still have a default Image or a None cameo in the
  // native object. Walk the type's Rule/Art binding before that runtime name.
  std::vector<std::string> roots;
  if(!forecast&&usable(nativeImage))roots.push_back(nativeImage);
  auto image=get(true,id,"IMAGE");if(usable(image))roots.push_back(std::move(image));
  roots.push_back(id);
  if(forecast&&usable(nativeImage))roots.push_back(nativeImage);
  std::set<std::string> seen;
  for(auto section:roots)for(int hops=0;hops<8&&usable(section);++hops){
   section=name(section);if(!seen.insert(section).second)break;
   bool present=false;auto file=elite?get(false,section,"ALTCAMEO",&present):std::string{};if(file.empty())file=get(false,section,"CAMEO",&present);
   if(present&&(!forecast||!file.empty())){if(!usable(file))return {};file=name(file);if(file.find('.')==file.npos)file+=".SHP";return file;}
   section=get(false,section,"IMAGE");
  }
  if(!usable(nativeCameo))return {};auto file=name(nativeCameo);if(file.find('.')==file.npos)file+=".SHP";return file;
 }
};

// File fallback and native INI lookup share the same mapping for all icon users.
template<class Read>class RuntimeCameos {
 Read read_;CameoCatalog catalog_;LiveINI rules_,art_;
public:
 explicit RuntimeCameos(Read read):read_(read){}
 bool ready()const{return catalog_.ready();}
 void clear(){catalog_.clear();rules_.clear();art_.clear();}
 // UI icon queries may happen repeatedly before the live Rules/Art index
 // finishes loading. Bound only failed full-index bootstraps; a changed
 // identity or generation still bypasses the retry delay in LiveINI.
 void beginPresentation(uint64_t now,uint64_t retryMs=250){rules_.beginPresentation(now,retryMs);art_.beginPresentation(now,retryMs);}
 LiveINI::IndexDiagnostics indexDiagnostics()const{const auto r=rules_.indexDiagnostics(),a=art_.indexDiagnostics();return r+a;}
 template<class Load>std::string resolve(Load load,uint64_t revision,uint64_t generation,
  const std::string&id,const std::string&image,const std::string&cameo,bool forecast=false){
  catalog_.update(load,revision);
  return resolveCurrent(generation,id,image,cameo,forecast);
 }
 template<class Pin>std::string resolvePinned(Pin pin,uint64_t revision,uint64_t generation,
  const std::string&id,const std::string&image,const std::string&cameo,bool forecast=false){
  catalog_.updatePinned(pin,revision);
  return resolveCurrent(generation,id,image,cameo,forecast);
 }
 // Resolve only positively published names, without falling back to disk
 // metadata. Keep the provisional disk layer independently reusable.
 std::vector<std::string> publishedCandidates(uint64_t generation,const std::string&id,
  const std::string&image,const std::string&cameo){
  CameoCatalog live;
  live.live([this,generation](bool rules,const std::string&s,const std::string&k,std::string&out){
   uint32_t object=LiveINI::ArtObject;
   if(rules&&!read_(LiveINI::RulesPointer,&object,4))return false;
   return (rules?rules_:art_).get(read_,object,generation,s,k,out);
  });
  return live.presentationCandidates(id,image,cameo);
 }
 std::string resolvePublished(uint64_t generation,const std::string&id,const std::string&image,const std::string&cameo){
  auto candidates=publishedCandidates(generation,id,image,cameo);return candidates.empty()?std::string{}:candidates.front();
 }
private:
 std::string resolveCurrent(uint64_t generation,const std::string&id,const std::string&image,const std::string&cameo,bool forecast){
  catalog_.live([this,generation](bool rules,const std::string&s,const std::string&k,std::string&out){
   uint32_t object=LiveINI::ArtObject;
   if(rules&&!read_(LiveINI::RulesPointer,&object,4))return false;
   return (rules?rules_:art_).get(read_,object,generation,s,k,out);
  });
  return catalog_.resolve(id,image,cameo,false,forecast);
 }
};
}}
