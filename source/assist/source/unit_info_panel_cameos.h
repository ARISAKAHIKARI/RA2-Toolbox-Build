#pragma once
#include <array>
#include <map>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include "../../unit_monitor/source/cameo_reader.h"
#include "../../external_reader/source/unit_info_panel_model.h"

// Select the actual cameo via the game's live Rules/Art metadata and the
// existing game-assets MIX / loose-file loader. If the file is unavailable or
// malformed, preserve the native TypeClass SHP pointer as a safe fallback.
// Production icon reads come only from a pinned Runtime publication and its raw art bank.
// Decode at most one new type per 180ms; no reads or decoding in WM_PAINT.
// No files/images are copied from MO Enhancement.
namespace unitpanelcameo {
enum class AttemptStage:uint32_t {NotStarted,Palette,Image,Ready};
struct Attempt {AttemptStage stage=AttemptStage::NotStarted;std::string id,nativeName,resolvedName;};
struct Icon {
 std::array<uint32_t,um::IW*um::IH> argb{};
 uint32_t retryAt=0,retryDelay=5000;
 bool ready=false,provisional=false,published=false;
};
// A successfully decoded icon is independently presentable. An unrelated
// in-flight source/INI observation may require an upgrade, not a blank HUD.
// A changed world, in contrast, must never publish the old world's pixels.
inline void finishAttempt(Icon&icon,uint32_t now,bool sameWorld,bool assetPending){
 icon.retryAt=now;
 if(!sameWorld){icon.ready=false;icon.published=false;}
 icon.provisional=sameWorld&&icon.ready&&assetPending;
 icon.retryDelay=!sameWorld?250u:assetPending?(icon.ready?5000u:500u):5000u;
}
inline bool needsAttempt(const Icon&icon,uint32_t now){
 return (!icon.ready||icon.provisional)&&uint32_t(now-icon.retryAt)>=icon.retryDelay;
}
// Keep a previously decoded icon from the same identity during temporary
// refresh failures. Caller retires all icons on identity changes.
inline bool adoptAttempt(Icon&current,const Icon&next){
 const bool valid=next.ready&&um::visibleArgb(next.argb);
 if(current.ready&&(!valid||(current.published&&!next.published))){
  current.retryAt=next.retryAt;current.retryDelay=next.retryDelay;
  // A temporary loss of the resource scope cannot demote previously
  // verified live metadata to an installation guess.
  if(current.published)current.provisional=true;
  return false;
 }
 const bool changed=current.ready!=valid||
  (valid&&current.argb!=next.argb);
 current=next;current.ready=valid;if(!valid)current.published=false;return changed;
}
class Cache {
 uint32_t pid_=0,match_=0,nextReadAt_=0,paletteRetryAt_=0;
 bool paletteReady_=false;
 std::array<uint32_t,256> palette_{};
 std::map<uint32_t,Icon> icons_;
 uint32_t revision_=0;
 template<class Read>bool palette(Read read,uint32_t now,um::AssetLoad files){
  if(paletteReady_)return true;
  if(paletteRetryAt_&&uint32_t(now-paletteRetryAt_)<4000)return false;
  paletteRetryAt_=now;
  // The same PAL accompanies CAMEO SHPs in MIX. Unlike an object palette,
  // these 768 bytes are unsigned 6-bit RGB; reject malformed MOD assets.
  std::vector<uint8_t> colors;
  if(files&&files("CAMEO.PAL",colors)&&colors.size()==768&&
     std::all_of(colors.begin(),colors.end(),[](uint8_t x){return x<=63;})){
   for(unsigned i=0;i<256;++i){
    const auto*rgb=colors.data()+i*3;
    palette_[i]=i?0xff000000u|(uint32_t(rgb[0])*4<<16)|
      (uint32_t(rgb[1])*4<<8)|(uint32_t(rgb[2])*4):0u;
   }
   paletteReady_=true;return true;
  }
  // Legacy live converter remains valid when a MIX/loose PAL is absent.
  uint32_t converter=0,at=0;int mode=0;uint16_t pixels[256]{};
  if(!read(0x87F6B0,&converter,4)||converter<0x10000||
     !read(converter+4,&mode,4)||mode!=2||
     !read(converter+0x174,&at,4)||at<0x10000||
     !read(at,pixels,sizeof pixels))return false;
  for(int i=0;i<256;++i){
   uint32_t p=pixels[i],r=((p>>11)&31)*255/31,g=((p>>5)&63)*255/63,b=(p&31)*255/31;
   palette_[i]=i?0xff000000u|(r<<16)|(g<<8)|b:0;
  }
  paletteReady_=true;return true;
 }
 template<class Read,class Resolve>bool readIcon(Read read,Resolve resolve,
         um::AssetLoad files,uint32_t type,uint32_t now,Icon&out,Attempt*attempt=nullptr){
  if(type<0x10000||type>=0x80000000)return false;
  um::Type t{};t.ptr=type;
  // Resolve from live Type ID, the current game's Art/Rules overrides and
  // MIX directory, rather than assuming a native +0x6F0 pointer exists.
  // The shared decoder attempts the resolved file first, then the native SHP.
  const bool identified=read(type+0x24,t.id,23)&&t.id[0];
  char native[25]{};if(read(type+1750,native,24))std::memcpy(t.cameo,native,sizeof native);
  if(attempt){attempt->id.assign(t.id,std::find(t.id,t.id+sizeof t.id,'\0'));attempt->nativeName.assign(t.cameo,std::find(t.cameo,t.cameo+sizeof t.cameo,'\0'));}
  um::Type mapped=t;
  if(identified){
   mapped.cameo[0]=0;resolve(mapped);
   if(attempt)attempt->resolvedName.assign(mapped.cameo,std::find(mapped.cameo,mapped.cameo+sizeof mapped.cameo,'\0'));
  }
  // Ares PCX overrides the normal native SHP name. Retain the native
  // precedence for ordinary SHP metadata and the existing fallback chain.
  bool ok=identified&&um::pcx::filename(mapped.cameo)&&um::readCameoFile(mapped,files);
  if(ok)t=mapped;
  else ok=um::readCameoFile(t,files);
  if(!ok&&identified&&um::readCameoFile(mapped,files)){t=mapped;ok=true;}
  // A lazy SHPReference can name a valid file when the TypeClass name and
  // Rules/Art lookup are empty or wrong, and its decoded pointer is null.
  if(!ok){
   std::string reference;
   ok=um::readCameoReferenceFile(read,t,files,&reference);
   if(attempt&&!reference.empty())attempt->resolvedName=reference;
  }
  uint8_t buffer[32+256*1024]{};
  if(!ok&&!um::readCameo(read,[](uint32_t){return uint32_t(0);},
                    t,buffer,sizeof buffer,nullptr))return false;
  if(!um::directColor(t)&&!palette(read,now,files)){if(attempt)attempt->stage=AttemptStage::Palette;return false;}
  out.ready=um::cameoArgb(t,palette_.data(),out.argb);return out.ready;
 }
public:
 void clear(){pid_=match_=0;nextReadAt_=paletteRetryAt_=0;paletteReady_=false;icons_.clear();++revision_;}
 uint32_t revision()const{return revision_;}
 // Worker-owned decoder entry. No panel model, scheduling or UI mutation.
 template<class Read,class Resolve>bool loadOne(Read read,Resolve resolve,um::AssetLoad files,uint32_t type,uint32_t now,Icon&out,Attempt*attempt=nullptr){
  out={};out.retryAt=now;
  if(attempt){*attempt={};attempt->stage=AttemptStage::Image;}
  const bool ok=readIcon(read,resolve,files,type,now,out,attempt);
  if(!ok&&attempt&&!paletteReady_&&!palette(read,now,files))attempt->stage=AttemptStage::Palette;
  if(ok&&attempt)attempt->stage=AttemptStage::Ready;
  return ok;
 }
 // Installation-only decode uses an independently verified type ID.
 // Passing an empty ID cannot guess a file from an address or UI name.
 template<class Resolve>bool loadDiskOne(Resolve resolve,um::AssetLoad files,const std::string&id,uint32_t now,Icon&out){
  out={};out.retryAt=now;
  if(id.empty()||id.size()>=24)return false;
  const auto noRead=[](uint32_t,void*,size_t){return false;};
  um::Type t{};const auto file=resolve(id);
  if(file.empty()||file.size()>=sizeof t.cameo)return false;
  std::memcpy(t.cameo,file.data(),file.size());
  if(!um::readCameoFile(t,files))return false;
  if(!um::directColor(t)&&!palette(noRead,now,files))return false;
  out.ready=um::cameoArgb(t,palette_.data(),out.argb);out.provisional=out.ready;return out.ready;
 }
 const Icon* get(uint32_t type)const{
  auto it=icons_.find(type);return it!=icons_.end()&&it->second.ready?&it->second:nullptr;
 }
 template<class Read,class Resolve>void refresh(const external::unitpanel::Model&model,
       Read read,Resolve resolve,um::AssetLoad files,
       uint32_t pid,uint32_t match,uint32_t now){
  if(pid!=pid_||match!=match_){clear();pid_=pid;match_=match;}
  if(!pid||!match||!model.selected||!model.groupCount||!model.match||
     (nextReadAt_&&uint32_t(now-nextReadAt_)<180))return;
  auto load=[&](uint32_t type)->bool{
   if(type<0x10000)return false;
   auto it=icons_.find(type);
   if(it!=icons_.end()&&(it->second.ready||uint32_t(now-it->second.retryAt)<5000))return false;
   // Eviction changes the rendered icon set even when the next decode
   // fails. Invalidate cached panel pixels at the point of eviction.
   if(icons_.size()>=128){icons_.clear();++revision_;}
   Icon&icon=icons_[type];icon.retryAt=now;
   bool ok=readIcon(read,resolve,files,type,now,icon);
   if(ok)++revision_;
   nextReadAt_=now;return true;
  };
  for(int i=0;i<model.groupCount;++i)if(load(model.groups[i].type))return;
  if(model.selected==1){
   if(load(model.single.type))return;
   for(int i=0;i<model.passengerCount;++i)if(load(model.passenger[i].type))return;
  }
 }
};
}
