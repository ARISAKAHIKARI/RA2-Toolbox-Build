#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
namespace assist { namespace construction {
// Independent immutable native sidebar facts; no prediction or queue authority.
// All values are fixed-width for paired 32/64-bit consumers.
struct NativeObservation {
 struct Cameo {int32_t index=0,kind=0;};
 struct Tab {int32_t count=0;std::array<Cameo,75> items{};};
 uint32_t match=0,house=0,tick=0;
 int32_t frame=-1,tab=-1;
 std::array<Tab,4> tabs{};
 bool valid(uint32_t epoch,uint32_t owner)const{
  if(!epoch||match!=epoch||house<0x10000||house!=owner||!tick||frame<0||tab<0||tab>3)return false;
  for(const auto&t:tabs)if(t.count<0||t.count>75)return false;
  return true;
 }
};
template<class Read>bool observeNativeSidebar(Read read,uint32_t match,uint32_t house,uint32_t now,NativeObservation&out){
 NativeObservation next{};next.match=match;next.house=house;next.tick=now;
 uint32_t owner=0;int32_t frameAfter=-1,tabAfter=-1;
 if(!match||house<0x10000||!read(0xA83D4C,&owner,4)||owner!=house||
    !read(0xA8ED84,&next.frame,4)||next.frame<0||
    !read(0x87F7E8+0x539C,&next.tab,4)||next.tab<0||next.tab>3)return false;
 for(unsigned n=0;n<next.tabs.size();++n){
  const uint32_t strip=0x87F7E8+0x1544+n*3988;
  auto&t=next.tabs[n];int32_t raw[75*13]{};
  if(!read(strip+84,&t.count,4)||t.count<0||t.count>75||
     (t.count&&!read(strip+88,raw,std::size_t(t.count)*52)))return false;
  for(int j=0;j<t.count;++j){
   if(raw[j*13]<0||raw[j*13]>=4096)return false;
   t.items[j]={raw[j*13],raw[j*13+1]};
  }
 }
 for(unsigned n=0;n<next.tabs.size();++n){
  int32_t count=-1;
  if(!read(0x87F7E8+0x1544+n*3988+84,&count,4)||count!=next.tabs[n].count)return false;
 }
 if(!read(0xA8ED84,&frameAfter,4)||frameAfter!=next.frame||
    !read(0x87F7E8+0x539C,&tabAfter,4)||tabAfter!=next.tab||
    !read(0xA83D4C,&owner,4)||owner!=house)return false;
 if(!next.valid(match,house))return false;
 out=next;return true;
}
}}
