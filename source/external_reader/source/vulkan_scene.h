#pragma once
#include "vulkan_scene_types.h"
#include "gpu_draw_encoding.h"
#include "gpu_scene_sources.h"
#include "gpu_scene_bins.h"
#include "gpu_phase_csr.h"
#include "gpu_scene_dispatch.h"
#include "vulkan_present.h"
#include "gpu_motion.h"
#include "vulkan_scene_spirv.h"
#include "gpu_effect_plan.h"
#include "gpu_effects_spirv.h"
#include "vulkan_voxel_backend.h"
#include "vulkan_xbrz_backend.h"
#include "gpu_xbrz_selfcheck.h"
#include "vulkan_shroud_backend.h"
#include <set>
#include "immutable_atlas_plan.h"
#include "../../shared/source/gpu_fault_guard.h"
#include <cstdio>
#include <exception>
namespace external { namespace vulkancompute {
// Per-pixel ordered composition: a pixel is owned by one invocation, while
// 32x32 bins restrict it to sprites which can affect that region. No atomics,
// inter-draw barriers or per-sprite framebuffer readbacks are needed.
class FrameResolve : public Resolve {
 DirectOutput direct_{*this};
 using Source=immutableatlas::Source;using Resident=immutableatlas::Resident;using UploadPlan=immutableatlas::Plan;
 struct SceneParams {uint32_t width,height,drawsOffset,binsOffset,refsOffset,binColumns,depthOffset,fogOffset,clipLeft,clipTop,clipRight,clipBottom,depthWidth,depthXOffset,depthYOffset,guideOffset,baseMotionX,baseMotionY,depthFar,depthScale,firstDraw,lastDraw,stateOffset,zaOffset,phase,alphaOffset,alphaCount,nativeScene,nativeScaleX,nativeScaleY,format,reserved;};
 static constexpr VkDeviceSize MaterialBytes=120ull*1024*1024;
 gpuvoxel::Stage voxels_{*this};
 gpuxbrz::Stage xbrz_{*this};
 gpushroud::Stage shroud_{*this};
 static constexpr uint32_t Missing=0xffffffffu,DrawWords=64,MaxDraws=65536,MaxRefs=8*1024*1024;
 Buffer materials_,materialUpload_,commands_;
 scenebins::Plan bins_;
 std::vector<uint32_t>metadata_;
 gpumotion::History motionHistory_;std::shared_ptr<const gpumotion::Guides> guides_;bool guidesBuffered_=false;
 int guideRejectedWidth_=0,guideRejectedHeight_=0;uint64_t guideAllocationFailures_=0;
 std::vector<Resident> colorResident_,materialResident_;
 // Frequent scene submissions reuse the large per-draw preparation arrays.
 // Keep capacity, not old image owners. A nested xBRZ self-check or guide
 // fallback receives separate scratch while the outer packet is still live.
 struct FrameScratch {
  std::vector<Source> colors,materials;
  std::vector<std::array<size_t,8>> drawSources;
  std::vector<scenesources::Bounds> bounds;
  std::vector<size_t> tileSources,effectSources,effectTables;
  UploadPlan colorPlan,materialPlan;
  immutableatlas::Scratch atlas;
  void clear(){colors.clear();materials.clear();drawSources.clear();bounds.clear();tileSources.clear();effectSources.clear();effectTables.clear();colorPlan.clear();materialPlan.clear();}
 } scratch_;
 bool scratchBusy_=false;
 struct ScratchLease {
  FrameScratch nested;FrameScratch&scratch;bool&busy;const bool primary;
  ScratchLease(FrameScratch&storage,bool&inUse):scratch(inUse?nested:storage),busy(inUse),primary(!inUse){if(primary)busy=true;scratch.clear();}
  ~ScratchLease(){scratch.clear();if(primary)busy=false;}
 };
 VkDescriptorSetLayout sceneDescriptorLayout_=VK_NULL_HANDLE;VkPipelineLayout scenePipelineLayout_=VK_NULL_HANDLE;
 VkDescriptorPool sceneDescriptorPool_=VK_NULL_HANDLE;VkDescriptorSet sceneDescriptors_=VK_NULL_HANDLE;
 VkPipeline scenePipeline_=VK_NULL_HANDLE,scene64Pipeline_=VK_NULL_HANDLE,effectsPipeline_=VK_NULL_HANDLE;
 bool sceneReady_=false,xbrzChecked_=false,xbrzChecking_=false,xbrzRejected_=false;
 unsigned faultStage_=0;
 uint64_t sceneInvocations_=0,fullSceneInvocations_=0;
 void recordFault(const char*reason){
#ifdef _WIN32
  wchar_t path[MAX_PATH]{};DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);if(!n||n>=MAX_PATH-40)return;while(n&&path[n-1]!=L'\\'&&path[n-1]!=L'/')--n;const wchar_t name[]=L"RA2Toolbox-gpu-fault.log";std::copy(std::begin(name),std::end(name),path+n);HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)return;DWORD written=0;WriteFile(file,reason,DWORD(std::strlen(reason)),&written,nullptr);WriteFile(file,"\r\n",2,&written,nullptr);CloseHandle(file);
#else
  (void)reason;
#endif
 }
 template<class T>static Source source(const std::shared_ptr<const std::vector<T>>& v){return v?Source{std::shared_ptr<const void>(v,v.get()),v->data(),v->size()*sizeof(T)}:Source{};}
 bool plan(const std::vector<Source>&input,const std::vector<Resident>&resident,UploadPlan&out,VkDeviceSize maximum,immutableatlas::Scratch&scratch){
  return immutableatlas::buildWithScratch(input,resident,out,maximum,scratch)||fail("Invalid or oversized immutable GPU scene sources");
 }
 bool uploadPlan(const std::vector<Source>&input,const UploadPlan&plan,Buffer&staging,std::vector<VkBufferCopy>&copies,VkDeviceSize maximum){
  if(!plan.bytes)return true;if(!buffer(staging,plan.bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,true,false,maximum))return fatal("GPU scene staging allocation failed");
  VkDeviceSize offset=0;for(size_t i:plan.dirty){const auto&s=input[i];if(s.generated)continue;VkDeviceSize bytes=((s.bytes+3)/4)*4;std::memcpy(static_cast<char*>(staging.mapped)+offset,s.data,s.bytes);if(bytes>s.bytes)std::memset(static_cast<char*>(staging.mapped)+offset+s.bytes,0,size_t(bytes-s.bytes));VkBufferCopy copy{offset,VkDeviceSize(plan.offsets[i])*4,bytes};if(!copies.empty()&&copies.back().srcOffset+copies.back().size==copy.srcOffset&&copies.back().dstOffset+copies.back().size==copy.dstOffset)copies.back().size+=bytes;else copies.push_back(copy);offset+=bytes;}
  if(!flush(staging))return fatal("GPU scene staging flush failed");return true;
 }
 bool pipeline(const uint32_t*words,size_t bytes,VkPipeline&out){
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=bytes;sm.pCode=words;VkShaderModule module=VK_NULL_HANDLE;
  if(vkCreateShaderModule_(device_,&sm,nullptr,&module)!=VK_SUCCESS)return fatal("GPU scene shader creation failed");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";cp.layout=scenePipelineLayout_;
  VkResult status=vkCreateComputePipelines_(device_,VK_NULL_HANDLE,1,&cp,nullptr,&out);vkDestroyShaderModule_(device_,module,nullptr);return status==VK_SUCCESS||fatal("GPU scene pipeline creation failed");
 }
 bool sceneInitialize(){
  if(!initialize())return false;if(sceneReady_)return true;
  if(properties_.limits.maxPerStageDescriptorStorageBuffers<4||properties_.limits.maxDescriptorSetStorageBuffers<4)return fatal("GPU scene storage bindings unavailable");
  VkDescriptorSetLayoutBinding bindings[4]{};for(uint32_t i=0;i<4;++i){bindings[i].binding=i;bindings[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;bindings[i].descriptorCount=1;bindings[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;}
  VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};ds.bindingCount=4;ds.pBindings=bindings;if(vkCreateDescriptorSetLayout_(device_,&ds,nullptr,&sceneDescriptorLayout_)!=VK_SUCCESS)return fatal("GPU scene descriptor layout failed");
  VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(SceneParams)};VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&sceneDescriptorLayout_;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&push;
  if(vkCreatePipelineLayout_(device_,&pl,nullptr,&scenePipelineLayout_)!=VK_SUCCESS)return fatal("GPU scene pipeline layout failed");
  if(!pipeline(SceneShader,sizeof(SceneShader),scenePipeline_))return false;
  VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,4};VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pool.maxSets=1;pool.poolSizeCount=1;pool.pPoolSizes=&size;
  if(vkCreateDescriptorPool_(device_,&pool,nullptr,&sceneDescriptorPool_)!=VK_SUCCESS)return fatal("GPU scene descriptor pool failed");
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};alloc.descriptorPool=sceneDescriptorPool_;alloc.descriptorSetCount=1;alloc.pSetLayouts=&sceneDescriptorLayout_;
  if(vkAllocateDescriptorSets_(device_,&alloc,&sceneDescriptors_)!=VK_SUCCESS)return fatal("GPU scene descriptor allocation failed");
  if(!buffer(materials_,MaterialBytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,false,true))return fatal("GPU scene material atlas allocation failed");sceneReady_=true;return true;
 }
 bool verifyXbrz(){
  if(xbrzRejected_)return fail("GPU xBRZ device self-check failed; CPU fallback");if(xbrzChecked_||xbrzChecking_)return true;
  xbrzChecking_=true;FrameJob check;check.width=63;check.height=28;
  auto source=std::make_shared<const std::vector<uint32_t>>(gpuxbrz::SelfCheckSource,gpuxbrz::SelfCheckSource+49);
  int left=0;for(int factor:{2,3,4}){check.baseTiles.push_back({source,7,7,left,0,7*factor,7*factor,0,0,1,1,factor});left+=7*factor;}
  std::vector<uint32_t> pixels;bool matches=renderFrame(check,pixels);left=0;
  if(matches)for(int factor:{2,3,4}){const uint32_t*expected=factor==2?gpuxbrz::SelfCheck2:factor==3?gpuxbrz::SelfCheck3:gpuxbrz::SelfCheck4;const int size=7*factor;for(int y=0;y<size;++y)for(int x=0;x<size;++x)if(pixels[size_t(y)*63+left+x]!=expected[size_t(y)*size+x])matches=false;left+=size;}
  xbrzChecking_=false;xbrzChecked_=matches;xbrzRejected_=!matches;
  if(!matches)return fail("GPU xBRZ device self-check failed; CPU fallback");
  diagnostics_.uploads=diagnostics_.uploadedBytes=diagnostics_.dispatches=diagnostics_.readbacks=diagnostics_.xbrzBuilds=diagnostics_.voxelRasters=0;diagnostics_.prepareMilliseconds=diagnostics_.waitMilliseconds=diagnostics_.readbackMilliseconds=0;return true;
 }
 static uint32_t bits(float value){uint32_t result;std::memcpy(&result,&value,4);return result;}
 void sceneClose(){
  if(abandoned_)return;
  if(!device_)return;
  if(inFlight_&&vkGetFenceStatus_&&vkGetFenceStatus_(device_,fence_)!=VK_SUCCESS)return;
  destroy(materials_);destroy(materialUpload_);destroy(commands_);
  if(scenePipeline_&&vkDestroyPipeline_)vkDestroyPipeline_(device_,scenePipeline_,nullptr);
  if(scene64Pipeline_&&vkDestroyPipeline_)vkDestroyPipeline_(device_,scene64Pipeline_,nullptr);
  if(effectsPipeline_&&vkDestroyPipeline_)vkDestroyPipeline_(device_,effectsPipeline_,nullptr);
  if(sceneDescriptorPool_&&vkDestroyDescriptorPool_)vkDestroyDescriptorPool_(device_,sceneDescriptorPool_,nullptr);
  if(scenePipelineLayout_&&vkDestroyPipelineLayout_)vkDestroyPipelineLayout_(device_,scenePipelineLayout_,nullptr);
  if(sceneDescriptorLayout_&&vkDestroyDescriptorSetLayout_)vkDestroyDescriptorSetLayout_(device_,sceneDescriptorLayout_,nullptr);
  scenePipeline_=scene64Pipeline_=effectsPipeline_=VK_NULL_HANDLE;sceneDescriptorPool_=VK_NULL_HANDLE;sceneDescriptors_=VK_NULL_HANDLE;scenePipelineLayout_=VK_NULL_HANDLE;sceneDescriptorLayout_=VK_NULL_HANDLE;sceneReady_=false;
 }
 void cleanupFailure(){if(!disabled_||inFlight_)return;direct_.close();shroud_.release();voxels_.close();xbrz_.close();sceneClose();colorResident_.clear();materialResident_.clear();Resolve::close();memoryDiagnostics();}
