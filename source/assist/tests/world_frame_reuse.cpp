// Production Client/Server/Snapshot plus the existing Win32 mapping model.
// No original broad test entry point runs. Allocation counts cover acquire only.
#include <cstddef>
#include <cstdlib>
#include <new>
namespace allocation {
thread_local bool enabled=false,failPage=false,failOwner=false;
thread_local size_t pages=0,pageBytes=0,large=0,small=0,smallBytes=0;
void reset(){pages=pageBytes=large=small=smallBytes=0;failPage=failOwner=false;}
}
extern "C" void*__real_malloc(size_t);
extern "C" void*__wrap_malloc(size_t bytes){
 if(allocation::enabled){++allocation::pages;allocation::pageBytes+=bytes;if(allocation::failPage){allocation::failPage=false;return nullptr;}}
 return __real_malloc(bytes);
}
void*operator new(size_t bytes){
 if(allocation::enabled){if(bytes>=131072)++allocation::large;else{++allocation::small;allocation::smallBytes+=bytes;}
  if(allocation::failOwner){allocation::failOwner=false;throw std::bad_alloc();}}
 if(auto*p=__real_malloc(bytes))return p;throw std::bad_alloc();
}
void operator delete(void*p)noexcept{std::free(p);}void operator delete(void*p,size_t)noexcept{std::free(p);}
#define WORLD_FRAME_PLATFORM_FIXTURE
#define WORLD_FRAME_FIXTURE_ONLY
#include "world_frame_core.cpp"
#include "../../external_reader/source/scene_lighting.h"
#include <thread>

