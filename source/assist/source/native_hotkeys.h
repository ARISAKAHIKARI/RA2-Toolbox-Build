#pragma once
#include <cstdint>
#include <cstring>
#include <array>
#include <algorithm>
// Read-only CommandClass::Hotkeys. Never call a foreign GetName vtable entry.
namespace nativekeys {
enum Command {Structure,Defense,Infantry,Unit,Planning,Count};
struct Bindings {
 std::array<std::array<uint16_t,8>,Count> keys{};
 // Planning gesture recovery only. Other hotkeys retain exact matching.
 template<class K> static bool matchesWithExtraModifiers(uint16_t key,const K&down){
  return key&&down[key&255]&&(!(key&0x100)||down[16])&&(!(key&0x200)||down[17])&&(!(key&0x400)||down[18]);
 }
 template<class K> bool heldWithExtraModifiers(Command command,const K&down)const{
  for(auto key:keys[command])if(matchesWithExtraModifiers(key,down))return true;
  return false;
 }
 template<class K> bool held(Command command,const K& down)const {
  for(auto key:keys[command])if(key&&down[key&255]&&bool(down[16])==bool(key&0x100)&&bool(down[17])==bool(key&0x200)&&bool(down[18])==bool(key&0x400))return true;
  return false;
 }
};
using Header=std::array<uint32_t,3>;
struct Node {uint32_t key=0,object=0;};
static_assert(sizeof(Node)==8,"native hotkey pair layout");
inline bool validHeader(const Header& h){
 return h[0]>=0x10000&&h[1]<=4096&&h[2]>=h[1]&&h[2]<=65536&&uint64_t(h[0])+uint64_t(h[1])*sizeof(Node)<=0x80000000ull;
}
template<class R> void decodeNode(R read,const Node& node,Bindings&result){
 uint32_t vtable=0,method=0,name=0;uint8_t code[6]{};char text[24]{};
 if(!(node.key&255)||(node.key&0xE800)||node.object<0x10000)return;
 if(!read(node.object,&vtable,4)||!read(vtable+4,&method,4)||method<0x400000||method>=0x800000||!read(method,code,6)||code[0]!=0xB8||code[5]!=0xC3)return;
 std::memcpy(&name,code+1,4);if(name<0x800000||name>0xB00000||!read(name,text,sizeof text))return;text[23]=0;
 const char* names[]={"StructureTab","DefenseTab","InfantryTab","UnitTab","PlanningMode"};
 for(int c=0;c<Count;++c)if(!std::strcmp(text,names[c]))for(auto&slot:result.keys[c])if(!slot){slot=uint16_t(node.key&0x7FF);break;}
}
template<class R> Bindings load(R read){
 Bindings result;Header h{},after{};
 if(!read(0x87F680,h.data(),sizeof h)||!validHeader(h))return {};
 for(uint32_t i=0;i<h[1];++i){Node node{};if(read(h[0]+i*8,&node,sizeof node))decodeNode(read,node,result);}
 if(!read(0x87F680,after.data(),sizeof after)||h!=after)return {};
 return result;
}
// Check the actual key/object pairs, not just the vector header: the engine
// can rebind a shortcut in-place. Revalidate command metadata periodically
// even if every pair is unchanged (mods can replace native code).
class Cache {
 Header header_{};
 std::array<Node,4096> prior_{},candidate_{};
 Bindings bindings_{};
 uint32_t checked_=0,decoded_=0;
 bool valid_=false,attempted_=false;
public:
 void invalidate(){valid_=attempted_=false;bindings_={};}
 template<class R>const Bindings& refresh(R read,uint32_t now){
  if(attempted_&&uint32_t(now-checked_)<250)return bindings_;
  attempted_=true;checked_=now;
  Header h{},after{};
  auto fail=[&]()->const Bindings&{valid_=false;bindings_={};return bindings_;};
  if(!read(0x87F680,h.data(),sizeof h)||!validHeader(h))return fail();
  // Bounded contiguous reads replace thousands of tiny per-node probes.
  for(uint32_t first=0;first<h[1];first+=128){
   const uint32_t n=std::min(128u,h[1]-first);
   if(!read(h[0]+first*8,candidate_.data()+first,size_t(n)*sizeof(Node)))return fail();
  }
  const bool changed=!valid_||h!=header_||std::memcmp(prior_.data(),candidate_.data(),size_t(h[1])*sizeof(Node))!=0;
  const bool decode=changed||uint32_t(now-decoded_)>=5000;
  Bindings next{};
  if(decode)for(uint32_t i=0;i<h[1];++i)decodeNode(read,candidate_[i],next);
  if(!read(0x87F680,after.data(),sizeof after)||after!=h)return fail();
  if(decode){
   // Check the pairs again after the slower metadata walk. Never publish a
   // mixture from a binding edit that raced with this acquisition.
   std::array<Node,128> verify{};
   for(uint32_t first=0;first<h[1];first+=128){
    const uint32_t n=std::min(128u,h[1]-first);
    if(!read(h[0]+first*8,verify.data(),size_t(n)*sizeof(Node))||
       std::memcmp(verify.data(),candidate_.data()+first,size_t(n)*sizeof(Node)))return fail();
   }
   if(!read(0x87F680,after.data(),sizeof after)||after!=h)return fail();
   std::copy_n(candidate_.begin(),h[1],prior_.begin());
   header_=h;bindings_=next;decoded_=now;valid_=true;
  }
  return bindings_;
 }
};
}