public:
 ~FrameResolve(){sceneClose();}
 bool supportsFloat64(){return initialize()&&features_.shaderFloat64;}
 bool render(int w,int h,const std::vector<TileJob>&jobs,std::vector<uint32_t>&out){guides_.reset();motionHistory_.clear();if(guidesBuffered_&&!inFlight_){destroy(output_);destroy(readback_);guidesBuffered_=false;}for(const auto&job:jobs)if(job.reconstructionFactor){FrameJob frame;frame.width=w;frame.height=h;frame.baseTiles=jobs;return renderFrame(frame,out);}colorResident_.clear();const bool ok=Resolve::render(w,h,jobs,out);if(!ok)cleanupFailure();return ok;}
 std::shared_ptr<const gpumotion::Guides> guides()const{return guides_;}
 uint64_t guideAllocationFailures()const{return guideAllocationFailures_;}
 const scenebins::Cost&sceneBinCost()const{return bins_.cost;}
 uint64_t sceneInvocations()const{return sceneInvocations_;}
 uint64_t fullSceneInvocations()const{return fullSceneInvocations_;}
 bool renderFrame(const FrameJob&frame,std::vector<uint32_t>&out,std::vector<uint8_t>*maskOut=nullptr,std::shared_ptr<const gpupresent::Frame>*gpuOut=nullptr){
  guides_.reset();if(gpuOut)gpuOut->reset();if(abandoned_)return false;
  struct Context {FrameResolve*self;const FrameJob*frame;std::vector<uint32_t>*out;std::vector<uint8_t>*mask;std::shared_ptr<const gpupresent::Frame>*gpu;}context{this,&frame,&out,maskOut,gpuOut};
  RA2GpuFault fault;int result=0;try{result=RA2GuardGpuCall([](void*raw)->int{auto&c=*static_cast<Context*>(raw);bool ok=c.self->renderFrameImpl(*c.frame,*c.out,c.mask,c.gpu);if(!ok){if(!c.self->diagnostics_.available&&!c.self->diagnostics_.reason.empty())c.self->recordFault(c.self->diagnostics_.reason.c_str());c.self->motionHistory_.clear();c.self->faultStage_=8;c.self->cleanupFailure();}return ok?1:0;},&context,&fault);}catch(const std::exception&e){char reason[384]{};std::snprintf(reason,sizeof reason,"GPU C++ exception stage=%u: %.240s",faultStage_,e.what());recordFault(reason);abandon(reason);result=0;}
  if(result<0){scratch_.clear();scratch_.atlas.active.clear();scratchBusy_=false;char reason[256]{};std::snprintf(reason,sizeof reason,"GPU host fault code=%08X address=%llX stage=%u; CPU fallback",unsigned(fault.code),static_cast<unsigned long long>(fault.address),faultStage_);recordFault(reason);abandon(reason);}
  if(result!=1){motionHistory_.clear();return false;}return true;
 }
