#pragma once
#include "terrain_preview.h"
#include "pixel_upgrade.h"
#include "game_archive.h"
#include "render_memory_budget.h"
namespace external { namespace assets {
struct Memory {
 static constexpr uint32_t Base=0x10000;std::vector<uint8_t> bytes;
 bool operator()(uint32_t p,void*out,size_t n)const{if(p<Base||uint64_t(p-Base)+n>bytes.size())return false;memcpy(out,bytes.data()+p-Base,n);return true;}
 uint32_t append(const void*p,size_t n){if(bytes.size()+n>voxel::MaxBytes)return 0;uint32_t at=Base+bytes.size();bytes.resize(bytes.size()+n);if(n)memcpy(bytes.data()+at-Base,p,n);return at;}
};
// A synchronous decoder can read immutable file bytes directly. TMP's
// directory offsets are translated on access instead of rewriting a copy.
struct MemoryView {
 const std::vector<uint8_t>&bytes;
 bool operator()(uint32_t p,void*out,size_t n)const{
  if(p<Memory::Base||uint64_t(p-Memory::Base)+n>bytes.size())return false;
  memcpy(out,bytes.data()+p-Memory::Base,n);return true;
 }
};
inline bool tmp(const std::vector<uint8_t>&bytes,unsigned sub,const std::array<uint32_t,256>&pal,voxel::Image&out,std::string*reason=nullptr){
 if(reason)*reason="directory bytes="+std::to_string(bytes.size());
 if(bytes.size()<20)return false;uint32_t cols=word(bytes.data()),rows=word(bytes.data()+4);
 if(!cols||!rows||cols>64||rows>64||16+cols*rows*4>bytes.size())return false;
 const uint32_t end=16+cols*rows*4;
 for(unsigned i=0;i<cols*rows;++i){uint32_t p=word(bytes.data()+16+i*4);if(p&&(p>=bytes.size()||p<end||p>UINT32_MAX-Memory::Base))return false;}
 const MemoryView view{bytes};
 const auto relocated=[&](uint32_t at,void*dest,size_t n){
  if(!view(at,dest,n))return false;
  if(at>=Memory::Base+16&&at<Memory::Base+end&&n==4&&!(at&3)){
   uint32_t p=0;memcpy(&p,dest,4);if(p){p+=Memory::Base;memcpy(dest,&p,4);}
  }
  return true;
 };
 return terrain::tile(relocated,Memory::Base,sub,pal,out,reason);
}
inline bool shp(const std::vector<uint8_t>&bytes,int frame,const std::array<uint32_t,256>&pal,voxel::Image&out){return voxel::sprite(MemoryView{bytes},Memory::Base,pal,out,frame);}
inline bool pal(const std::vector<uint8_t>&bytes,std::array<uint32_t,256>&out,
                pixelupgrade::PaletteRange range=pixelupgrade::PaletteRange::OriginalDAC){
 return pixelupgrade::decodePalette(bytes.data(),bytes.size(),out,range);
}
inline bool vxl(const std::vector<uint8_t>&v,const std::vector<uint8_t>&h,voxel::Model&out,float offset=0,float sx=1,float sy=1){
 if(v.size()<802||h.size()<24||memcmp(v.data(),"Voxel Animation",15))return false;unsigned count=word(v.data()+20),bodySize=word(v.data()+28),frames=word(h.data()+16),layers=word(h.data()+20);
 if(!count||count>32||word(v.data()+24)!=count||!frames||frames>4096||layers!=count||uint64_t(802)+count*28+bodySize+count*92>v.size()||uint64_t(24)+layers*16+uint64_t(layers)*frames*48>h.size())return false;
 Memory m;uint32_t body=m.append(v.data()+802+count*28,bodySize);if(!body)return false;std::vector<voxel::Tail> tails(count);std::vector<std::array<float,12>> matrices(size_t(count)*frames);
 for(unsigned i=0;i<count;++i){const auto*p=v.data()+802+count*28+bodySize+i*92;auto&t=tails[i];t.start=body+word(p);t.end=body+word(p+4);t.data=body+word(p+8);memcpy(&t.multiplier,p+12,4);memcpy(t.matrix,p+16,48);float b[6];memcpy(b,p+64,24);memcpy(t.size,p+88,3);t.normal=p[91];
  if(!voxel::finite(t.multiplier)||t.multiplier<=0||t.multiplier>64)return false;
  for(int j=0;j<8;++j)for(int axis=0;axis<3;++axis)t.bounds[j*3+axis]=b[axis+((j&(1<<axis))?3:0)];
  int layer=-1;for(unsigned k=0;k<layers;++k)if(!memcmp(v.data()+802+i*28,h.data()+24+k*16,16)){layer=int(k);break;}if(layer<0)return false;
  for(unsigned frame=0;frame<frames;++frame){auto&matrix=matrices[size_t(frame)*count+i];memcpy(matrix.data(),h.data()+24+layers*16+(size_t(frame)*layers+layer)*48,48);for(int axis=0;axis<3;++axis)matrix[axis*4+3]*=t.multiplier;}
 }
 uint32_t tail=m.append(tails.data(),tails.size()*sizeof(voxel::Tail)),matrix=m.append(matrices.data(),matrices.size()*48);if(!tail||!matrix)return false;
 voxel::Library lib{0,count,count,bodySize,0,tail,body};uint32_t library=m.append(&lib,sizeof lib);uint32_t motion[4]={0,layers,frames,matrix};uint32_t hva=m.append(motion,sizeof motion);return library&&hva&&voxel::capturePart(m,library,hva,out,offset,sx,sy);
}
inline bool rawVxl(const std::vector<uint8_t>&v,voxel::Model&out){if(v.size()<802||std::memcmp(v.data(),"Voxel Animation",15))return false;unsigned layers=word(v.data()+20);if(!layers||layers>32||v.size()<802+layers*28)return false;std::vector<uint8_t>h(24+layers*16+layers*48);uint32_t frames=1;std::memcpy(h.data()+16,&frames,4);std::memcpy(h.data()+20,&layers,4);auto identity=voxelposture::identity();for(unsigned i=0;i<layers;++i){std::memcpy(h.data()+24+i*16,v.data()+802+i*28,16);std::memcpy(h.data()+24+layers*16+i*48,identity.data(),48);}return vxl(v,h,out);}
// Exact immutable owners are the source identity, not a filename or a
// recycled native pointer. Weak keys do not keep evicted file bytes alive.
struct GeometryKey {
 std::vector<std::weak_ptr<const void>> inputs;
 float sx=1,sy=1;
 int part=0;
 bool operator<(const GeometryKey&o)const{
  std::owner_less<std::weak_ptr<const void>> less;
  if(std::lexicographical_compare(inputs.begin(),inputs.end(),o.inputs.begin(),o.inputs.end(),less))return true;
  if(std::lexicographical_compare(o.inputs.begin(),o.inputs.end(),inputs.begin(),inputs.end(),less))return false;
  return std::tie(sx,sy,part)<std::tie(o.sx,o.sy,o.part);
 }
};
class GeometryBank {
 using Model=std::shared_ptr<const voxel::Model>;
 struct Entry{Model model;size_t cost;std::list<GeometryKey>::iterator recent;};
 std::mutex mutex_;
 std::map<GeometryKey,Entry> entries_;
 std::map<GeometryKey,std::weak_ptr<std::mutex>> flights_;
 std::list<GeometryKey> recent_;
 size_t bytes_=0,budget_;
 unsigned sweep_=0;
 static size_t cost(const voxel::Model&model){
  size_t n=sizeof(model)+model.faces.capacity()*sizeof(voxel::Face);
  std::set<const voxel::Motion*> motions;
  for(const auto&f:model.faces)if(f.motion&&motions.insert(f.motion.get()).second)
   n+=sizeof(voxel::Motion)+f.motion->changes.capacity()*sizeof(voxelposture::Matrix);
  return n+sizeof(Entry)+sizeof(GeometryKey);
 }
 Model find(const GeometryKey&key){
  auto i=entries_.find(key);if(i==entries_.end())return {};
  recent_.splice(recent_.end(),recent_,i->second.recent);return i->second.model;
 }
public:
 explicit GeometryBank(size_t budget=rendermemory::Geometry/2):budget_(budget){}
 template<class Build>Model load(const GeometryKey&key,Build build){
  std::shared_ptr<std::mutex> flight;
  {std::lock_guard<std::mutex>lock(mutex_);if(auto hit=find(key))return hit;
   if(++sweep_%256==0)for(auto i=flights_.begin();i!=flights_.end();)
    if(i->second.expired())i=flights_.erase(i);else ++i;
   auto&weak=flights_[key];flight=weak.lock();if(!flight){flight=std::make_shared<std::mutex>();weak=flight;}
  }
  std::lock_guard<std::mutex>lane(*flight);
  {std::lock_guard<std::mutex>lock(mutex_);if(auto hit=find(key))return hit;}
  auto model=std::make_shared<voxel::Model>();if(!build(*model)||model->faces.empty())return {};
  const size_t n=cost(*model);if(n>budget_)return model;
  std::lock_guard<std::mutex>lock(mutex_);
  while(!recent_.empty()&&(n>budget_-bytes_||entries_.size()>=8192)){
   auto old=entries_.find(recent_.front());bytes_-=old->second.cost;entries_.erase(old);recent_.pop_front();
  }
  recent_.push_back(key);entries_.emplace(key,Entry{model,n,std::prev(recent_.end())});bytes_+=n;return model;
 }
};
inline GeometryBank& diskGeometry(){static GeometryBank bank;return bank;}
inline std::shared_ptr<const voxel::Model> sharedVxl(const SharedBytes&v,const SharedBytes&h,float sx=1,float sy=1,int part=0){
 if(v.empty()||h.empty()||!std::isfinite(sx)||!std::isfinite(sy))return {};
 GeometryKey key{{v.pin(),h.pin()},sx,sy,part};
 return diskGeometry().load(key,[&](voxel::Model&model){
  if(!vxl(v.view(),h.view(),model,0,sx,sy))return false;
  for(auto&f:model.faces){f.turret=part!=0;f.part=uint8_t(part);}return true;
 });
}
inline std::shared_ptr<const voxel::Model> sharedComposition(const std::vector<std::shared_ptr<const voxel::Model>>&parts){
 if(parts.empty())return {};if(parts.size()==1)return parts.front();
 GeometryKey key;key.part=-1;for(const auto&p:parts){if(!p)return {};key.inputs.emplace_back(p);}
 return diskGeometry().load(key,[&](voxel::Model&model){for(const auto&p:parts)model.faces.insert(model.faces.end(),p->faces.begin(),p->faces.end());return true;});
}
template<class Read>std::string text(Read read,uint32_t p,unsigned n){if(p<0x10000||n>127)return {};char s[128]{};if(!read(p,s,n))return {};s[n]=0;return safe(s)?name(s):std::string{};}
template<class Read>std::string shapeName(Read read,uint32_t p){uint16_t tag=0;uint32_t filename=0;if(!read(p,&tag,2)||tag!=65535||!read(p+8,&filename,4)||filename<0x10000)return {};std::string s;return resourceName(read,filename,127,s)&&safe(s)?name(s):std::string{};}
}}