namespace reuse {
using namespace fixture;
struct PaletteReader {worldframe::Token token;worldframe::Token worldFrameToken()const{return token;}bool worldFrameComplete()const{return bool(token);}};
struct PaletteRead {static constexpr bool SealedWorldReads=true;PaletteReader*reader;bool operator()(uint32_t p,void*out,size_t n)const{return reader->token->read(p,out,n);}};
void paletteIdentity(){
 Memory memory;const uint32_t convert=0x700000,data=0x710000;
 memory.put(0xA8B230,Scenario);memory.put(0xA8ED84,50);memory.put(convert,0x7E5358u);memory.put(convert+4,2);memory.put(convert+0x16C,1);memory.put(convert+0x170,data);
 auto pool=std::make_shared<worldframe::SnapshotPool>();PaletteReader reader;external::lighting::State first,second;
 auto capture=[&](worldframe::Snapshot&s,uint16_t word){std::array<uint16_t,256>words;words.fill(word);memory.put(data,words);s.reset(key());Read read{&memory};
  for(uint32_t at:{0x8A0DD0u,0xA8B230u,0xA8ED84u,convert,data})CHECK(s.prefetch(read,at&~4095u,4096));CHECK(s.seal());};
 auto source=worldframe::SnapshotPool::acquire(pool);auto*address=source.get();capture(*source,0x1234);reader.token=source;
 external::lighting::converterMetadata(PaletteRead{&reader},convert,first);CHECK(first.table&&first.table->front()==0x1234);
 reader.token.reset();source.reset();auto replacement=worldframe::SnapshotPool::acquire(pool);CHECK(replacement.get()==address);capture(*replacement,0x4321);reader.token=replacement;
 external::lighting::converterMetadata(PaletteRead{&reader},convert,second);CHECK(second.table&&second.table!=first.table&&second.table->front()==0x4321);
 std::puts("{\"case\":\"real_palette_cache_same_address_new_publication\",\"passed\":true}");
}
void weakIdentity(){
 auto pool=std::make_shared<worldframe::SnapshotPool>();std::weak_ptr<worldframe::SnapshotPool>poolWeak=pool;
 auto first=worldframe::SnapshotPool::acquire(pool);auto*address=first.get();fillPages(*first,2,1);
 std::weak_ptr<const worldframe::Snapshot>weak=first;first.reset();CHECK(weak.expired());
 auto next=worldframe::SnapshotPool::acquire(pool);CHECK(next.get()==address);fillPages(*next,2,2);
 CHECK(!weak.lock()&&next->key.serial==2);pool.reset();CHECK(!poolWeak.expired());
 next.reset();CHECK(poolWeak.expired()&&weak.expired()); // An old weak cannot pin idle pages through the deleter.
 std::puts("{\"case\":\"weak_identity_and_pool_lifetime\",\"passed\":true}");
}
void poolDropsNestedOwners(){
 using namespace worldframe;
 auto pool=std::make_shared<SnapshotPool>();bool reused=true;
 auto delta=SnapshotPool::acquire(pool,&reused);CHECK(!reused);fillPages(*delta,3,1);
 auto base=std::make_shared<Snapshot>();fillPages(*base,3,2);std::weak_ptr<const Snapshot> weak=base;
 delta->controlSource=base;base.reset();CHECK(!weak.expired());
 const auto capacity=delta->pages.capacity();auto*identity=delta.get();delta.reset();CHECK(weak.expired());
 auto next=SnapshotPool::acquire(pool,&reused);CHECK(reused&&next.get()==identity&&next->pages.capacity()==capacity&&next->pages.size()==0&&!next->controlSource&&!next->sealed());
 std::puts("{\"case\":\"idle_pool_releases_nested_publications_retains_page_storage\",\"passed\":true}");
}
void warmAcquires(){
 for(uint32_t count:{28u,512u,4096u}){
  currentPid=HostPid;fixture::clock+=10;auto client=worldframe::acquireClient(GamePid,10);CHECK(!client->acquire(7));
  currentPid=GamePid;worldframe::Server server;CHECK(server.wanted(HostPid,fixture::clock));worldframe::Snapshot source;worldframe::Token pinned;
  for(uint32_t serial=1;serial<=3;++serial){fillPages(source,count,serial);server.observe(source.key);server.publish(source);currentPid=HostPid;auto token=client->acquire(7);CHECK(token);if(serial==1)pinned=token;currentPid=GamePid;}
  const auto opens=dataOpens,maps=dataMaps,creates=dataCreates;size_t large=0,small=0,smallBytes=0,pages=0,same=0;
  std::vector<std::weak_ptr<const worldframe::Snapshot>>weak;
  for(uint32_t serial=4;serial<24;++serial){
   currentPid=GamePid;++fixture::clock;fillPages(source,count,serial);server.observe(source.key);server.publish(source);currentPid=HostPid;
   allocation::reset();allocation::enabled=true;auto token=client->acquire(7);allocation::enabled=false;
   CHECK(token&&token->key.serial==serial);large+=allocation::large;small+=allocation::small;smallBytes+=allocation::smallBytes;pages+=allocation::pages;
   for(const auto&old:weak)CHECK(old.expired());weak.push_back(token);
   allocation::reset();allocation::enabled=true;for(int n=0;n<100;++n)CHECK(client->acquire(7)==token);allocation::enabled=false;same+=allocation::large+allocation::small+allocation::pages;
  }
  uint32_t value=0;CHECK(pinned->read(0x10000000,&value,4)&&value==0x01010101u);CHECK(dataOpens==opens&&dataMaps==maps&&dataCreates==creates);
  CHECK(!large&&!pages&&small==20&&!same);
  std::printf("{\"case\":\"steady_client\",\"pages\":%u,\"new_publications\":20,\"snapshot_allocations\":%zu,\"page_allocations\":%zu,\"control_block_allocations\":%zu,\"control_block_bytes\":%zu,\"same_frame_acquires\":2000,\"same_frame_allocations\":%zu,\"retained_token_unchanged\":true}\n",count,large,pages,small,smallBytes,same);
 }
}
void saturatedAndRetired(){
 currentPid=HostPid;fixture::clock+=10;auto client=worldframe::acquireClient(GamePid,10);CHECK(!client->acquire(7));
 currentPid=GamePid;worldframe::Server server;CHECK(server.wanted(HostPid,fixture::clock));worldframe::Snapshot source;
 std::vector<worldframe::Token>held;
 for(uint32_t serial=1;serial<=9;++serial){
  currentPid=GamePid;fillPages(source,3,serial);server.observe(source.key);server.publish(source);currentPid=HostPid;
  auto token=client->acquire(7);CHECK(token&&token->key.serial==serial);held.push_back(token);
  for(size_t i=0;i<held.size();++i){uint32_t value=0;CHECK(held[i]->read(0x10000000,&value,4)&&value==uint32_t(i+1)*0x01010101u);}
 }
 std::weak_ptr<const worldframe::Snapshot>old=held[0];currentPid=GamePid;server.retire();currentPid=HostPid;CHECK(!client->acquire(7));
 held.erase(held.begin());CHECK(old.expired());
 // The old tokens return to their retired pool, never the fresh connection.
 auto replacement=worldframe::acquireClient(GamePid,11);CHECK(!replacement->acquire(7));currentPid=GamePid;CHECK(server.wanted(HostPid,fixture::clock));
 fillPages(source,3,10,11);server.observe(source.key);server.publish(source);currentPid=HostPid;auto next=replacement->acquire(7);CHECK(next&&next->key.connectionLow==11);
 CHECK(!replacement->accepts(held.back()));held.clear();uint32_t value=0;CHECK(next->read(0x10000000,&value,4)&&value==0x0A0A0A0Au);
 std::puts("{\"case\":\"nine_pinned_publications_and_retirement\",\"passed\":true}");
}
void failures(){
 currentPid=HostPid;fixture::clock+=10;auto client=worldframe::acquireClient(GamePid,10);CHECK(!client->acquire(7));currentPid=GamePid;
 worldframe::Server server;CHECK(server.wanted(HostPid,fixture::clock));worldframe::Snapshot source;
 fillPages(source,1,1);server.observe(source.key);server.publish(source);currentPid=HostPid;auto first=client->acquire(7);CHECK(first);
 currentPid=GamePid;fillPages(source,513,2);server.observe(source.key);server.publish(source);currentPid=HostPid;
 allocation::reset();allocation::enabled=true;allocation::failPage=true;auto failed=client->acquire(7);allocation::enabled=false;CHECK(!failed&&allocation::pages==1);
 uint32_t value=0;CHECK(first->read(0x10000000,&value,4)&&value==0x01010101u);
 auto grown=client->acquire(7);CHECK(grown&&grown->pages.size()==513&&grown->key.serial==2);
 currentPid=GamePid;fillPages(source,2,3);server.observe(source.key);server.publish(source);currentPid=HostPid;
 auto*c=channel();auto mapped=payload(c->slots[c->active],unsigned(c->active));auto*wire=reinterpret_cast<worldframe::Page*>(mapped->bytes.data()+sizeof(worldframe::DataHeader));
 const uint32_t second=wire[1].address;wire[1].address=wire[0].address;CHECK(!client->acquire(7));wire[1].address=second;
 auto recovered=client->acquire(7);CHECK(recovered&&recovered->key.serial==3&&recovered->pages.size()==2);
 currentPid=GamePid;fillPages(source,2,4);server.observe(source.key);server.publish(source);currentPid=HostPid;
 auto*idle=grown.get();grown.reset(); // Reuse storage, so the injected new failure must be the control block.
 allocation::reset();allocation::enabled=true;allocation::failOwner=true;bool threw=false;try{client->acquire(7);}catch(const std::bad_alloc&){threw=true;}allocation::enabled=false;CHECK(threw);
 CHECK(allocation::large==0&&allocation::small==1&&allocation::pages==0);
 auto afterOwnerFailure=client->acquire(7);CHECK(afterOwnerFailure&&afterOwnerFailure.get()==idle&&afterOwnerFailure->key.serial==4);
 CHECK(recovered->read(0x10000000,&value,4)&&value==0x03030303u);
 std::puts("{\"case\":\"growth_duplicate_page_and_control_block_failure_recovery\",\"passed\":true}");
}
void displayBaseMembership(){
 using namespace worldframe;
 currentPid=HostPid;fixture::clock+=10;auto client=acquireClient(GamePid,10);CHECK(!client->acquire(7));client->subscribe(1,Resources);
 currentPid=GamePid;Server control;Server display(Server::Role::DisplayPublicationOnly);
 CHECK(control.wanted(HostPid,fixture::clock)&&display.wanted(HostPid,fixture::clock));
 Snapshot source;auto k=key(100);k.tick=fixture::clock;k.serial=1;k.generationLow=777;k.connectionLow=10;
 k.demand=DisplayGraphKeyBit|ObservationOnlyKeyBit|Base|Resources;
 std::array<Page,3> initial{};
 for(unsigned i=0;i<3;++i){initial[i].address=0x10000000+i*PageSize;initial[i].full=1;initial[i].bytes.fill(uint8_t(i+1));}
 CHECK(source.import(k,{},initial.data(),initial.size()));control.observe(k);CHECK(display.publish(source));
 currentPid=HostPid;auto first=client->acquireDisplay(7,Resources);CHECK(first&&first->pageCount()==3&&first->pages.size()==0);
 DisplayImportStats prior{};CHECK(client->tryDisplayImportStats(false,prior));
 CHECK(prior.bytes==3*sizeof(Page)+sizeof(SharedPageMask));
 currentPid=GamePid;++k.serial;++k.frame;k.tick=++fixture::clock;
 auto changed=initial;changed[1].bytes.fill(8);changed[2].address+=PageSize;changed[2].bytes.fill(9);
 CHECK(source.import(k,{},changed.data(),changed.size()));control.observe(k);CHECK(display.publish(source));
 currentPid=HostPid;auto next=client->acquireDisplay(7,Resources);CHECK(next&&next->pageCount()==3&&next->pages.size()==2);
 uint8_t value=0;CHECK(next->read(initial[0].address,&value,1)&&value==1);
 CHECK(next->read(initial[1].address,&value,1)&&value==8);
 CHECK(!next->read(initial[2].address,&value,1));
 CHECK(next->read(changed[2].address,&value,1)&&value==9);
 CHECK(first->read(initial[1].address,&value,1)&&value==2);
 CHECK(first->read(initial[2].address,&value,1)&&value==3);
 DisplayImportStats after{};CHECK(client->tryDisplayImportStats(false,after));
 CHECK(after.bytes-prior.bytes==2*sizeof(Page)+sizeof(SharedPageMask));
 CHECK(client->acquireDisplay(7,Resources)==next);
 currentPid=GamePid;++k.serial;++k.frame;k.tick=++fixture::clock;
 CHECK(source.import(k,{},initial.data(),initial.size()));control.observe(k);CHECK(display.publish(source));
 currentPid=HostPid;auto restored=client->acquireDisplay(7,Resources);CHECK(restored&&restored->pages.size()==0&&restored->pageCount()==3);
 CHECK(restored->read(initial[2].address,&value,1)&&value==3);
 CHECK(!restored->read(changed[2].address,&value,1));
 // Persistent delta pages earn a new base by copy-cost amortization. The
 // original base remains readable through older Host tokens and slots.
 const auto originalBase=channel()->displaySlots[channel()->displayActive].baseData;
 // Two transient pages alternate changes so every adjacent observation
 // shares one delta, but neither delta ever becomes persistently static.
 auto transient=changed;
 for(unsigned repeat=0;repeat<80;++repeat){
  currentPid=GamePid;++k.serial;++k.frame;k.tick=++fixture::clock;
  transient[1+repeat%2].bytes.fill(uint8_t(32+repeat));
  CHECK(source.import(k,{},transient.data(),transient.size()));control.observe(k);CHECK(display.publish(source));
  currentPid=HostPid;auto updated=client->acquireDisplay(7,Resources);
  CHECK(updated&&updated->pageCount()==3&&updated->pages.size()+updated->dynamicSharedCount()==2);
  for(const auto&page:transient){CHECK(updated->read(page.address,&value,1)&&value==page.bytes[0]);}
  CHECK(!updated->read(initial[2].address,&value,1));
  CHECK(sameData(originalBase,channel()->displaySlots[channel()->displayActive].baseData));
 }
 for(unsigned repeat=0;repeat<33;++repeat){
  currentPid=GamePid;++k.serial;++k.frame;k.tick=++fixture::clock;
  CHECK(source.import(k,{},changed.data(),changed.size()));control.observe(k);CHECK(display.publish(source));
  currentPid=HostPid;auto updated=client->acquireDisplay(7,Resources);CHECK(updated&&updated->pageCount()==3);
  CHECK(updated->read(changed[2].address,&value,1)&&value==9);
  CHECK(!updated->read(initial[2].address,&value,1));
  CHECK(updated->pages.size()+updated->dynamicSharedCount()==(repeat==32?0:2));
 }
 CHECK(!sameData(originalBase,channel()->displaySlots[channel()->displayActive].baseData));
 CHECK(restored->read(initial[2].address,&value,1)&&value==3);
 DisplayImportStats measured{};CHECK(client->tryDisplayImportStats(false,measured));
 const uint64_t shared=measured.dynamicSharedPages-after.dynamicSharedPages,saved=measured.dynamicSavedBytes-after.dynamicSavedBytes;
 CHECK(shared>0&&saved==shared*sizeof(Page));
 std::printf("{\"case\":\"dynamic-anchor-reuse\",\"shared_pages\":%llu,\"saved_bytes\":%llu,\"passed\":true}\n",
  (unsigned long long)shared,(unsigned long long)saved);

 currentPid=GamePid;display.disconnect();control.disconnect();currentPid=HostPid;
 CHECK(first->read(initial[2].address,&value,1)&&value==3);
 std::puts("{\"case\":\"display_static_base_exact_membership_and_old_tokens\",\"passed\":true}");
}
void artworkShardReplacement(){
 using namespace worldframe;
 using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=777;k.connectionLow=10;
 constexpr uint32_t raw=0x20000000,shape=0x30000000;
 std::vector<uint8_t> shp(33);
 shp[2]=1;shp[4]=1;shp[6]=1;shp[12]=1;shp[14]=1;shp[28]=32;shp[32]=17;
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=raw&&uint64_t(at)+n<=uint64_t(raw)+ShardCapacity){std::memset(out,0x5a,n);return true;}
  if(at>=shape&&uint64_t(at)+n<=uint64_t(shape)+shp.size()){std::memcpy(out,shp.data()+at-shape,n);return true;}
  return false;
 };
 Writer writer;CHECK(writer.bind(k));
 CHECK(writer.capture(read,raw,ShardCapacity));
 writer.setCaptureRoot({Shape,shape,0});CHECK(captureShape(read,writer,shape));writer.setCaptureRoot({KindCount,0,0});
 const auto oldRevision=writer.revision();
 auto stableMapping=mappings[shardName(k,oldRevision,0)].lock();
 auto oldShapeMapping=mappings[shardName(k,oldRevision,1)].lock();
 CHECK(stableMapping&&oldShapeMapping&&stableMapping!=oldShapeMapping);
 currentPid=HostPid;Reader old;CHECK(old.pin(k));uint8_t value=0;
 const auto inventory=old.inventoryRevision();CHECK(inventory==oldRevision);
 CHECK(old.readPinned(k,shape+32,&value,1)&&value==17);
 currentPid=GamePid;
 unsigned auditReads=0;auto auditRead=[&](uint32_t at,void*out,size_t n){++auditReads;return read(at,out,n);};
 CHECK(writer.validateScheduled(auditRead,[]{return true;},fixture::clock));CHECK(auditReads>0);
 auditReads=0;shp[32]=29;
 CHECK(writer.validateScheduled(auditRead,[]{return true;},fixture::clock));CHECK(auditReads==0);
 fixture::clock+=5000;
 CHECK(!writer.validateScheduled(auditRead,[]{return true;},fixture::clock));CHECK(auditReads>0);
 CHECK(writer.repairLeaf(read));const auto newRevision=writer.revision();CHECK(newRevision!=oldRevision);
 CHECK(writer.entries()==2&&writer.bytes()==ShardCapacity+shp.size());
 CHECK(!mappings[shardName(k,newRevision,0)].lock()); // no unrelated copy
 CHECK(mappings[shardName(k,newRevision,1)].lock()!=oldShapeMapping);
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()==inventory);
 CHECK(next.readPinned(k,raw,&value,1)&&value==0x5a);
 CHECK(next.readPinned(k,shape+32,&value,1)&&value==29);
 CHECK(old.readPinned(k,shape+32,&value,1)&&value==17);
 CHECK(old.pin(k)&&old.readPinned(k,shape+32,&value,1)&&value==29);CHECK(old.inventoryRevision()==inventory);
 CHECK(mappings[shardName(k,oldRevision,0)].lock()==stableMapping);
 currentPid=GamePid;shp.resize(34);shp[12]=2;shp[33]=41;
 // Resume the audit to its end, then start the next exact sweep.
 CHECK(writer.validateUntil(read,[]{return true;}));
 CHECK(!writer.validateUntil(read,[]{return true;}));
 CHECK(writer.repairLeaf(read));CHECK(writer.entries()==2);CHECK(writer.bytes()==ShardCapacity+34);
 currentPid=HostPid;Reader grown;CHECK(grown.pin(k));CHECK(grown.inventoryRevision()==inventory);
 CHECK(grown.readPinned(k,shape+33,&value,1)&&value==41);
 CHECK(!next.readPinned(k,shape+33,&value,1));
 currentPid=GamePid;shp[12]=1;shp.resize(33);
 CHECK(writer.validateUntil(read,[]{return true;}));
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));CHECK(writer.bytes()==ShardCapacity+33);
 currentPid=HostPid;CHECK(grown.pin(k));CHECK(!grown.readPinned(k,shape+33,&value,1));
 CHECK(grown.inventoryRevision()==inventory);
 CHECK(grown.readPinned(k,raw,&value,1)&&value==0x5a);
 std::puts("{\"case\":\"artwork_shard_replacement_keeps_unrelated_mapping_and_pinned_old_bytes\",\"passed\":true}");
}
void artworkStructuredLeafRepair(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=888;k.connectionLow=10;
 constexpr uint32_t tile=0x21000000,frame=0x22000000,vxl=0x23000000,hva=0x24000000,sections=0x25000000,body=0x26000000,transforms=0x27000000;
 std::map<uint32_t,std::vector<uint8_t>> blocks;
 blocks[tile].resize(20);blocks[frame].resize(952);blocks[vxl].resize(28);blocks[hva].resize(16);blocks[sections].resize(164);blocks[body].resize(64);blocks[transforms].resize(48);
 const auto put=[&](uint32_t p,unsigned off,uint32_t v){std::memcpy(blocks[p].data()+off,&v,4);};
 put(tile,0,1);put(tile,4,1);put(tile,8,60);put(tile,12,30);put(tile,16,frame);
 put(vxl,4,1);put(vxl,8,1);put(vxl,12,64);put(vxl,20,sections);put(vxl,24,body);
 put(hva,4,1);put(hva,8,1);put(hva,12,transforms);
 auto read=[&](uint32_t at,void*out,size_t n){
  auto it=blocks.upper_bound(at);if(it==blocks.begin())return false;--it;
  if(uint64_t(at)+n>uint64_t(it->first)+it->second.size())return false;
  std::memcpy(out,it->second.data()+at-it->first,n);return true;
 };
 Writer writer;CHECK(writer.bind(k));writer.setCaptureRoot({Tile,tile,0});CHECK(captureTile(read,writer,tile,0));
 writer.setCaptureRoot({Voxel,vxl,hva});CHECK(captureVoxel(read,writer,vxl,hva));writer.setCaptureRoot({KindCount,0,0});
 const auto inventory=writer.revision();currentPid=HostPid;Reader old;CHECK(old.pin(k));
 currentPid=GamePid;blocks[frame][60]=11;
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;Reader next;CHECK(next.pin(k));uint8_t value=0;CHECK(next.inventoryRevision()==inventory);
 CHECK(next.readPinned(k,frame+60,&value,1)&&value==11);CHECK(old.readPinned(k,frame+60,&value,1)&&value==0);
 currentPid=GamePid;blocks[body][5]=19;
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;CHECK(next.pin(k));CHECK(next.readPinned(k,body+5,&value,1)&&value==19);
 currentPid=GamePid;blocks[transforms][4]=23;
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;CHECK(next.pin(k));CHECK(next.readPinned(k,transforms+4,&value,1)&&value==23);
 CHECK(next.inventoryRevision()==inventory);
 currentPid=GamePid;CHECK(writer.validateUntil(read,[]{return true;}));
 const auto beforeBatch=writer.revision();
 blocks[body][5]=37;blocks[transforms][4]=42;
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 CHECK(writer.revision()==beforeBatch+1);
 currentPid=HostPid;Reader batch;CHECK(batch.pin(k));
 CHECK(batch.readPinned(k,body+5,&value,1)&&value==37);
 CHECK(batch.readPinned(k,transforms+4,&value,1)&&value==42);
 CHECK(next.readPinned(k,body+5,&value,1)&&value==19);
 CHECK(next.readPinned(k,transforms+4,&value,1)&&value==23);
 currentPid=GamePid;CHECK(writer.validateUntil(read,[]{return true;}));
 // Both a leaf and its parent changed; a local update is not sufficient.
 blocks[frame][60]=31;put(tile,16,frame+4);
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));
 std::puts("{\"case\":\"tmp_vxl_hva_leaf_repair_and_structural_rejection\",\"passed\":true}");
}
void artworkIniValueRepair(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=889;k.connectionLow=10;
 constexpr uint32_t table=0x31000000,entry=0x32000000,name=0x33000000,value=0x34000000;
 std::map<uint32_t,std::vector<uint8_t>> blocks;
 blocks[table].resize(8);blocks[entry].resize(20);blocks[name]={'K',0};blocks[value]={'1',0};
 const auto put=[&](uint32_t p,unsigned off,uint32_t v){std::memcpy(blocks[p].data()+off,&v,4);};
 put(table,4,entry);put(entry,12,name);put(entry,16,value);
 auto read=[&](uint32_t at,void*out,size_t n){
  auto it=blocks.upper_bound(at);if(it==blocks.begin())return false;--it;
  if(uint64_t(at)+n>uint64_t(it->first)+it->second.size())return false;
  std::memcpy(out,it->second.data()+at-it->first,n);return true;
 };
 Writer writer;CHECK(writer.bind(k));CHECK(writer.capture(read,table,8));
 const Root root{IniEntries,table,1};writer.setCaptureRoot(root);CHECK(metadata(read,writer,root,[](Root){}));writer.setCaptureRoot({KindCount,0,0});
 currentPid=HostPid;Reader old;CHECK(old.pin(k));const auto inventory=old.inventoryRevision();
 currentPid=GamePid;blocks[value]={'2','3',0};
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));CHECK(writer.entries()==4);
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()!=inventory);
 std::string text;CHECK(next.stringPinned(k,value,128,text)&&text=="23");CHECK(old.stringPinned(k,value,128,text)&&text=="1");
 currentPid=GamePid;CHECK(writer.validateUntil(read,[]{return true;}));
 // Parent pointer replacement must not be accepted as a mere value change.
 put(entry,16,value+1);blocks[value][0]='4';
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));
 std::puts("{\"case\":\"ini_value_local_repair_and_metadata_invalidation\",\"passed\":true}");
}
void artworkReuseHoles(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=890;k.connectionLow=10;
 constexpr uint32_t a=0x35000000,b=0x36000000;
 std::map<uint32_t,std::vector<uint8_t>> blocks;
 const auto shape=[&](uint32_t p,unsigned width,uint8_t pixel){
  auto&v=blocks[p];v.assign(32+width,0);v[2]=uint8_t(width);v[4]=1;v[6]=1;v[12]=uint8_t(width);v[14]=1;v[28]=32;
  std::fill(v.begin()+32,v.end(),pixel);
 };
 shape(a,32,11);shape(b,1,22);
 auto read=[&](uint32_t at,void*out,size_t n){
  auto it=blocks.upper_bound(at);if(it==blocks.begin())return false;--it;
  if(uint64_t(at)+n>uint64_t(it->first)+it->second.size())return false;
  std::memcpy(out,it->second.data()+at-it->first,n);return true;
 };
 Writer writer;CHECK(writer.bind(k));
 for(uint32_t p:{a,b}){writer.setCaptureRoot({Shape,p,0});CHECK(captureShape(read,writer,p));}
 writer.setCaptureRoot({KindCount,0,0});CHECK(writer.bytes()==97);
 currentPid=HostPid;Reader old;CHECK(old.pin(k));const auto inventory=old.inventoryRevision();
 currentPid=GamePid;shape(a,1,33);CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 CHECK(writer.bytes()==97); // internal hole, not a live append target
 shape(b,8,44);CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 CHECK(writer.bytes()==73); // second leaf moved into the hole, tail reclaimed
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()==inventory);
 uint8_t value=0;CHECK(next.readPinned(k,a+32,&value,1)&&value==33);
 CHECK(!next.readPinned(k,a+33,&value,1));
 CHECK(next.readPinned(k,b+39,&value,1)&&value==44);
 CHECK(old.readPinned(k,a+63,&value,1)&&value==11);CHECK(old.readPinned(k,b+32,&value,1)&&value==22);
 std::puts("{\"case\":\"artwork_reuses_internal_hole_without_overwriting_old_generation\",\"passed\":true}");
}
void artworkCompaction(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=891;k.connectionLow=10;
 constexpr uint32_t raw=0x37000000,other=0x38000000;
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=raw&&uint64_t(at)+n<=uint64_t(raw)+128){std::memset(out,0x61,n);return true;}
  if(at>=other&&uint64_t(at)+n<=uint64_t(other)+32){std::memset(out,0x72,n);return true;}
  return false;
 };
 Writer writer;CHECK(writer.bind(k));
 CHECK(writer.capture(read,raw+16,32));CHECK(writer.capture(read,other,32));
 currentPid=HostPid;Reader old;CHECK(old.pin(k));const auto inventory=old.inventoryRevision();
 currentPid=GamePid;CHECK(writer.capture(read,raw,128));CHECK(writer.entries()==3&&writer.bytes()==192);
 CHECK(writer.compact());CHECK(writer.entries()==2&&writer.bytes()==160);
 CHECK(!writer.compact());
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()==inventory);
 uint8_t value=0;CHECK(next.readPinned(k,raw,&value,1)&&value==0x61);
 CHECK(next.readPinned(k,other+31,&value,1)&&value==0x72);
 CHECK(old.readPinned(k,raw+16,&value,1)&&value==0x61);
 // Old append-only generations may have observed the larger extent too;
 // all of their already admitted bytes remain unchanged.
 CHECK(old.readPinned(k,other+31,&value,1)&&value==0x72);
 std::puts("{\"case\":\"artwork_compaction_preserves_selectable_extents_and_old_readers\",\"passed\":true}");
}
void artworkLocalWithdrawal(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=892;k.connectionLow=10;
 constexpr uint32_t shape=0x39000000,other=0x3a000000,wide=0x3b000000;
 std::vector<uint8_t> shp(33),text={'A',0,0,0};
 shp[2]=1;shp[4]=1;shp[6]=1;shp[12]=1;shp[14]=1;shp[28]=32;shp[32]=19;
 bool available=true;
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=other&&uint64_t(at)+n<=uint64_t(other)+32){std::memset(out,77,n);return true;}
  if(available&&at>=shape&&uint64_t(at)+n<=uint64_t(shape)+shp.size()){std::memcpy(out,shp.data()+at-shape,n);return true;}
  if(at>=wide&&uint64_t(at)+n<=uint64_t(wide)+text.size()){std::memcpy(out,text.data()+at-wide,n);return true;}
  return false;
 };
 Writer writer;CHECK(writer.bind(k));CHECK(writer.capture(read,other,32));
 Pending pending;const Root shpRoot{Shape,shape,0},wideRoot{WideName,wide,8192};
 pending.collect(k,{shpRoot,wideRoot});pending.workUntil(read,writer,[]{return fixture::clock;},[](const Report&){},[]{return true;});
 CHECK(!pending.pending()&&writer.entries()==3);
 currentPid=HostPid;Reader old;CHECK(old.pin(k));
 currentPid=GamePid;available=false;
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));
 Root retry{};CHECK(writer.invalidateStandalone(retry));CHECK(sameRoot(retry,shpRoot));pending.retryRoot(retry);
 CHECK(pending.pending()==1&&writer.entries()==2);
 currentPid=HostPid;Reader next;CHECK(next.pin(k));uint8_t value=0;
 CHECK(!next.readPinned(k,shape+32,&value,1));CHECK(next.readPinned(k,other,&value,1)&&value==77);
 CHECK(old.readPinned(k,shape+32,&value,1)&&value==19);
 currentPid=GamePid;available=true;shp[32]=42;
 pending.workUntil(read,writer,[]{return fixture::clock;},[](const Report&){},[]{return true;});
 CHECK(!pending.pending()&&writer.entries()==3);
 currentPid=HostPid;CHECK(next.pin(k));CHECK(next.readPinned(k,shape+32,&value,1)&&value==42);
 currentPid=GamePid;text={'B',0,'C',0,0,0};
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;CHECK(next.pin(k));uint8_t words[6]{};
 CHECK(next.readPinned(k,wide,words,6)&&words[0]=='B'&&words[2]=='C');
 CHECK(old.readPinned(k,wide,&value,1)&&value=='A');
 std::puts("{\"case\":\"artwork_local_withdrawal_retry_and_csf_resize\",\"passed\":true}");
}
void artworkIniDomainRestart(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=893;k.connectionLow=10;
 constexpr uint32_t ini=0x41000000,table=0x42000000,section=0x43000000,other=0x44000000,newTable=0x45000000;
 std::map<uint32_t,std::vector<uint8_t>> blocks;
 blocks[ini].resize(0x34);blocks[table].resize(8);blocks[newTable].resize(8);blocks[section].resize(0x38);blocks[other].assign(32,77);
 auto put=[&](uint32_t p,unsigned off,uint32_t v){std::memcpy(blocks[p].data()+off,&v,4);};
 put(ini,0,0x7E1AF4);put(ini,0x28,table);put(ini,0x2C,1);put(ini,0x30,1);put(table,4,section);
 // A zero-count section still publishes its header and name.
 constexpr uint32_t name=0x46000000;blocks[name]={'S',0};put(section,0xC,name);
 auto read=[&](uint32_t at,void*out,size_t n){
  auto it=blocks.upper_bound(at);if(it==blocks.begin())return false;--it;
  if(uint64_t(at)+n>uint64_t(it->first)+it->second.size())return false;
  std::memcpy(out,it->second.data()+at-it->first,n);return true;
 };
 Writer writer;CHECK(writer.bind(k));Pending pending;
 const Root iniRoot{IniRoot,ini,0},rawRoot{Raw,other,32};
 const std::vector<Root> roots{iniRoot,rawRoot};
 pending.collect(k,roots);
 for(int i=0;i<4&&pending.pending();++i)pending.workUntil(read,writer,[]{return fixture::clock;},[](const Report&){},[]{return true;});
 CHECK(!pending.pending()&&writer.contains(section,0x38)&&writer.contains(other,32));
 currentPid=HostPid;Reader old;CHECK(old.pin(k));auto inventory=old.inventoryRevision();
 currentPid=GamePid;put(ini,0x28,newTable);put(ini,0x2C,0);
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));CHECK(writer.invalidateIni());
 pending.restartIni(k,roots);CHECK(pending.pending()==1);
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()!=inventory);
 uint32_t ptr=0;uint8_t value=0;
 CHECK(!next.readPinned(k,ini,&ptr,4));CHECK(!next.readPinned(k,section,&ptr,4));
 CHECK(next.readPinned(k,other,&value,1)&&value==77);
 CHECK(old.readPinned(k,ini+0x28,&ptr,4)&&ptr==table);
 currentPid=GamePid;pending.workUntil(read,writer,[]{return fixture::clock;},[](const Report&){},[]{return true;});
 CHECK(!pending.pending());currentPid=HostPid;CHECK(next.pin(k));
 CHECK(next.readPinned(k,ini+0x28,&ptr,4)&&ptr==newTable);CHECK(!next.readPinned(k,section,&ptr,4));
 // A non-INI consumer of the same extent blocks domain withdrawal.
 currentPid=GamePid;CHECK(writer.capture(read,ini,4));put(ini,0x28,table);
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.invalidateIni());
 std::puts("{\"case\":\"ini_domain_restart_retains_unrelated_resources_and_rejects_shared_aliases\",\"passed\":true}");
}
void artworkMixIndexRepair(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=894;k.connectionLow=10;
 constexpr uint32_t node=0x47000000,child=0x48000000,name=0x49000000,table=0x4a000000;
 std::map<uint32_t,std::vector<uint8_t>> blocks;
 blocks[node].resize(36);blocks[table].resize(24);
 auto put=[&](uint32_t p,unsigned off,uint32_t v){std::memcpy(blocks[p].data()+off,&v,4);};
 put(node,4,child);put(node,12,name);put(node,20,2);put(node,32,table);put(table,0,10);
 auto read=[&](uint32_t at,void*out,size_t n){
  auto it=blocks.upper_bound(at);if(it==blocks.begin())return false;--it;
  if(uint64_t(at)+n>uint64_t(it->first)+it->second.size())return false;
  std::memcpy(out,it->second.data()+at-it->first,n);return true;
 };
 Writer writer;CHECK(writer.bind(k));Root root{ArchiveNode,node,0};
 writer.setCaptureRoot(root);CHECK(metadata(read,writer,root,[](Root){}));writer.setCaptureRoot({KindCount,0,0});
 currentPid=HostPid;Reader old;CHECK(old.pin(k));const auto inventory=old.inventoryRevision();
 currentPid=GamePid;put(table,0,20);
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.inventoryRevision()!=inventory);
 uint32_t v=0;CHECK(next.readPinned(k,table,&v,4)&&v==20);CHECK(old.readPinned(k,table,&v,4)&&v==10);
 currentPid=GamePid;CHECK(writer.validateUntil(read,[]{return true;}));put(node,32,table+4);
 CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));
 std::puts("{\"case\":\"mix_index_local_repair_and_loader_topology_rejection\",\"passed\":true}");
}
void artworkResourceVersions(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=895;k.connectionLow=10;
 constexpr uint32_t shape=0x4b000000,other=0x4c000000;
 std::vector<uint8_t> shp(33);shp[2]=1;shp[4]=1;shp[6]=1;shp[12]=1;shp[14]=1;shp[28]=32;shp[32]=17;
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=other&&uint64_t(at)+n<=uint64_t(other)+128){std::memset(out,77,n);return true;}
  if(at>=shape&&uint64_t(at)+n<=uint64_t(shape)+shp.size()){std::memcpy(out,shp.data()+at-shape,n);return true;}return false;
 };
 Writer writer;CHECK(writer.bind(k));CHECK(writer.capture(read,other+16,16));CHECK(writer.capture(read,other,128));
 writer.setCaptureRoot({Shape,shape,0});CHECK(captureShape(read,writer,shape));writer.setCaptureRoot({KindCount,0,0});
 currentPid=HostPid;Reader old;CHECK(old.pin(k));auto stable=old.extentVersion(k,other,128);auto changed=old.extentVersion(k,shape,33);CHECK(stable&&changed&&stable!=changed);
 currentPid=GamePid;shp[32]=33;CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));CHECK(writer.compact());
 currentPid=HostPid;Reader next;CHECK(next.pin(k));CHECK(next.extentVersion(k,other,128)==stable);
 CHECK(next.extentVersion(k,shape,33)&&next.extentVersion(k,shape,33)!=changed);CHECK(old.extentVersion(k,shape,33)==changed);
 CHECK(!next.extentVersion(k,shape+33,1));
 std::puts("{\"case\":\"resource_extent_versions_survive_compaction_and_change_only_on_replacement\",\"passed\":true}");
}
void artworkMetadataDomains(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=896;k.connectionLow=10;
 constexpr uint32_t mix=0x4d000000,csf=0x4e000000,other=0x4f000000;
 std::array<uint8_t,36> m{};std::array<uint8_t,16> c{};
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=mix&&uint64_t(at)+n<=uint64_t(mix)+m.size()){std::memcpy(out,m.data()+at-mix,n);return true;}
  if(at>=csf&&uint64_t(at)+n<=uint64_t(csf)+c.size()){std::memcpy(out,c.data()+at-csf,n);return true;}
  if(at>=other&&uint64_t(at)+n<=uint64_t(other)+16){std::memset(out,99,n);return true;}return false;
 };
 Writer writer;CHECK(writer.bind(k));
 writer.setCaptureRoot({ArchiveNode,mix,0});CHECK(writer.capture(read,mix,m.size()));
 writer.setCaptureRoot({Strings,csf,0});CHECK(writer.capture(read,csf,c.size()));
 writer.setCaptureRoot({KindCount,0,0});CHECK(writer.capture(read,other,16));
 currentPid=HostPid;Reader old;CHECK(old.pin(k));
 currentPid=GamePid;m[4]=1;CHECK(!writer.validateUntil(read,[]{return true;}));
 uint32_t domain=0;CHECK(writer.invalidateDomain(domain)&&domain==ArchiveDomain);CHECK(writer.entries()==2);
 currentPid=HostPid;Reader next;CHECK(next.pin(k));uint8_t value=0;CHECK(!next.readPinned(k,mix,&value,1));CHECK(next.readPinned(k,csf,&value,1));CHECK(next.readPinned(k,other,&value,1)&&value==99);
 currentPid=GamePid;c[0]=1;CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.invalidateDomain(domain)&&domain==StringsDomain);CHECK(writer.entries()==1);
 currentPid=HostPid;CHECK(next.pin(k));CHECK(!next.readPinned(k,csf,&value,1));CHECK(next.readPinned(k,other,&value,1)&&value==99);CHECK(old.readPinned(k,mix+4,&value,1)&&value==0);
 std::puts("{\"case\":\"mix_and_csf_domains_withdraw_independently\",\"passed\":true}");
}
void fixedRawLocalRepair(){
 using namespace worldframe;using namespace worldframe::artwork;
 currentPid=GamePid;auto k=key(100);k.generationLow=897;k.connectionLow=10;
 constexpr uint32_t raw=0x54000000,other=0x55000000;
 std::array<uint8_t,36> payload{};bool readable=true;
 auto read=[&](uint32_t at,void*out,size_t n){
  if(at>=raw&&uint64_t(at)+n<=uint64_t(raw)+payload.size()&&readable){std::memcpy(out,payload.data()+at-raw,n);return true;}
  if(at>=other&&uint64_t(at)+n<=uint64_t(other)+16){std::memset(out,77,n);return true;}return false;
 };
 Writer writer;CHECK(writer.bind(k));const Root root{Raw,raw,uint32_t(payload.size())};writer.setCaptureRoot(root);CHECK(metadata(read,writer,root,[](Root){}));writer.setCaptureRoot({KindCount,0,0});CHECK(writer.capture(read,other,16));
 currentPid=HostPid;Reader old;CHECK(old.pin(k));auto stable=old.extentVersion(k,other,16);auto prior=old.extentVersion(k,raw,36);CHECK(stable&&prior);
 currentPid=GamePid;payload[4]=99;CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(writer.repairLeaf(read));
 currentPid=HostPid;Reader next;CHECK(next.pin(k));uint8_t value=0;CHECK(next.readPinned(k,raw+4,&value,1)&&value==99);CHECK(old.readPinned(k,raw+4,&value,1)&&value==0);CHECK(next.extentVersion(k,other,16)==stable&&next.extentVersion(k,raw,36)!=prior);
 // Successful repair advances the validation cursor; finish that audit
 // before asserting the next audit observes a new change at the same root.
 currentPid=GamePid;CHECK(writer.validateUntil(read,[]{return true;}));readable=false;CHECK(!writer.validateUntil(read,[]{return true;}));CHECK(!writer.repairLeaf(read));Root retry{};CHECK(writer.invalidateStandalone(retry)&&sameRoot(retry,root));
 currentPid=HostPid;CHECK(next.pin(k));CHECK(!next.readPinned(k,raw,&value,1)&&next.readPinned(k,other,&value,1)&&value==77&&next.extentVersion(k,other,16)==stable);
 currentPid=GamePid;readable=true;writer.setCaptureRoot(retry);CHECK(metadata(read,writer,retry,[](Root){}));writer.setCaptureRoot({KindCount,0,0});
 currentPid=HostPid;CHECK(next.pin(k));CHECK(next.readPinned(k,raw+4,&value,1)&&value==99);
 std::puts("{\"case\":\"fixed_raw_repair_withdraw_retry\",\"passed\":true}");
}
void fontBindingsStayDynamic(){
 using namespace worldframe::artwork;
 uint32_t fields[9]={16,2,12,16,4,25,0x51000000,0x52000000,0};std::vector<Root> roots;
 auto add=[&](Root r){roots.push_back(r);};
 CHECK(fontPayloads(fields,add));CHECK(roots.size()==2&&sameRoot(roots[0],{Raw,fields[6],131072})&&sameRoot(roots[1],{Raw,fields[7],100}));
 roots.clear();fields[8]=99;CHECK(fontPayloads(fields,add));CHECK(roots.size()==2&&sameRoot(roots[1],{Raw,fields[7],100}));
 roots.clear();fields[7]=0x53000000;CHECK(fontPayloads(fields,add));CHECK(roots.size()==2&&sameRoot(roots[1],{Raw,0x53000000,100}));
 roots.clear();fields[7]=0;CHECK(!fontPayloads(fields,add)&&roots.empty());
 std::puts("{\"case\":\"font_bindings_stay_dynamic\",\"passed\":true}");
}
void artworkRootReuse(){
 using namespace worldframe::artwork;
 RootSet roots;
 for(uint32_t i=0;i<20000;++i)CHECK(roots.insert({Tile,0x10000+i*4,i%64}).second);
 for(uint32_t i=0;i<20000;++i)CHECK(!roots.insert({Tile,0x10000+i*4,i%64}).second);
 CHECK(roots.size()==20000);roots.clear();CHECK(!roots.size());
 for(uint32_t i=0;i<20000;++i){
  CHECK(!roots.count({Tile,0x10000+i*4,i%64}));
  CHECK(roots.insert({Tile,0x10000+i*4,i%64}).second);
 }
 CHECK(roots.insert({Shape,0x10000,0}).second);
 CHECK(roots.insert({Tile,0x10000,1}).second);
 std::puts("{\"case\":\"artwork_root_membership_reuse\",\"passed\":true}");
}
void concurrentReturns(){
 auto pool=std::make_shared<worldframe::SnapshotPool>();std::atomic<unsigned>done{0},failures{0};
 auto worker=[pool,&done,&failures](unsigned offset){
  for(unsigned n=1;n<=300;++n){auto token=worldframe::SnapshotPool::acquire(pool);worldframe::Page page;page.address=0x10000;page.full=1;page.bytes.fill(uint8_t(n+offset));worldframe::Key k;k.serial=n+offset;
   if(!token->import(k,{},&page,1)){++failures;continue;}std::weak_ptr<const worldframe::Snapshot>weak=token;auto retained=weak.lock();token.reset();
   uint8_t value=0;if(!retained||!retained->read(0x10000,&value,1)||value!=uint8_t(n+offset))++failures;retained.reset();if(!weak.expired())++failures;
  }++done;
 };
 std::thread a(worker,0),b(worker,300),c(worker,600),d(worker,900);a.join();b.join();c.join();d.join();CHECK(done==4&&!failures);
 std::puts("{\"case\":\"concurrent_acquire_last_release\",\"publications\":1200,\"passed\":true}");
}
}
int main(){reuse::paletteIdentity();reuse::weakIdentity();reuse::poolDropsNestedOwners();reuse::warmAcquires();reuse::saturatedAndRetired();reuse::failures();reuse::displayBaseMembership();reuse::artworkShardReplacement();reuse::artworkStructuredLeafRepair();reuse::artworkIniValueRepair();reuse::artworkReuseHoles();reuse::artworkCompaction();reuse::artworkLocalWithdrawal();reuse::artworkIniDomainRestart();reuse::artworkMixIndexRepair();reuse::artworkResourceVersions();reuse::artworkMetadataDomains();reuse::fixedRawLocalRepair();reuse::fontBindingsStayDynamic();reuse::artworkRootReuse();reuse::concurrentReturns();fixture::mappingInterleavings();
 std::printf("{\"case\":\"seqlock_interleavings\",\"passed\":true,\"checks\":%zu}\n",fixture::checks);
}