private:
 bool renderFrameImpl(const FrameJob&frame,std::vector<uint32_t>&out,std::vector<uint8_t>*maskOut,std::shared_ptr<const gpupresent::Frame>*gpuOut=nullptr){
  faultStage_=1;
  sceneInvocations_=fullSceneInvocations_=0;
  const auto started=std::chrono::steady_clock::now();diagnostics_.uploads=diagnostics_.uploadedBytes=diagnostics_.dispatches=diagnostics_.readbacks=diagnostics_.xbrzBuilds=diagnostics_.voxelRasters=0;diagnostics_.prepareMilliseconds=diagnostics_.waitMilliseconds=diagnostics_.readbackMilliseconds=0;
  const int w=frame.width,h=frame.height;const uint64_t pixels=uint64_t(std::max(0,w))*std::max(0,h);
  if(disabled_)return false;
  // The upper reference bits encode read-only runs; draw IDs occupy 16 bits.
  // Reject the whole packet before submission so the caller replays every draw.
  if(frame.draws.size()>MaxDraws)return fail("GPU scene draw references exceed 16-bit budget; complete CPU fallback");
  if(w<1||h<1||w>8192||h>8192||pixels>MaxPixels||(bool(frame.basePixels)==!frame.baseTiles.empty())||(frame.basePixels&&frame.basePixels->size()!=pixels)||(frame.baseDepth&&frame.baseDepthWidth==0&&frame.baseDepth->size()!=pixels)||(frame.fogAlpha&&frame.fogAlpha->size()!=pixels))return fail("Invalid GPU scene frame");
  if(!frame.collectGuides||w!=guideRejectedWidth_||h!=guideRejectedHeight_)guideRejectedWidth_=guideRejectedHeight_=0;
  gpumotion::Plan guidePlan;
  ScratchLease lease(scratch_,scratchBusy_);auto&scratch=lease.scratch;
  auto&colors=scratch.colors;auto&materials=scratch.materials;auto&drawSources=scratch.drawSources;size_t baseSource=0,baseDepth=0,baseDepthX=0,baseDepthY=0,fog=0;
  if(frame.basePixels){baseSource=colors.size();colors.push_back(source(frame.basePixels));}
  uint64_t coordinateCount=0;if(frame.baseTiles.size()>4096)return fail("GPU scene base tile count exceeded");
  auto&tileSources=scratch.tileSources;for(const auto&t:frame.baseTiles){
   if(bool(t.nearestXs)!=bool(t.nearestYs)||(t.nearestXs&&(!t.nearest||t.nearestXs->size()!=size_t(w)||t.nearestYs->size()!=size_t(h))))return fail("Invalid nearest GPU scene axes");
   if(t.reconstructionFactor&&(t.reconstructionFactor<2||t.reconstructionFactor>4))return fail("Invalid GPU xBRZ factor");
   const uint64_t f=t.reconstructionFactor?t.reconstructionFactor:1;
   if(uint64_t(t.sourceWidth)*f>8192||uint64_t(t.sourceHeight)*f>8192||uint64_t(t.sourceWidth)*t.sourceHeight*f*f>MaxPixels)return fail("GPU xBRZ dimensions exceeded");
   if(!t.pixels||t.sourceWidth<1||t.sourceHeight<1||t.sourceWidth>8192||t.sourceHeight>8192||uint64_t(t.sourceWidth)*t.sourceHeight!=t.pixels->size()||t.left<0||t.top<0||t.width<1||t.height<1||int64_t(t.left)+t.width>w||int64_t(t.top)+t.height>h||!std::isfinite(t.sourceX)||!std::isfinite(t.sourceY)||!std::isfinite(t.stepX)||!std::isfinite(t.stepY))return fail("Invalid GPU scene base tile");coordinateCount+=uint64_t(t.width)+t.height;if(coordinateCount>MaxCoordinates)return fail("GPU scene coordinate budget exceeded");tileSources.push_back(colors.size());if(t.reconstructionFactor){auto owner=std::shared_ptr<const void>(t.pixels,t.pixels.get());const uint64_t signature=(uint64_t(t.reconstructionFactor)<<56)|(uint64_t(t.sourceWidth)<<28)|uint64_t(t.sourceHeight);colors.push_back({owner,nullptr,t.pixels->size()*size_t(f)*size_t(f)*4,true,signature});}else colors.push_back(source(t.pixels));
  }
  for(size_t i=0;i<frame.baseTiles.size();++i)for(size_t k=0;k<i;++k){const auto&a=frame.baseTiles[i];const auto&b=frame.baseTiles[k];if(a.left<b.left+b.width&&b.left<a.left+a.width&&a.top<b.top+b.height&&b.top<a.top+a.height)return fail("GPU scene base tiles overlap");}
  if(frame.baseDepthWidth){if(!frame.baseDepth||frame.baseDepthWidth<1||frame.baseDepthHeight<1||frame.baseDepthWidth>8192||frame.baseDepthHeight>8192||uint64_t(frame.baseDepthWidth)*frame.baseDepthHeight>MaxPixels||frame.baseDepth->size()!=uint64_t(frame.baseDepthWidth)*frame.baseDepthHeight||!frame.baseDepthXs||!frame.baseDepthYs||frame.baseDepthXs->size()!=size_t(w)||frame.baseDepthYs->size()!=size_t(h))return fail("Invalid native GPU depth plane");for(auto x:*frame.baseDepthXs)if(x>=uint32_t(frame.baseDepthWidth))return fail("Invalid GPU depth X lookup");for(auto y:*frame.baseDepthYs)if(y>=uint32_t(frame.baseDepthHeight))return fail("Invalid GPU depth Y lookup");baseDepthX=materials.size();materials.push_back(source(frame.baseDepthXs));baseDepthY=materials.size();materials.push_back(source(frame.baseDepthYs));}
  if(frame.baseDepth){baseDepth=materials.size();materials.push_back(source(frame.baseDepth));}
  if(frame.maskPlan){if(frame.maskPlan->width!=w||frame.maskPlan->height!=h)return fail("GPU mask dimensions disagree");fog=materials.size();auto owner=std::shared_ptr<const void>(frame.maskPlan,frame.maskPlan.get());materials.push_back({owner,nullptr,frame.maskPlan->outputWords()*4,true,3});}
  else if(frame.fogAlpha){fog=materials.size();materials.push_back(source(frame.fogAlpha));}
  auto&effectSources=scratch.effectSources;auto&effectTables=scratch.effectTables;
  if(frame.effects){if(!frame.effects->valid||frame.effects->width!=w||frame.effects->height!=h)return fail("Invalid GPU effects plan");for(const auto&c:frame.effects->commands){effectSources.push_back(c.indices?materials.size():size_t(-1));if(c.indices)materials.push_back(source(c.indices));effectTables.push_back(c.tables?materials.size():size_t(-1));if(c.tables)materials.push_back(source(c.tables));}}
  auto&bounds=scratch.bounds;scenesources::Stats admission;
  if(const char*error=scenesources::append(frame,colors,materials,drawSources,bounds,admission))return fail(error);
  const bool needs64=admission.needs64,hasDisplacement=admission.displacement;
  bool collectGuides=frame.collectGuides&&!hasDisplacement&&!frame.effects&&!(w==guideRejectedWidth_&&h==guideRejectedHeight_)&&frame.baseDepth&&motionHistory_.prepare(frame,guidePlan);
  if(!collectGuides)motionHistory_.clear();
  if(admission.candidatePixels>128ull*1024*1024)return fail("GPU scene candidate budget exceeded");faultStage_=2;if(!sceneInitialize())return false;
  if(properties_.limits.maxPushConstantsSize<sizeof(SceneParams))return fatal("GPU scene push constants unavailable");
  bool rawTiles=admission.rawTiles;for(const auto&t:frame.baseTiles)rawTiles|=t.reconstructionFactor!=0;
  if((needs64||rawTiles)&&!features_.shaderFloat64)return fail("GPU scene sampling requires shaderFloat64; CPU fallback");faultStage_=3;
  if(needs64&&!scene64Pipeline_&&!pipeline(Scene64Shader,sizeof(Scene64Shader),scene64Pipeline_))return false;
  if(rawTiles&&!verifyXbrz())return false;
  faultStage_=4;auto&colorPlan=scratch.colorPlan;auto&materialPlan=scratch.materialPlan;if(!plan(colors,colorResident_,colorPlan,AtlasBytes,scratch.atlas)||!plan(materials,materialResident_,materialPlan,MaterialBytes,scratch.atlas))return false;
  std::vector<gpuxbrz::RawJob>rawJobs;
  for(size_t n=0;n<frame.baseTiles.size();++n){const auto&t=frame.baseTiles[n];if(t.reconstructionFactor&&colorPlan.changed(tileSources[n]))rawJobs.push_back({t.pixels,t.sourceWidth,t.sourceHeight,t.reconstructionFactor,colorPlan.offsets[tileSources[n]]});}
  for(size_t n=0;n<frame.draws.size();++n){const auto&d=frame.draws[n];if(scenesources::active(bounds[n])&&d.reconstructionSource&&colorPlan.changed(drawSources[n][3]))rawJobs.push_back({d.reconstructionSource,d.source.width,d.source.height,d.reconstructionFactor,colorPlan.offsets[drawSources[n][3]]});}
  {std::set<uint32_t>seen;rawJobs.erase(std::remove_if(rawJobs.begin(),rawJobs.end(),[&](const gpuxbrz::RawJob&job){return !seen.insert(job.outputOffset).second;}),rawJobs.end());}
  if(!xbrz_.prepare(rawJobs))return false;diagnostics_.xbrzAvailable=xbrz_.available();
  const bool maskDirty=frame.maskPlan&&materialPlan.changed(fog);
  if(frame.maskPlan&&!shroud_.prepare(frame.maskPlan,materials_.buffer,materialPlan.offsets[fog],MaterialBytes))return false;
  std::vector<gpuvoxel::Stage::Job>voxelJobs;
  for(size_t n=0;n<frame.draws.size();++n)if(scenesources::active(bounds[n])&&frame.draws[n].gpuRaster){const auto&s=drawSources[n];bool dirty=colorPlan.changed(s[0])||materialPlan.changed(s[2]);if(dirty)voxelJobs.push_back({frame.draws[n].gpuRaster,colorPlan.offsets[s[0]],materialPlan.offsets[s[2]]});}
  {std::set<std::pair<uint32_t,uint32_t>>seen;voxelJobs.erase(std::remove_if(voxelJobs.begin(),voxelJobs.end(),[&](const gpuvoxel::Stage::Job&job){return !seen.insert({job.colorOffset,job.indexOffset}).second;}),voxelJobs.end());}
  if(!voxels_.prepare(voxelJobs,atlas_.buffer,AtlasBytes,materials_.buffer,MaterialBytes))return false;
  std::vector<VkBufferCopy>colorCopies,materialCopies;if(!uploadPlan(colors,colorPlan,upload_,colorCopies,AtlasBytes)||!uploadPlan(materials,materialPlan,materialUpload_,materialCopies,MaterialBytes))return false;
  if(!scenebins::build(bounds,w,h,bins_,MaxRefs,{frame.clipLeft,frame.clipTop,frame.clipRight,frame.clipBottom}))return fail("GPU scene bin budget exceeded");
  const uint32_t cols=bins_.cost.columns;const size_t binCount=bins_.counts.size();
  const auto&counts=bins_.counts;const auto&starts=bins_.starts;auto&references=bins_.references;
  // Vera read-only reduction: opaque bodies replace every preceding admitted
  // color in this Z-read-only span. Encode spans in the upper reference bits;
  // the shader seeks the last admitted opaque pixel, then replays its tail.
  if(!frame.nativeScene)encodeReadOnlyRuns(frame.draws,references,starts);
  auto&metadata=metadata_;metadata.resize(frame.draws.size()*DrawWords);auto offset=[&](const UploadPlan&p,size_t n){return n==size_t(-1)?Missing:p.offsets[n];};
  for(size_t n=0;n<frame.draws.size();++n){const auto&d=frame.draws[n];const auto&s=drawSources[n];auto*dst=metadata.data()+n*DrawWords;
   std::array<uint32_t,8>at{{offset(colorPlan,s[0]),offset(materialPlan,s[1]),offset(materialPlan,s[2]),offset(colorPlan,s[3]),offset(colorPlan,s[4]),offset(materialPlan,s[5]),offset(materialPlan,s[6]),offset(materialPlan,s[7])}};
   encodeDraw(d,at,bounds[n],dst);
   if(collectGuides){dst[28]=bits(guidePlan.draws[n][0]);dst[29]=bits(guidePlan.draws[n][1]);dst[30]=guidePlan.eligible[n];}
  }
  SceneParams params{uint32_t(w),uint32_t(h),0,uint32_t(metadata.size()),0,cols,frame.baseDepth?materialPlan.offsets[baseDepth]:Missing,(frame.maskPlan||frame.fogAlpha)?materialPlan.offsets[fog]:Missing,uint32_t(std::clamp(frame.clipLeft,0,w)),uint32_t(std::clamp(frame.clipTop,0,h)),uint32_t(frame.clipRight<0?w:std::clamp(frame.clipRight,0,w)),uint32_t(frame.clipBottom<0?h:std::clamp(frame.clipBottom,0,h)),uint32_t(frame.baseDepthWidth),frame.baseDepthWidth?materialPlan.offsets[baseDepthX]:Missing,frame.baseDepthWidth?materialPlan.offsets[baseDepthY]:Missing,Missing,0,0,0,0};
  params.reserved=bins_.cost.size;
  if(collectGuides&&pixels*28>properties_.limits.maxStorageBufferRange){guideRejectedWidth_=w;guideRejectedHeight_=h;collectGuides=false;motionHistory_.clear();}
  if(collectGuides){params.guideOffset=uint32_t(pixels*4);params.baseMotionX=bits(guidePlan.base[0]);params.baseMotionY=bits(guidePlan.base[1]);params.depthFar=bits(frame.motion.depthFar);params.depthScale=bits(1.f/(frame.motion.depthNear-frame.motion.depthFar));}
  params.refsOffset=params.binsOffset+uint32_t(binCount*2);metadata.reserve(metadata.size()+binCount*2+references.size());for(size_t bin=0;bin<binCount;++bin){metadata.push_back(starts[bin]);metadata.push_back(counts[bin]);}metadata.insert(metadata.end(),references.begin(),references.end());
  std::vector<gpueffects::Dispatch>effectDispatches;bool waveSnapshot=false;
  if(frame.effects&&!frame.effects->commands.empty()){
   std::vector<uint32_t>alphaOffsets,tableOffsets;for(size_t n:effectSources)alphaOffsets.push_back(n==size_t(-1)?Missing:materialPlan.offsets[n]);for(size_t n:effectTables)tableOffsets.push_back(n==size_t(-1)?Missing:materialPlan.offsets[n]);
   if(!gpueffects::pack(*frame.effects,alphaOffsets,(frame.maskPlan||frame.fogAlpha)?materialPlan.offsets[fog]:Missing,metadata,effectDispatches,tableOffsets))return fail("GPU effect command budget exceeded");
   if(!effectsPipeline_&&!pipeline(EffectsShader,sizeof(EffectsShader),effectsPipeline_))return false;
   for(const auto&d:effectDispatches)waveSnapshot|=d.snapshot;
  }
  params.firstDraw=0;params.lastDraw=uint32_t(frame.draws.size());params.stateOffset=uint32_t(pixels);params.zaOffset=uint32_t(pixels*2);params.phase=1;params.nativeScene=frame.nativeScene;params.nativeScaleX=bits(frame.nativeScaleX);params.nativeScaleY=bits(frame.nativeScaleY);params.alphaOffset=uint32_t(metadata.size());params.alphaCount=0;
  if(frame.nativeScene&&frame.effects)for(size_t n=0;n<frame.effects->commands.size();++n)if(frame.effects->commands[n].words[0]==gpueffects::Alpha){auto c=frame.effects->commands[n].words;c[3]=effectSources[n]==size_t(-1)?Missing:materialPlan.offsets[effectSources[n]];metadata.insert(metadata.end(),c.begin(),c.end());++params.alphaCount;}
  const size_t originalMetadataWords=metadata.size();const phasecsr::Binding originalBins{params.binsOffset,params.refsOffset};std::vector<phasecsr::Binding>phaseBins;
  {
   const auto phases=phasecsr::partition(uint32_t(frame.draws.size()),[&](uint32_t n){return scenesources::active(bounds[n])&&frame.draws[n].displace;});
   const uint64_t storageWords=properties_.limits.maxStorageBufferRange/4,remaining=storageWords>metadata.size()?storageWords-metadata.size():0;
   const auto phased=phasecsr::build(references,starts,uint32_t(frame.draws.size()),phases,remaining);
   phasecsr::append(phased,metadata,originalBins,phaseBins,storageWords);
  }
  if(metadata.empty())metadata.push_back(0);const VkDeviceSize outputBytes=pixels*4,totalOutputBytes=outputBytes*(collectGuides?7:1),maskBytes=maskOut&&frame.maskPlan?frame.maskPlan->outputWords()*4:0,allocatedOutputBytes=std::max(totalOutputBytes,outputBytes*((waveSnapshot||hasDisplacement)?4:3));
  const bool direct=gpuOut&&!collectGuides&&!maskOut&&direct_.prepare(w,h);
  if(allocatedOutputBytes>properties_.limits.maxStorageBufferRange||uint64_t(metadata.size())*4>properties_.limits.maxStorageBufferRange)return fail("GPU scene storage range exceeded; CPU fallback");
  if(direct)destroy(readback_);
  if(guidesBuffered_&&!collectGuides){destroy(output_);destroy(readback_);}guidesBuffered_=collectGuides;
  bool framebufferReady=buffer(output_,allocatedOutputBytes,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT,false,collectGuides)&&(direct||buffer(readback_,totalOutputBytes+maskBytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true,collectGuides));
  if(framebufferReady){
   bool commandsReady=buffer(commands_,metadata.size()*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
   if(!commandsReady&&!phaseBins.empty()){
    metadata.resize(originalMetadataWords);phaseBins.clear();
    commandsReady=buffer(commands_,metadata.size()*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
   }
   framebufferReady=commandsReady;
  }
  if(!framebufferReady){
   if(collectGuides){++guideAllocationFailures_;destroy(output_);destroy(readback_);guidesBuffered_=false;motionHistory_.clear();FrameJob fallback=frame;fallback.collectGuides=false;const bool raw=renderFrameImpl(fallback,out,maskOut,gpuOut);guideRejectedWidth_=w;guideRejectedHeight_=h;return raw;}
   return fatal("GPU scene framebuffer allocation failed");
  }
  std::memcpy(commands_.mapped,metadata.data(),metadata.size()*4);if(!flush(commands_))return fatal("GPU scene command flush failed");
  std::vector<Coordinate>coords;std::vector<Dispatch>baseDispatches;
  for(size_t n=0;n<frame.baseTiles.size();++n){const auto&t=frame.baseTiles[n];int factor=t.reconstructionFactor?t.reconstructionFactor:1;const int sourceWidth=t.sourceWidth*factor,sourceHeight=t.sourceHeight*factor;Params p{colorPlan.offsets[tileSources[n]],uint32_t(sourceWidth),uint32_t(w),uint32_t(t.left),uint32_t(t.top),uint32_t(t.width),uint32_t(t.height),uint32_t(coords.size()),0};for(int x=0;x<t.width;++x)coords.push_back(coordinate(t.nearest?std::floor(t.sourceX+(t.nearestXs?double((*t.nearestXs)[t.left+x]):x*t.stepX)):t.sourceX+x*t.stepX,sourceWidth));p.yOffset=uint32_t(coords.size());for(int y=0;y<t.height;++y)coords.push_back(coordinate(t.nearest?std::floor(t.sourceY+(t.nearestYs?double((*t.nearestYs)[t.top+y]):y*t.stepY)):t.sourceY+y*t.stepY,sourceHeight));baseDispatches.push_back({p});}
  if(coords.size()>MaxCoordinates)return fail("GPU scene resolve coordinates exceeded");
  if(coords.empty())destroy(coordinates_);
  if(!coords.empty()){if(!buffer(coordinates_,coords.size()*sizeof(Coordinate),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true))return fatal("GPU scene coordinates allocation failed");std::memcpy(coordinates_.mapped,coords.data(),coords.size()*sizeof(Coordinate));if(!flush(coordinates_))return fatal("GPU scene coordinates flush failed");VkDescriptorBufferInfo infos[3]{{atlas_.buffer,0,AtlasBytes},{coordinates_.buffer,0,coords.size()*sizeof(Coordinate)},{output_.buffer,0,outputBytes}};VkWriteDescriptorSet writes[3]{};for(uint32_t i=0;i<3;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=descriptors_;writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[i].pBufferInfo=&infos[i];}vkUpdateDescriptorSets_(device_,3,writes,0,nullptr);}
  VkDescriptorBufferInfo infos[4]{{atlas_.buffer,0,AtlasBytes},{materials_.buffer,0,MaterialBytes},{commands_.buffer,0,metadata.size()*4},{output_.buffer,0,allocatedOutputBytes}};VkWriteDescriptorSet writes[4]{};for(uint32_t i=0;i<4;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=sceneDescriptors_;writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[i].pBufferInfo=&infos[i];}vkUpdateDescriptorSets_(device_,4,writes,0,nullptr);
  faultStage_=5;if(vkResetCommandPool_(device_,commandPool_,0)!=VK_SUCCESS||vkResetFences_(device_,1,&fence_)!=VK_SUCCESS)return fatal("GPU scene reset failed");VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;if(vkBeginCommandBuffer_(command_,&begin)!=VK_SUCCESS)return fatal("GPU scene record failed");
  if(!colorCopies.empty())vkCmdCopyBuffer_(command_,upload_.buffer,atlas_.buffer,uint32_t(colorCopies.size()),colorCopies.data());if(!materialCopies.empty())vkCmdCopyBuffer_(command_,materialUpload_.buffer,materials_.buffer,uint32_t(materialCopies.size()),materialCopies.data());
  if(!colorCopies.empty()&&frame.basePixels){VkMemoryBarrier copyBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};copyBarrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;copyBarrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&copyBarrier,0,nullptr,0,nullptr);}
  if(frame.basePixels){VkBufferCopy copy{VkDeviceSize(colorPlan.offsets[baseSource])*4,0,outputBytes};vkCmdCopyBuffer_(command_,atlas_.buffer,output_.buffer,1,&copy);}else vkCmdFillBuffer_(command_,output_.buffer,0,outputBytes,0xff080c08u);
  VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};before.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT;before.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,nullptr,0,nullptr);
  if(maskDirty){shroud_.record(command_);VkMemoryBarrier maskBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};maskBarrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;maskBarrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&maskBarrier,0,nullptr,0,nullptr);}
  if(!rawJobs.empty()&&!xbrz_.record(command_,atlas_.buffer))return false;
  if(!voxelJobs.empty())voxels_.record(command_);
  if(!baseDispatches.empty()){vkCmdBindPipeline_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_);vkCmdBindDescriptorSets_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout_,0,1,&descriptors_,0,nullptr);for(const auto&d:baseDispatches){vkCmdPushConstants_(command_,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Params),&d.params);vkCmdDispatch_(command_,(d.params.width+7)/8,(d.params.height+7)/8,1);}VkMemoryBarrier resolve{VK_STRUCTURE_TYPE_MEMORY_BARRIER};resolve.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;resolve.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&resolve,0,nullptr,0,nullptr);}
  vkCmdBindPipeline_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,needs64?scene64Pipeline_:scenePipeline_);vkCmdBindDescriptorSets_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,scenePipelineLayout_,0,1,&sceneDescriptors_,0,nullptr);
  size_t sceneDispatches=0,scenePhases=0;
  const bool globalFinal=collectGuides||(!frame.nativeScene&&(frame.maskPlan||frame.fogAlpha));
  auto dispatchScene=[&](uint32_t first,uint32_t last,bool serial,bool final){
   const bool initial=scenePhases==0;
   const auto binding=scenePhases<phaseBins.size()?phaseBins[scenePhases]:originalBins;
   ++scenePhases;
   const auto region=scenedispatch::region(bounds,first,last,w,h,initial,serial,final&&globalFinal,
       {frame.clipLeft,frame.clipTop,frame.clipRight,frame.clipBottom});
   fullSceneInvocations_+=serial?64:uint64_t((w+7)/8)*((h+7)/8)*64;
   sceneInvocations_+=region.invocations();
   if(!region.groupsX||!region.groupsY)return;
   params.binsOffset=binding.binsOffset;params.refsOffset=binding.refsOffset;
   params.firstDraw=first;params.lastDraw=last;params.format=region.origin();
   params.phase=(initial?1u:0u)|(serial?2u:0u)|(final?4u:0u);
   vkCmdPushConstants_(command_,scenePipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
   vkCmdDispatch_(command_,region.groupsX,region.groupsY,1);++sceneDispatches;
   VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};ready.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;ready.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&ready,0,nullptr,0,nullptr);
  };
  uint32_t first=0;for(uint32_t n=0;n<frame.draws.size();++n)if(scenesources::active(bounds[n])&&frame.draws[n].displace){if(n>first||!sceneDispatches)dispatchScene(first,n,false,false);dispatchScene(n,n+1,true,false);first=n+1;}dispatchScene(first,uint32_t(frame.draws.size()),false,true);
  for(auto d:effectDispatches){d.params[7]=uint32_t(pixels*3);d.params[12]=params.zaOffset;d.params[13]=frame.nativeScene;
   VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};ready.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;ready.dstAccessMask=d.snapshot?VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT:VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,d.snapshot?VK_PIPELINE_STAGE_TRANSFER_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&ready,0,nullptr,0,nullptr);
   if(d.snapshot){std::vector<VkBufferCopy>spans;for(const auto&copy:gpueffects::snapshotCopies(d))spans.push_back({copy.source,copy.destination+outputBytes*2,copy.bytes});if(!spans.empty())vkCmdCopyBuffer_(command_,output_.buffer,output_.buffer,uint32_t(spans.size()),spans.data());VkMemoryBarrier snapshot{VK_STRUCTURE_TYPE_MEMORY_BARRIER};snapshot.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;snapshot.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&snapshot,0,nullptr,0,nullptr);}
   vkCmdBindPipeline_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,effectsPipeline_);vkCmdBindDescriptorSets_(command_,VK_PIPELINE_BIND_POINT_COMPUTE,scenePipelineLayout_,0,1,&sceneDescriptors_,0,nullptr);vkCmdPushConstants_(command_,scenePipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(d.params),d.params.data());vkCmdDispatch_(command_,(d.params[10]-d.params[8]+7)/8,(d.params[11]-d.params[9]+7)/8,1);
  }
  VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};after.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;after.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&after,0,nullptr,0,nullptr);if(direct)direct_.record(command_,output_.buffer);else{VkBufferCopy copy{0,0,totalOutputBytes};vkCmdCopyBuffer_(command_,output_.buffer,readback_.buffer,1,&copy);}if(maskBytes){VkMemoryBarrier maskCopy{VK_STRUCTURE_TYPE_MEMORY_BARRIER};maskCopy.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;maskCopy.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&maskCopy,0,nullptr,0,nullptr);VkBufferCopy mask{VkDeviceSize(materialPlan.offsets[fog])*4,totalOutputBytes,maskBytes};vkCmdCopyBuffer_(command_,materials_.buffer,readback_.buffer,1,&mask);}VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;vkCmdPipelineBarrier_(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
  faultStage_=6;if(vkEndCommandBuffer_(command_)!=VK_SUCCESS)return fatal("GPU scene completion failed");VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&command_;if(direct)direct_.submission(submit);if(vkQueueSubmit_(queue_,1,&submit,fence_)!=VK_SUCCESS)return fatal("GPU scene submission failed");inFlight_=true;faultStage_=7;
  // Explicit software-only validation uses the same 60s ceiling as AreaResolve.
  // Physical devices keep the established 100ms timeout and quarantine policy.
  const uint64_t waitBudget=AllowSoftware&&diagnostics_.softwareDevice?60000000000ull:100000000ull;const auto waitStarted=std::chrono::steady_clock::now();diagnostics_.prepareMilliseconds=std::chrono::duration<double,std::milli>(waitStarted-started).count();const auto waited=vkWaitForFences_(device_,1,&fence_,VK_TRUE,waitBudget);diagnostics_.waitMilliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-waitStarted).count();if(waited!=VK_SUCCESS){quarantined().store(true,std::memory_order_relaxed);return fatal("GPU scene timed out/lost; CPU fallback");}inFlight_=false;
  const auto copyStarted=std::chrono::steady_clock::now();
  if(direct){out.clear();*gpuOut=direct_.completed();}
  else{
  if(!readback_.coherent){VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};range.memory=readback_.memory;range.size=VK_WHOLE_SIZE;if(vkInvalidateMappedMemoryRanges_(device_,1,&range)!=VK_SUCCESS)return fatal("GPU scene readback invalidation failed");}
  out.resize(size_t(pixels));std::memcpy(out.data(),readback_.mapped,size_t(outputBytes));if(maskOut){if(frame.maskPlan){maskOut->resize(size_t(pixels));std::memcpy(maskOut->data(),static_cast<char*>(readback_.mapped)+totalOutputBytes,size_t(pixels));}else if(frame.fogAlpha)*maskOut=*frame.fogAlpha;else maskOut->clear();}if(collectGuides){
   auto guides=std::make_shared<gpumotion::Guides>();guides->width=w;guides->height=h;guides->resetHistory=guidePlan.reset;guides->sequence=motionHistory_.nextSequence();
   guides->motion.resize(size_t(pixels)*2);guides->depth.resize(size_t(pixels));guides->confidence.resize(size_t(pixels));
   const auto*packed=reinterpret_cast<const uint32_t*>(static_cast<const char*>(readback_.mapped)+outputBytes*4);
   for(size_t n=0;n<size_t(pixels);++n){uint32_t z=packed[n*3+2],m0=packed[n*3],m1=packed[n*3+1],depthBits=z&0x7fffffffu;
    std::memcpy(&guides->motion[n*2],&m0,4);std::memcpy(&guides->motion[n*2+1],&m1,4);std::memcpy(&guides->depth[n],&depthBits,4);guides->confidence[n]=(z&0x80000000u)?0.f:1.f;
   }motionHistory_.commit(frame);guides_=std::move(guides);
  }
  }
  diagnostics_.readbackMilliseconds=direct?0:std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-copyStarted).count();
  colorResident_.swap(colorPlan.retained);materialResident_.swap(materialPlan.retained);tiles_.clear();voxels_.commit();xbrz_.commit();if(maskDirty)shroud_.commit();++diagnostics_.frames;diagnostics_.uploads=colorCopies.size()+materialCopies.size()+xbrz_.uploads()+(frame.maskPlan?shroud_.uploads():0);diagnostics_.uploadedBytes=colorPlan.bytes+materialPlan.bytes+voxels_.stats().uploadedBytes+xbrz_.uploadedBytes()+(frame.maskPlan?shroud_.uploadedBytes():0);diagnostics_.dispatches=baseDispatches.size()+sceneDispatches+effectDispatches.size()+voxels_.stats().dispatches+xbrz_.dispatches()+(maskDirty?shroud_.dispatches():0);diagnostics_.xbrzBuilds=xbrz_.builds();diagnostics_.voxelRasters=voxels_.stats().jobs;diagnostics_.readbacks=direct?0:1;diagnostics_.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();diagnostics_.reason.clear();return true;
 }
};
}}

