#include "../../external_reader/source/native_image_bank.h"
#include <cassert>
#include <thread>
#include <iostream>
int main(){
 using namespace external::nativeimages;Bank bank(12000);Key one;one.values[0]=7;one.values[1]=9;one.palette[3]=0xffaabbcc;
 auto image=std::make_shared<external::voxel::Image>();image->width=image->height=20;image->pixels.assign(400,0xffaabbcc);image->depth.assign(400,1);
 assert(!bank.get(one));bank.put(one,image);auto held=bank.get(one);assert(held==image);assert(bank.get(one)==held);
 // Concurrent misses must converge on a single immutable owner, even
 // when pressure would reject a new key. No second full pixel copy.
 auto dupe=std::make_shared<const external::voxel::Image>(*image);assert(dupe!=held&&bank.put(one,dupe)==held);
 Bank cold(12000);std::shared_ptr<const external::voxel::Image> firstOwner,secondOwner;
 std::thread ca([&]{firstOwner=cold.put(one,image);}),cb([&]{secondOwner=cold.put(one,dupe);});
 ca.join();cb.join();assert(firstOwner&&firstOwner==secondOwner&&cold.stats().insertions==1);
 bank.setBudget(0,0);assert(bank.put(one,dupe)==held);bank.setBudget(12000);

 // A later viewport owns the identical immutable native result, not a copy
 // of a minimap or a second rasterization. Profile/world/color keys separate.
 for(int field:{0,1,2,10,15,20}){auto changed=one;++changed.values[field];assert(!bank.get(changed));}
 auto color=one;++color.palette[3];assert(!bank.get(color));
 // Identical captured infantry bytes/palette/pose stay identical after a
 // global archive revision, parent change or native SHP pointer relocation.
 Key captured;captured.values.fill(9);captured.palette[8]=0xff345678;
 auto relocated=captured;for(unsigned f:{2,7,8,14,15,16,22})++relocated.values[f];
 canonicalCapturedShp(captured,1);canonicalCapturedShp(relocated,1);
 assert(!(captured<relocated)&&!(relocated<captured));
 auto changedFrame=captured;++changedFrame.values[12];assert(captured<changedFrame||changedFrame<captured);
 auto changedPalette=captured;++changedPalette.palette[8];assert(captured<changedPalette||changedPalette<captured);
 Key vehicle;vehicle.values[16]=5;canonicalCapturedShp(vehicle,2);assert(vehicle.values[16]==5);
 Key building;building.values.fill(7);auto originalBuilding=building;canonicalCapturedShp(building,3);
 assert(!(building<originalBuilding)&&!(originalBuilding<building));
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
 // Material attribution must account for exactly the bytes evicted and
 // leave the aggregate budget and canonical owner semantics unchanged.
 Bank classified(unit*2);const auto sprite=materialClass(1,false),vox=materialClass(2,true);
 assert(!classified.get(k1,sprite));classified.put(k1,tiny,sprite);classified.put(k2,tiny,vox);
 assert(classified.get(k2,vox)==tiny);classified.put(k3,tiny,vox);
 const auto classes=classified.materialStats();
 assert(classes[sprite].misses==1&&classes[sprite].insertions==1&&classes[sprite].evictions==1&&classes[sprite].resident==0&&classes[sprite].evictedBytes==unit);
 assert(classes[vox].hits==1&&classes[vox].insertions==2&&classes[vox].resident==unit*2);
 assert(classified.stats().resident==classes[sprite].resident+classes[vox].resident);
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
 assert(imageBudget(NormalExpandedImages,false,true,32768*MiB,true,32768*MiB,512*MiB)==(Wide?NormalExpandedImages+1024*MiB:SharedImages));
 assert(imageBudget(NormalExpandedImages,false,true,12288*MiB,true,12288*MiB,512*MiB)==NormalExpandedImages);
 assert(imageBudget(grown,false,true,32768*MiB,false,0,64*MiB)==SharedImages);
 std::cout<<"PASS native pre-scale image identity, 10000 concurrent shared reads, world/profile/palette isolation, bounded eviction and live ownership\n";
}
