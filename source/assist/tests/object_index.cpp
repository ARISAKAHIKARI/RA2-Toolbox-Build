#include "../source/object_index.h"
#include <cassert>
#include <memory>
static void directoryTests(){
 auto d=std::make_unique<assist::NativeRosterDirectory>();uint32_t raw[]={0x10000,0,0x30000};int reads=0;
 auto read=[&](uint32_t at,void*out,size_t n){++reads;if(at!=0x90000||n!=sizeof raw)return false;std::memcpy(out,raw,n);return true;};
 assert(d->begin(1,2,3,0x90000,3,raw));d->identity(0,10);d->identity(2,30);
 assert(!d->view(1,2,3,0x90000,3,read)&&reads==0);d->publish();
 auto view=d->view(1,2,3,0x90000,3,read);assert(view&&view.count==3&&view.ids[0]==10&&view.ids[1]==0&&view.ids[2]==30);
 assert(!d->view(2,2,3,0x90000,3,read)&&!d->view(1,3,3,0x90000,3,read)&&!d->view(1,2,4,0x90000,3,read));
 raw[2]=0x40000;assert(!d->view(1,2,3,0x90000,3,read)); // same-count replacement
 raw[2]=0x30000;assert(!d->view(1,2,3,0x90000,3,[](uint32_t,void*,size_t){return false;}));
 // The preceding mismatch invalidates the directory, so publish a new
 // complete cohort before exercising the ordered typed projections.
 assert(d->begin(1,2,3,0x90000,3,raw));d->identity(0,10);d->identity(2,30);d->publish();
 view=d->view(1,2,3,0x90000,3,read);assert(view);
 int probes=0;auto kind=[&](uint32_t p){++probes;return p==0x10000?2:1;};
 auto ground=d->select(view,assist::NativeRosterGroup::Ground,kind);
 assert(ground&&ground.count==2&&ground.ordinal(0)==0&&ground.ordinal(1)==2&&probes==2);
 auto vehicles=d->select(view,assist::NativeRosterGroup::Vehicle,kind);
 assert(vehicles&&vehicles.count==1&&vehicles.ordinal(0)==0&&probes==2);
 auto air=d->select(view,assist::NativeRosterGroup::Aircraft,kind);assert(air&&air.count==0&&probes==2);
 d->invalidateCategories();
 auto changed=d->select(view,assist::NativeRosterGroup::Vehicle,[&](uint32_t p){++probes;return p==0x30000?2:1;});
 assert(changed&&changed.count==1&&changed.ordinal(0)==2&&probes==4);
 d->invalidate();assert(!d->view(1,2,3,0x90000,3,read));
 assert(d->begin(3,2,0,0,0,nullptr));d->publish();assert(d->view(3,2,0,0,0,read));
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
}
static void basicObservationTests(){
 using namespace assist;
 auto d=std::make_unique<NativeRosterDirectory>();
 uint32_t raw[]={0x10000,0x20000,0x30000};
 auto read=[&](uint32_t,void*out,size_t n){std::memcpy(out,raw,n);return true;};
 assert(d->begin(1,2,3,0x90000,3,raw));d->publish();
 auto full=d->view(1,2,3,0x90000,3,read);
 int classes=0,owners=0,health=0;uint32_t owner=2;
 auto ground=d->select(full,NativeRosterGroup::Ground,[&](uint32_t p){++classes;return p==0x20000?1:2;});
 auto vehicles=d->select(full,NativeRosterGroup::Vehicle,[&](uint32_t){++classes;return 2;});
 auto fields=[&](uint32_t,uint32_t mask,NativeRosterBasic&v){
  if(mask&BasicClass){++classes;v.kind=2;}
  if(mask&BasicOwner){++owners;v.owner=owner;}
  if(mask&BasicHealth){++health;v.hp=100;}
 };
 NativeRosterBasic out{};
 assert(d->basic(vehicles,1,BasicClass|BasicOwner,out,fields)&&out.kind==2&&out.owner==2);
 assert(d->basic(ground,2,BasicClass|BasicOwner|BasicHealth,out,fields)&&out.hp==100);
 assert(classes==3&&owners==1&&health==1);
 owner=7;const auto priorEpoch=d->observationRevision();d->beginObservation();assert(priorEpoch!=d->observationRevision());
 assert(d->basic(ground,2,BasicOwner,out,fields)&&out.owner==7&&owners==2);
 assert(!d->basic(ground,3,BasicOwner,out,fields));
 d->invalidate();
 assert(!d->basic(ground,2,BasicOwner,out,fields));
}
int main(){directoryTests();entryPlanningTests();passengerDirectoryTests();basicObservationTests();auto index=std::make_unique<assist::ObjectIndex>();for(unsigned i=1;i<16000;++i)index->add(0x10000+i*16,i);for(unsigned i=1;i<16000;++i){assert(index->contains(0x10000+i*16));assert(index->byId(i)==0x10000+i*16);}assert(!index->contains(0x100));index->clear();assert(!index->byId(50));index->add(0x30000,77,3);assert(index->contains(0x30000)&&index->byId(77)==3);index->add(0x30000,77,9);assert(index->byId(77)==9);index->epoch=0xFFFFFFFFu;index->clear();assert(index->epoch==1&&!index->contains(0x30000)&&!index->byId(77));index->add(0x30000,77);assert(index->byId(77)==0x30000);assist::ManualVersions v;v.change(100);v.change(100+8192);assert(v.get(100)==1&&v.get(100+8192)==1);v.change(100);assert(v.get(100)==2&&v.get(100+8192)==1);}
