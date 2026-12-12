#include "../source/object_index.h"
#include <cassert>
#include <cstdio>
#include <memory>
static void directoryTests(){
 auto d=std::make_unique<assist::NativeRosterDirectory>();uint32_t raw[]={0x10000,0,0x30000};int reads=0;
 auto read=[&](uint32_t at,void*out,size_t n){++reads;if(at!=0x90000||n!=sizeof raw)return false;std::memcpy(out,raw,n);return true;};
 assert(d->begin(1,2,3,0x90000,3,raw));d->identity(0,10);d->identity(2,30);
 assert(!d->observe(1,2,3,0x90000,3,read)&&reads==0);d->publish();
 auto view=d->observe(1,2,3,0x90000,3,read);assert(view&&view.count==3&&view.ids[0]==10&&view.ids[1]==0&&view.ids[2]==30);
 assert(!d->observe(2,2,3,0x90000,3,read)&&!d->observe(1,3,3,0x90000,3,read)&&!d->observe(1,2,4,0x90000,3,read));
 d->invalidateObservation();raw[2]=0x40000;
 assert(!d->observe(1,2,3,0x90000,3,read)); // same-count replacement
 raw[2]=0x30000;assert(!d->observe(1,2,3,0x90000,3,read));
 assert(d->begin(1,2,3,0x90000,3,raw));d->identity(0,10);d->identity(2,30);d->publish();
 view=d->observe(1,2,3,0x90000,3,read);assert(view);
 int probes=0;auto kind=[&](uint32_t p){++probes;return p==0x10000?2:1;};
 auto ground=d->select(view,assist::NativeRosterGroup::Ground,kind);
 assert(ground&&ground.count==2&&ground.ordinal(0)==0&&ground.ordinal(1)==2&&probes==2);
 auto vehicles=d->select(view,assist::NativeRosterGroup::Vehicle,kind);
 assert(vehicles&&vehicles.count==1&&vehicles.ordinal(0)==0&&probes==2);
 auto air=d->select(view,assist::NativeRosterGroup::Aircraft,kind);assert(air&&air.count==0&&probes==2);
 // Presentation-only scalar writes keep the same complete world facts.
 const auto epoch=d->observationEpoch();const int verifiedReads=reads;
 for(int n=0;n<1000;++n){d->invalidateWrite(0x886F90,4);d->invalidateWrite(0x884B8E,1);}
 assert(d->observationEpoch()==epoch&&d->select(view,assist::NativeRosterGroup::Vehicle,kind)&&reads==verifiedReads&&probes==2);
 // A proven mutable-only change retires old views but preserves verified
 // membership and class buckets. Unknown writes still take the full path.
 d->invalidateMutableFacts();
 assert(!d->select(view,assist::NativeRosterGroup::Vehicle,kind));
 auto facts=d->observe(1,2,3,0x90000,3,read);
 assert(facts&&facts.epoch!=epoch&&reads==verifiedReads&&d->select(facts,assist::NativeRosterGroup::Vehicle,kind)&&probes==2);
 d->invalidateWrite(0x886F90,8);
 assert(!d->select(facts,assist::NativeRosterGroup::Vehicle,kind));
 // A burst of opaque native calls without cache acquisition retires only
 // once. A new epoch-keyed cache acquisition re-arms retirement.
 const uint32_t retired=facts.epoch+1;
 for(int n=0;n<1000;++n)d->invalidateObservation();
 assert(d->observationEpoch()==retired);
 d->invalidateObservation();assert(d->observationEpoch()==retired+1);
 assert(!d->select(view,assist::NativeRosterGroup::Vehicle,kind));
 const auto next=d->observe(1,2,3,0x90000,3,read);
 auto changed=d->select(next,assist::NativeRosterGroup::Vehicle,[&](uint32_t p){++probes;return p==0x30000?2:1;});
 assert(changed&&changed.count==1&&changed.ordinal(0)==2&&probes==4);
 d->invalidateObservation();
 assert(!d->observe(1,2,3,0x90000,3,[](uint32_t,void*,size_t){return false;}));
 assert(d->begin(3,2,0,0,0,nullptr));d->publish();assert(d->observe(3,2,0,0,0,read));
}
static void entryPlanningTests(){
 auto index=std::make_unique<assist::NativeEntryPlanningIndex>();index->begin(7);
 assert(index->add(30,100,1)&&index->add(20,200,2)&&index->add(30,300,3));
 assert(index->add(0,400,4)&&!index->ready(7));index->seal();
 assert(index->ready(7)&&!index->ready(8));
 auto r=index->range(30);assert(r.last-r.first==2&&r.first[0].id==1&&r.first[1].id==3);
 r=index->range(20);assert(r.last-r.first==1&&r.first->pointer==200);
 r=index->range(99);assert(r.first==r.last);
 index->begin(8);assert(!index->ready(7)&&!index->ready(8));
 for(unsigned n=0;n<index->Capacity;++n)assert(index->add(n%3+1,n+1,n+1));
 assert(!index->add(1,100,100));index->seal();
 r=index->range(1);assert(r.last-r.first==5462);
}
static void passengerDirectoryTests(){
 auto directory=std::make_unique<assist::NativePassengerDirectory>();
 uint32_t raw[]={0x10000,0x20000,0,0x30000};
 uint32_t carriers[]={0x40000,0,0x50000};int reads=0;bool fail=false;
 auto read=[&](uint32_t at,void*out,size_t n){
  ++reads;if(at==0x90000&&n==sizeof raw){std::memcpy(out,raw,n);return true;}
  if(fail&&at==0x30000+0x11C)return false;
  for(unsigned i=0;i<3;++i)if(at==(i+1)*0x10000+0x11C&&n==4){std::memcpy(out,&carriers[i],4);return true;}
  return false;
 };
 auto view=directory->capture(0x90000,4,read);
 assert(view&&view.count==2&&view.links[0].pointer==0x10000&&view.links[1].carrier==0x50000&&reads==4);
 carriers[0]=0;carriers[1]=0x60000;view=directory->capture(0x90000,4,read);
 assert(view&&view.count==2&&view.links[0].pointer==0x20000&&view.links[0].carrier==0x60000);
 fail=true;assert(!directory->capture(0x90000,4,read));
 assert(directory->capture(0,0,read).count==0);
 assert(!directory->capture(0,16385,read));
 fail=false;reads=0;
 auto carrierRead=[&](uint32_t p,uint32_t&carrier){return read(p+0x11C,&carrier,4);};
 assert(directory->observe(1,0x90000,4,false,read,carrierRead).count==2&&reads==4);
 assert(directory->observe(1,0x90000,4,false,read,carrierRead).count==2&&reads==4);
 // A checked consumer must acquire its own evidence after direct reads.
 assert(directory->observe(1,0x90000,4,true,read,carrierRead).count==2&&reads==8);
 assert(directory->observe(1,0x90000,4,false,read,carrierRead).count==2&&reads==8);
 carriers[1]=0;
 assert(directory->observe(2,0x90000,4,true,read,carrierRead).count==1&&reads==12);
 fail=true;
 assert(!directory->observe(3,0x90000,4,true,read,carrierRead));
}
static void basicObservationTests(){
 using namespace assist;
 auto d=std::make_unique<NativeRosterDirectory>();
 uint32_t raw[]={0x10000,0x20000,0x30000};
 int reads=0;
 auto read=[&](uint32_t,void*out,size_t n){++reads;std::memcpy(out,raw,n);return true;};
 assert(d->begin(1,2,3,0x90000,3,raw));d->publish();
 auto full=d->observe(1,2,3,0x90000,3,read);
 int classes=0,owners=0,health=0,positions=0,orders=0;
 uint32_t owner=2;int x=14,mission=7;
 const auto kind=[&](uint32_t p){++classes;return p==0x20000?1:2;};
 auto ground=d->select(full,NativeRosterGroup::Ground,kind);
 full=d->observe(1,2,3,0x90000,3,read);
 auto vehicles=d->select(full,NativeRosterGroup::Vehicle,[&](uint32_t){++classes;return 2;});
 auto fields=[&](uint32_t,uint32_t mask,NativeRosterBasic&v){
  if(mask&BasicClass){++classes;v.kind=2;}
  if(mask&BasicOwner){++owners;v.owner=owner;}
  if(mask&BasicHealth){++health;v.hp=100;}
  if(mask&BasicPosition){++positions;v.x=x;}
  if(mask&BasicMissions){++orders;v.mission=mission;}
 };
 auto* actor=d->basic(vehicles,1,BasicClass|BasicOwner|BasicMissions,fields);
 assert(actor&&actor->kind==2&&actor->owner==2&&actor->mission==7);
 actor=d->basic(ground,2,BasicClass|BasicOwner|BasicHealth|BasicPosition|BasicMissions,fields);
 assert(actor&&actor->hp==100&&actor->x==14&&actor->mission==7);
 assert(classes==3&&owners==1&&health==1&&positions==1&&orders==1&&reads==0);
 d->invalidateObservation();
 assert(!d->basic(ground,2,BasicOwner,fields));
 owner=7;x=29;mission=9;
 full=d->observe(1,2,3,0x90000,3,read);
 const auto next=d->select(full,NativeRosterGroup::Ground,kind);
 assert(d->observe(1,2,3,0x90000,3,read)&&reads==1);
 actor=d->basic(next,2,BasicOwner|BasicPosition|BasicMissions,fields);
 assert(actor&&actor->owner==7&&actor->x==29&&actor->mission==9&&owners==2&&positions==2&&orders==2);
 assert(!d->basic(next,3,BasicOwner,fields));
 raw[2]=0x40000;d->invalidateObservation();
 assert(!d->observe(1,2,3,0x90000,3,read)&&reads==2);
 assert(!d->basic(next,2,BasicOwner,fields));
}
static void partialIdentityTests(){
 auto index=std::make_unique<assist::ObjectIndexView>();
 index->add(0x10000,11);index->add(0x20000,22);
 index->quarantineNative();
 assert(!index->contains(0x10000)&&!index->byId(11));
 assert(index->positiveNativeHint(11)==0x10000&&index->positiveNativeHint(22)==0x20000);
 assert(!index->positiveNativeHint(33));
 index->discardQuarantine();
 assert(!index->positiveNativeHint(11)&&!index->byId(11));
 index->add(0x30000,33);assert(index->byId(33)==0x30000);
 index->quarantineNative();index->unbind();
 assert(!index->byId(33)&&!index->positiveNativeHint(33));
 index->add(0x40000,44);index->quarantineNative();index->clear();
 assert(!index->byId(44)&&!index->positiveNativeHint(44));
}
static void alignedPointerTests(){
 using assist::ObjectIndex;
 constexpr unsigned count=8192;
 for(unsigned stride:{16u,64u,512u,1024u,4096u,65536u}){
  auto index=std::make_unique<ObjectIndex>();
  auto old=std::make_unique<uint32_t[]>(ObjectIndex::Size);
  uint64_t oldProbes=0,newProbes=0;unsigned newMax=0;
  for(unsigned i=0;i<count;++i){
   const uint32_t p=0x10000+i*stride;
   unsigned slot=ObjectIndex::hash(p>>4),probes=1;
   while(old[slot]){++probes;slot=(slot+1)&(ObjectIndex::Size-1);}
   old[slot]=p;oldProbes+=probes;
   slot=ObjectIndex::pointerHash(p);probes=1;
   while(index->pointerEpoch[slot]==index->epoch){++probes;slot=(slot+1)&(ObjectIndex::Size-1);}
   newProbes+=probes;newMax=std::max(newMax,probes);
   index->add(p,i+1);
  }
  for(unsigned i=0;i<count;++i){
   uint32_t p=0x10000+i*stride;assert(index->contains(p)&&index->byId(i+1)==p);
  }
  assert(!index->contains(0x1000)&&!index->byId(count+1));
  // Verify actual table probe lengths, not wall-clock timing.
  assert(newProbes<=count*2u&&newMax<=24);
  if(stride>=4096)assert(oldProbes>newProbes*10);
  if(stride==4096)std::printf("PASS 8192 aligned pointers: old probes=%llu, mixed probes=%llu, mixed max=%u\n",
    (unsigned long long)oldProbes,(unsigned long long)newProbes,newMax);
  index->clear();assert(!index->contains(0x10000)&&!index->byId(1));
 }
}
int main(){alignedPointerTests();partialIdentityTests();directoryTests();entryPlanningTests();passengerDirectoryTests();basicObservationTests();auto index=std::make_unique<assist::ObjectIndex>();for(unsigned i=1;i<16000;++i)index->add(0x10000+i*16,i);for(unsigned i=1;i<16000;++i){assert(index->contains(0x10000+i*16));assert(index->byId(i)==0x10000+i*16);}assert(!index->contains(0x100));index->clear();assert(!index->byId(50));index->add(0x30000,77,3);assert(index->contains(0x30000)&&index->byId(77)==3);index->add(0x30000,77,9);assert(index->byId(77)==9);index->epoch=0xFFFFFFFFu;index->clear();assert(index->epoch==1&&!index->contains(0x30000)&&!index->byId(77));index->add(0x30000,77);assert(index->byId(77)==0x30000);assist::ManualVersions v;v.change(100);v.change(100+8192);assert(v.get(100)==1&&v.get(100+8192)==1);v.change(100);assert(v.get(100)==2&&v.get(100+8192)==1);}
