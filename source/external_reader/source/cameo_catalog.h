#pragma once
#include "live_ini.h"
#include <set>
#include <functional>
namespace external { namespace assets {
class CameoCatalog {
 ArtINI rules_,art_;std::function<bool(bool,const std::string&,const std::string&,std::string&)> live_;uint64_t revision_=0;bool loaded_=false;
 static bool usable(const std::string&s){auto n=name(s);return !n.empty()&&n!="NONE"&&n!="<NONE>"&&safe(n);}
public:
 bool ready()const{return loaded_;}
 void live(std::function<bool(bool,const std::string&,const std::string&,std::string&)> read){live_=std::move(read);}
 void clear(){rules_.clear();art_.clear();revision_=0;loaded_=false;}
 template<class Load>void update(Load load,uint64_t revision){
  if(loaded_&&revision_==revision)return;clear();revision_=revision;std::vector<uint8_t> bytes;
  if(load("RULESMD.INI",bytes)||load("RULES.INI",bytes))rules_.parse(bytes);
  if(load("ARTMD.INI",bytes)||load("ART.INI",bytes))art_.parse(bytes);
  loaded_=true;
 }
 template<class Pin>void updatePinned(Pin pin,uint64_t revision){
  if(loaded_&&revision_==revision)return;
  if(revision_!=revision){clear();revision_=revision;}
  auto rules=pin("RULESMD.INI");if(!rules)rules=pin("RULES.INI");
  auto art=pin("ARTMD.INI");if(!art)art=pin("ART.INI");
  const bool rulesReady=rules_.parsePinned(std::move(rules));
  const bool artReady=art_.parsePinned(std::move(art));
  loaded_=rulesReady&&artReady;
 }
 std::string resolve(const std::string&id,const std::string&nativeImage,const std::string&nativeCameo,
                     bool elite=false,bool forecast=false)const{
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
   if(present&&(!forecast||!file.empty())){
    if(usable(file)){file=name(file);if(file.find('.')==file.npos)file+=".SHP";return file;}
    // Display-only fallback: explicit Art Cameo=NONE may follow its own
    // Image alias, but must not fall through to an unrelated native image.
    if(!forecast)return {};
    section=get(false,section,"IMAGE");
    if(!usable(section))return {};
    continue;
   }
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
 LiveINI::IndexDiagnostics indexDiagnostics()const{const auto r=rules_.indexDiagnostics(),a=art_.indexDiagnostics();return {r.builds+a.builds,r.failures+a.failures,r.failureReuses+a.failureReuses};}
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
 std::string resolvePublished(uint64_t generation,const std::string&id,
  const std::string&image,const std::string&cameo){
  CameoCatalog live;
  live.live([this,generation](bool rules,const std::string&s,const std::string&k,std::string&out){
   uint32_t object=LiveINI::ArtObject;
   if(rules&&!read_(LiveINI::RulesPointer,&object,4))return false;
   return (rules?rules_:art_).get(read_,object,generation,s,k,out);
  });
  return live.resolve(id,image,cameo,false,false);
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
