#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace um::pcx {
struct Image {int width=0,height=0;std::vector<uint32_t> argb;};
inline bool filename(const std::string&name){
 if(name.size()<4)return false;
 const auto n=name.size();return name[n-4]=='.'&&(name[n-3]=='p'||name[n-3]=='P')&&(name[n-2]=='c'||name[n-2]=='C')&&(name[n-1]=='x'||name[n-1]=='X');
}
// PCX 8-bit indexed (trailing RGB palette) and 8 bits x 3 RGB planes.
// Each scanline uses BytesPerLine, including even-byte padding. PCX has no
// alpha channel: palette index zero and black are both valid opaque colors.
inline std::shared_ptr<const Image> decode(const std::vector<uint8_t>&b){
 if(b.size()<128||b[0]!=10||b[2]!=1||b[3]!=8)return {};
 auto word=[&](size_t i){return unsigned(b[i])|(unsigned(b[i+1])<<8);};
 const unsigned xmin=word(4),ymin=word(6),xmax=word(8),ymax=word(10);
 if(xmax<xmin||ymax<ymin)return {};
 const unsigned w=xmax-xmin+1,h=ymax-ymin+1,planes=b[65],stride=word(66);
 if(!w||!h||w>2048||h>2048||uint64_t(w)*h>4*1024*1024||
    (planes!=1&&planes!=3)||stride<w||stride>4096)return {};
 size_t end=b.size();const uint8_t*pal=nullptr;
 if(planes==1){if(end<128+769||b[end-769]!=12)return {};end-=769;pal=b.data()+end+1;}
 auto image=std::make_shared<Image>();image->width=int(w);image->height=int(h);image->argb.resize(size_t(w)*h);
 std::vector<uint8_t> line(size_t(stride)*planes);
 size_t pos=128;
 for(unsigned y=0;y<h;++y){
  size_t at=0;
  while(at<line.size()){
   if(pos>=end)return {};unsigned value=b[pos++],count=1;
   if((value&0xc0)==0xc0){count=value&63;if(!count||pos>=end)return {};value=b[pos++];}
   if(count>line.size()-at)return {};
   std::fill_n(line.data()+at,count,uint8_t(value));at+=count;
  }
  for(unsigned x=0;x<w;++x){
   const auto r=planes==1?pal[line[x]*3]:line[x];
   const auto g=planes==1?pal[line[x]*3+1]:line[stride+x];
   const auto bl=planes==1?pal[line[x]*3+2]:line[2*stride+x];
   image->argb[size_t(y)*w+x]=0xff000000u|(uint32_t(r)<<16)|(uint32_t(g)<<8)|bl;
  }
 }
 return image;
}
template<class Pixels>void resize(const Image&i,Pixels&out,int w,int h){
 for(int y=0;y<h;++y)for(int x=0;x<w;++x)out[size_t(y)*w+x]=i.argb[size_t(int64_t(y)*i.height/h)*i.width+int64_t(x)*i.width/w];
}
// Host-local content bank. The legacy POD type carries only an opaque ID,
// never a pointer or a new wire field. IDs are never recycled; a retired
// cache entry cannot accidentally resolve to a different icon.
class Bank {
 struct Entry {std::vector<uint8_t> bytes;std::shared_ptr<const Image> image;uint64_t hash=0,used=0;size_t cost=0;};
 std::mutex mutex_;std::map<uint64_t,Entry> entries_;uint64_t serial_=0,clock_=0;size_t charged_=0;
 static constexpr size_t Limit=128u*1024*1024;
public:
 uint64_t load(const std::vector<uint8_t>&bytes){
  uint64_t hash=14695981039346656037ull;for(auto v:bytes)hash=(hash^v)*1099511628211ull;
  auto lookup=[&]()->uint64_t{for(auto&e:entries_)if(e.second.hash==hash&&e.second.bytes==bytes){e.second.used=++clock_;return e.first;}return 0;};
  {std::lock_guard<std::mutex> lock(mutex_);if(auto id=lookup())return id;}
  auto image=decode(bytes);if(!image)return 0;
  const size_t cost=bytes.size()+image->argb.size()*4;
  if(cost>Limit)return 0;
  std::lock_guard<std::mutex> lock(mutex_);if(auto id=lookup())return id;
  while(charged_+cost>Limit||entries_.size()>=2048){
   // A bitmap in either monitor's render worker may still own the native
   // image. Do not hide that allocation from the budget by evicting it.
   auto old=entries_.end();
   for(auto it=entries_.begin();it!=entries_.end();++it)
    if(it->second.image.use_count()==1&&(old==entries_.end()||it->second.used<old->second.used))old=it;
   if(old==entries_.end())return 0;
   charged_-=old->second.cost;entries_.erase(old);
  }
  const auto id=++serial_;entries_.emplace(id,Entry{bytes,std::move(image),hash,++clock_,cost});charged_+=cost;return id;
 }
 std::shared_ptr<const Image> get(uint64_t id){
  std::lock_guard<std::mutex> lock(mutex_);auto it=entries_.find(id);if(it==entries_.end())return {};
  it->second.used=++clock_;return it->second.image;
 }
};
inline Bank& bank(){static Bank value;return value;}
}
