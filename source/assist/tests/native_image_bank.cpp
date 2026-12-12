#include "../../external_reader/source/native_image_bank.h"
#include <cassert>
#include <thread>
#include <iostream>
int main(){
 using namespace external::nativeimages;Bank bank(12000);Key one;one.values[0]=7;one.values[1]=9;one.palette[3]=0xffaabbcc;
 auto image=std::make_shared<external::voxel::Image>();image->width=image->height=20;image->pixels.assign(400,0xffaabbcc);image->depth.assign(400,1);
 assert(!bank.get(one));bank.put(one,image);auto held=bank.get(one);assert(held==image);assert(bank.get(one)==held);
 // A later viewport owns the identical immutable native result, not a copy
 // of a minimap or a second rasterization. Profile/world/color keys separate.
 for(int field:{0,1,2,10,15,20}){auto changed=one;++changed.values[field];assert(!bank.get(changed));}
 auto color=one;++color.palette[3];assert(!bank.get(color));
 std::thread a([&]{for(int i=0;i<5000;++i)assert(bank.get(one)==held);});std::thread b([&]{for(int i=0;i<5000;++i)assert(bank.get(one)==held);});a.join();b.join();
 for(int i=0;i<10;++i){auto key=one;key.values[2]=i+1;bank.put(key,image);assert(bank.stats().resident<=12000);}assert(held->pixels[0]==0xffaabbcc); // eviction never invalidates a live reader
 auto incomplete=std::make_shared<external::voxel::Image>(*image);incomplete->incomplete=true;Key missing;bank.put(missing,incomplete);assert(!bank.get(missing));
 // LRU order follows reads, including duplicate puts; a large incoming image
 // may evict several entries without scanning all cached poses each time.
 Bank limited(12000);Key k1,k2,k3;k1.values[0]=1;k2.values[0]=2;k3.values[0]=3;
 auto tiny=std::make_shared<external::voxel::Image>();tiny->width=tiny->height=1;tiny->pixels={0xff123456};
 limited.put(k1,tiny);auto unit=limited.stats().resident;Bank pair(unit*2);
 pair.put(k1,tiny);pair.put(k2,tiny);assert(pair.get(k1)==tiny);pair.put(k1,tiny);pair.put(k3,tiny);
 assert(!pair.get(k2)&&pair.get(k1)==tiny&&pair.get(k3)==tiny&&pair.stats().entries==2);
 assert(pair.stats().insertions==3&&pair.stats().evictions==1&&pair.stats().evictedBytes==unit);
 // One-pass animation/camera scan cannot evict repeated hot entries.
 Bank segmented(unit*4);segmented.put(k1,tiny);segmented.put(k2,tiny);assert(segmented.get(k1)==tiny&&segmented.get(k2)==tiny);
 for(unsigned i=4;i<100;++i){Key scan;scan.values[0]=i;segmented.put(scan,tiny);}
 assert(segmented.get(k1)==tiny&&segmented.get(k2)==tiny&&segmented.stats().protectedEntries==2);
 assert(segmented.stats().promotions==2&&segmented.stats().evictions>0&&segmented.stats().resident<=unit*4);
 // Protected occupancy is bounded: a new second-use image demotes the oldest.
 segmented.put(k3,tiny);assert(segmented.get(k3)==tiny);
 assert(segmented.stats().protectedBytes<=segmented.limit()-segmented.limit()/4);
 // Pressure trims are bounded; active immutable references survive.
 Bank pressure(unit*4);pressure.put(k1,tiny);pressure.put(k2,tiny);pressure.put(k3,tiny);
 assert(pressure.get(k1)==tiny);
 assert(pressure.setBudget(unit,1)==unit&&pressure.stats().entries==2);
 assert(!pressure.get(k2)&&pressure.get(k1)==tiny);
 assert(pressure.setBudget(unit,1)==unit&&pressure.stats().entries==1);
 assert(pressure.stats().trimmed==2&&pressure.stats().trimmedBytes==2*unit&&pressure.stats().evictions==0);
 pressure.setBudget(unit*4);pressure.put(k3,tiny);assert(pressure.get(k3)==tiny);
 // A rendered frame already owning an evicted image must be able to
 // share it with the next viewport. No strong cache ownership, no second
 // eviction, no identity changes, and weak entries expire or stay bounded.
 Bank weakBank(unit,2);
 auto live=std::make_shared<external::voxel::Image>(*tiny);
 auto*original=live.get();weakBank.put(k1,live);weakBank.put(k2,tiny);
 auto stats=weakBank.stats();assert(stats.resident<=unit&&stats.evictions==1&&stats.weakEntries==1&&stats.liveRetiredBytes==unit);
 assert(weakBank.get(k1).get()==original&&weakBank.stats().weakHits==1&&weakBank.stats().evictions==1);
 live.reset();assert(!weakBank.get(k1)&&weakBank.stats().weakEntries==0);
 auto pinned=std::make_shared<external::voxel::Image>(*tiny);weakBank.put(k3,pinned);
 for(unsigned i=400;i<425;++i){Key key;key.values[0]=i;weakBank.put(key,tiny);assert(weakBank.stats().weakEntries<=2&&weakBank.stats().resident<=unit);}
 // Weak index is an optimization, never a substitute for key equality.
 Key different=k3;different.palette[3]=123;assert(!weakBank.get(different));
 using namespace external::rendermemory;
 assert(imagePressure(false,true,4096*MiB,true,500*MiB));
 assert(imagePressure(true,true,4096*MiB,true,1500*MiB));
 assert(!imagePressure(true,true,4096*MiB,true,3000*MiB));
 assert(imageBudget(SharedImages,true,true,32768*MiB,true,32768*MiB,64*MiB)==PressuredImages);
 assert(imageBudget(SharedImages,false,true,32768*MiB,true,32768*MiB,0)==SharedImages);
 const auto grown=imageBudget(SharedImages,false,true,32768*MiB,true,32768*MiB,64*MiB);
 assert(grown==(Wide?SharedImages+ImageGrowthStep:SharedImages));
 assert(imageBudget(grown,false,true,32768*MiB,true,32768*MiB,0)==grown);
 assert(imageBudget(grown,false,true,2048*MiB,true,32768*MiB,64*MiB)==SharedImages);
 assert(imageBudget(ExpandedImages,false,true,32768*MiB,true,32768*MiB,64*MiB)==ExpandedImages);
 assert(imageBudget(grown,false,true,32768*MiB,false,0,64*MiB)==SharedImages);
 std::cout<<"PASS native pre-scale image identity, 10000 concurrent shared reads, world/profile/palette isolation, bounded eviction and live ownership\n";
}
