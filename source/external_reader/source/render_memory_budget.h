#pragma once
#include <cstddef>
#include <cstdint>
namespace external {namespace rendermemory {
// Fixed on-demand CPU cache ceilings. The user's 8 GiB figure is a reference,
// not a global aggregate admission limit. The native page
// pool and image bank are shared across views, rather than multiplied per view.
// Keep 32-bit compatibility separate. These are not Vulkan device-memory limits.
constexpr bool Wide=sizeof(void*)>=8;
constexpr uint64_t TotalBytes=Wide?8ull*1024*1024*1024:768ull*1024*1024;
constexpr size_t NativePages=Wide?35746:2978; // shared:6GiB / 512MiB RGBA+scene-Z+native-u16-Z+A
constexpr size_t SharedImages=Wide?1536*1024*1024:96*1024*1024;
constexpr size_t SharedTiles=Wide?1024*1024*1024:64*1024*1024;
constexpr size_t FormationImages=Wide?64*1024*1024:8*1024*1024;
constexpr uint64_t MiB=1024ull*1024;
// Hysteresis: stop shrinking only after both monitored resources recover.
// Commit headroom matters even when physical RAM is still available.
inline bool imagePressure(bool prior,bool ramKnown,uint64_t ramFree,bool commitKnown,uint64_t commitFree){
 if((ramKnown&&ramFree<768*MiB)||(commitKnown&&commitFree<1024*MiB))return true;
 if(prior&&(!ramKnown||ramFree<1536*MiB||!commitKnown||commitFree<2048*MiB))return true;
 return false;
}
constexpr size_t PressuredImages=Wide?256*1024*1024:32*1024*1024;
constexpr size_t ImageGrowthStep=256*MiB;
constexpr size_t ExpandedImages=Wide?6ull*1024*1024*1024:SharedImages;
constexpr size_t NormalExpandedImages=Wide?3ull*1024*1024*1024:SharedImages;
// Increase the limit only when measured eviction churn and available physical
// AND committed memory warrant it. Do not allocate to the limit proactively.
inline size_t imageBudget(size_t prior,bool pressure,bool ramKnown,uint64_t ramFree,bool commitKnown,uint64_t commitFree,uint64_t evictedBytes){
 if(pressure)return PressuredImages;
 if(!Wide||!ramKnown||!commitKnown||ramFree<4096*MiB||commitFree<4096*MiB)return SharedImages;
 size_t budget=prior<SharedImages?SharedImages:prior>ExpandedImages?ExpandedImages:prior;
 // The 3 GiB ceiling was saturated with >1 GiB/10s of churn on a
 // machine with tens of GiB free. Grow on demand, not at startup.
 // Crossing 3 GiB requires abundant physical AND commit headroom.
 const size_t cap=ramFree>=16384*MiB&&commitFree>=16384*MiB?ExpandedImages:NormalExpandedImages;
 if(evictedBytes>=32*MiB&&ramFree>=8192*MiB&&commitFree>=8192*MiB&&budget<cap){
  const size_t step=evictedBytes>=512*MiB?size_t(1024*MiB):ImageGrowthStep;
  budget+=step;if(budget>cap)budget=cap;
 }
 return budget;
}
constexpr size_t PressuredFormationImages=Wide?8*1024*1024:4*1024*1024;
constexpr size_t Geometry=Wide?512*1024*1024:128*1024*1024;
constexpr size_t PosePixels=Wide?128*1024*1024:8*1024*1024;
constexpr size_t LiveFaces=Wide?32*1024*1024:2*1024*1024;
constexpr size_t PacketBytes=Wide?512*1024*1024:64*1024*1024;
constexpr size_t LitPixels=Wide?64*1024*1024:4*1024*1024;
constexpr size_t RasterBytes=Wide?512*1024*1024:64*1024*1024;
constexpr size_t AreaPrefixes=Wide?512*1024*1024:32*1024*1024; // shared CPU area sums
}}
