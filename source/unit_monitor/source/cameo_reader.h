#pragma once
#include "core.h"
#include "pcx_cameo.h"
#include "../../external_reader/source/game_archive.h"
#include <vector>
#include <string>
#include <array>
#include <map>
#include <mutex>
namespace um {
using AssetLoad=bool(*)(const char*,std::vector<uint8_t>&);
using CameoResolve=void(*)(Type&,uint32_t);
// Host-only direct-color marker. Keep Type and the native shared wire layout
// unchanged; persistent SHP records never interpret this opaque token.
constexpr int DirectColorReady=3;
inline uint64_t pcxID(const Type&t){uint64_t id=0;if(t.iconReady==DirectColorReady)std::memcpy(&id,t.icon,sizeof id);return id;}
inline std::shared_ptr<const pcx::Image> pcxImage(const Type&t){const auto id=pcxID(t);return id?pcx::bank().get(id):nullptr;}
inline bool directColor(const Type&t){return t.iconReady==DirectColorReady;}
inline bool iconAvailable(const Type&t){return directColor(t)?bool(pcxImage(t)):t.iconReady&&visibleIndices(t.icon);}
inline bool setPcx(Type&t,uint64_t id){
 if(!id)return false;std::memset(t.icon,0,sizeof t.icon);std::memcpy(t.icon,&id,sizeof id);t.iconReady=DirectColorReady;t.iconCached=0;return true;
}
template<class Pixels>bool cameoArgb(const Type&t,const uint32_t*palette,Pixels&out){
 if(directColor(t)){auto image=pcxImage(t);if(!image)return false;pcx::resize(*image,out,IW,IH);return true;}
 if(!t.iconReady||!palette)return false;
 for(size_t i=0;i<out.size();++i)out[i]=palette[t.icon[i]];return visibleArgb(out);
}
inline bool validCameoName(const std::string&raw){
 auto n=external::assets::name(raw);return external::assets::safe(n)&&n!="NONE"&&n!="<NONE>"&&n!="NONE.SHP"&&n!="<NONE>.SHP"&&n!="NONE.PCX"&&n!="<NONE>.PCX";
}
// Shared by all Host consumers: content-addressed decoded indices. Exact
// byte comparison guards hash collisions and needs no process/type pointer.
inline bool decodeCameoBytes(const std::vector<uint8_t>&bytes,uint8_t*out){
 if(bytes.size()>65536)return decode(bytes.data(),bytes.size(),out);
 struct Entry {std::vector<uint8_t> bytes;std::array<uint8_t,IW*IH> pixels;uint64_t used=0;};
 static std::mutex mutex;static std::map<uint64_t,Entry> bank;static uint64_t serial=0;
 uint64_t hash=14695981039346656037ull;for(auto b:bytes)hash=(hash^b)*1099511628211ull;
 {std::lock_guard<std::mutex> lock(mutex);auto it=bank.find(hash);if(it!=bank.end()&&it->second.bytes==bytes){it->second.used=++serial;std::memcpy(out,it->second.pixels.data(),IW*IH);return true;}}
 Entry next;next.bytes=bytes;if(!decode(bytes.data(),bytes.size(),next.pixels.data()))return false;
 std::memcpy(out,next.pixels.data(),IW*IH);
 {std::lock_guard<std::mutex> lock(mutex);if(bank.size()>=512&&!bank.count(hash)){
  auto oldest=std::min_element(bank.begin(),bank.end(),[](const auto&a,const auto&b){return a.second.used<b.second.used;});bank.erase(oldest);}
  next.used=++serial;bank[hash]=std::move(next);}
 return true;
}
inline bool validCameoAsset(const std::string&name,const std::vector<uint8_t>&bytes){
 const auto n=external::assets::name(name);
 if(n=="CAMEO.PAL")return bytes.size()==768&&std::all_of(bytes.begin(),bytes.end(),[](uint8_t c){return c<=63;});
 if(!validCameoName(n))return false;
 if(pcx::filename(n))return pcx::bank().load(bytes)!=0;
 uint8_t pixels[IW*IH];return decodeCameoBytes(bytes,pixels);
}
inline std::string firstDecodableCameo(const std::vector<std::string>&names,AssetLoad files){
 if(!files)return {};std::vector<uint8_t> bytes;
 for(const auto&n:names)if(validCameoName(n)&&files(n.c_str(),bytes)&&validCameoAsset(n,bytes))return n;
 return {};
}
inline bool readCameoFile(Type&t,AssetLoad files){
 if(!files||!t.cameo[0])return false;
 std::string name=t.cameo;if(!validCameoName(name))return false;
 if(name.find('.')==name.npos)name+=".shp";
 std::vector<uint8_t> bytes;
 if(!files(name.c_str(),bytes))return false;
 if(pcx::filename(name))return setPcx(t,pcx::bank().load(bytes));
 if(!decodeCameoBytes(bytes,t.icon))return false;
 t.iconReady=1;t.iconCached=0;return true;
}
// SHPReference may retain its filename even before GetSHP has decoded it.
 // Resolve the immutable published filename without invoking native code.
template<class Read>bool readCameoReferenceFile(Read read,Type&t,AssetLoad files,std::string*attemptName=nullptr){
 if(!files||t.ptr<0x10000||t.ptr>=0x80000000u-1780)return false;
 uint32_t p=0,filename=0;uint16_t tag=0;
 if(!read(t.ptr+1776,&p,4)||p<0x10000||p>=0x80000000u-16||
    !read(p,&tag,2)||tag!=65535||!read(p+8,&filename,4)||filename<0x10000)return false;
 std::string name;
 if(!external::assets::resourceName(read,filename,127,name)||!external::assets::safe(name))return false;
 name=external::assets::name(name);
 if(name.find('.')==name.npos)name+=".SHP";
 if(!validCameoName(name)||name.size()>=sizeof t.cameo||name.size()<4||name.substr(name.size()-4)!=".SHP")return false;
 if(attemptName)*attemptName=name;
 // Avoid retrying the identical failed file from the preceding lookup.
 if(external::assets::name(t.cameo)==name)return false;
 std::vector<uint8_t> bytes;
 if(!files(name.c_str(),bytes)||!decodeCameoBytes(bytes,t.icon))return false;
 std::memset(t.cameo,0,sizeof t.cameo);std::memcpy(t.cameo,name.data(),name.size());
 t.iconReady=1;t.iconCached=0;return true;
}
template<class Read,class Resolve>bool readCameo(Read read,Resolve resolve,Type&t,uint8_t*buffer,size_t capacity,AssetLoad files=nullptr){
 if(readCameoFile(t,files)||readCameoReferenceFile(read,t,files))return true;
 if(t.ptr<0x10000)return false;
 auto get32=[&](uint32_t at){uint32_t v=0;read(at,&v,4);return v;};uint32_t p=get32(t.ptr+1776);if(!p)return false;uint16_t tag=0;if(!read(p,&tag,2))return false;
 if(tag==65535){uint32_t decoded=get32(p+12);if(!decoded)decoded=resolve(p);p=decoded;}if(!p)return false;
 uint8_t header[32];if(!read(p,header,32))return false;uint32_t offset=uint32_t(header[28])|(uint32_t(header[29])<<8)|(uint32_t(header[30])<<16)|(uint32_t(header[31])<<24);unsigned width=header[12]|(header[13]<<8),height=header[14]|(header[15]<<8),flags=header[16]&3;
 if(!width||!height||width>256||height>256||offset<32||offset>1024*1024||capacity<32)return false;memcpy(buffer,header,32);buffer[28]=32;buffer[29]=buffer[30]=buffer[31]=0;size_t used=32;uint32_t at=p+offset;
 for(unsigned y=0;y<height;++y){unsigned length=width;if(flags>=2){uint16_t row=0;if(!read(at,&row,2)||row<2||row>1024)return false;length=row;}if(used+length>capacity||!read(at,buffer+used,length))return false;at+=length;used+=length;}
 if(!decode(buffer,used,t.icon))return false;t.iconReady=1;t.iconCached=0;return true;
}
template<class Read>bool readCameoPalette(Read read,Snapshot&s,AssetLoad files=nullptr){
 // Building and statistics icons resolve the same MIX/loose-file palette.
 if(files){std::vector<uint8_t> colors;if(files("cameo.pal",colors)&&colors.size()==768){bool valid=true;for(auto c:colors)valid&=c<=63;if(valid){for(int i=0;i<256;++i)s.palette[i]=0xff000000u|(uint32_t(colors[i*3])*4<<16)|(uint32_t(colors[i*3+1])*4<<8)|uint32_t(colors[i*3+2])*4;s.palette[0]=0;s.paletteReady=1;return true;}}}

 uint32_t conv=0,mid=0;int mode=0;uint16_t palette[256];if(!read(0x87F6B0,&conv,4)||!conv||!read(conv+4,&mode,4)||mode!=2||!read(conv+0x174,&mid,4)||!mid||!read(mid,palette,sizeof palette))return false;
 for(int i=0;i<256;++i){unsigned c=palette[i],r=((c>>11)&31)*255/31,g=((c>>5)&63)*255/63,b=(c&31)*255/31;s.palette[i]=0xFF000000u|(r<<16)|(g<<8)|b;}s.palette[0]=0;s.paletteReady=1;return true;
}
template<class Read,class ResolveName,class Cache>
bool readCameoWithMetadata(Read read,ResolveName resolveName,Cache&cache,Type&t,Snapshot&s,uint8_t*buffer,size_t capacity,AssetLoad files){
 const bool namedByGame=t.cameo[0]!=0;
 resolveName(t);
 auto decodeFile=[&]{
  if(!t.cameo[0])return false;
  if(cache.restore(t,s))return true;
  if(!readCameoFile(t,files))return false;
  if(directColor(t))return true;
  if(!readCameoPalette(read,s,files))return false;
  cache.remember(t,s);
  return true;
 };
 if(decodeFile())return true;
 // A future unit may have a resolved name without a loaded sprite. If that
 // file fails, try its Art/Rules mapping before relying on the native pointer.
 if(namedByGame&&t.cameo[0]){
  const std::string first=t.cameo;
  t.cameo[0]=0;
  resolveName(t);
  if(first!=t.cameo&&decodeFile())return true;
  std::memcpy(t.cameo,first.c_str(),first.size()+1);
 }
 if(!(readCameoReferenceFile(read,t,files)||readCameo(read,[](uint32_t){return 0u;},t,buffer,capacity)))return false;
 if(directColor(t))return true;
 if(!readCameoPalette(read,s,files))return false;
 cache.remember(t,s);
 return true;
}
}
