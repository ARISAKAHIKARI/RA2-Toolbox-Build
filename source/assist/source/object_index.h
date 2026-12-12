#pragma once
#include <stdint.h>
#include <memory>
#include <cstring>
#include <algorithm>
namespace assist {
// Immutable native identity directory, published alongside ObjectIndex.
// A native observation starts with a verified pointer sequence and ends
// before an unclassified engine call, relevant live write or dispatcher return.
// Known presentation-only scalar writes do not affect these world facts.
// These views supply candidate facts. Submission still reads live fields.
enum class NativeRosterGroup:uint8_t {All,Aircraft,Infantry,Vehicle,Building,Ground};
// Scope is about cached world observations, not permission to write memory.
// Only exact scalar writes to the established local sidebar/viewport globals
// are unrelated. Unknown addresses, sizes and all native calls stay conservative.
inline bool nativePresentationOnlyWrite(uint32_t address,size_t bytes){
 switch(address){
 case 0x886F90: // sidebar column
 case 0x886FA8: // visible rectangle width
  return bytes==4;
 case 0x884B8E:case 0x884B8F: // local redraw flags
  return bytes==1;
 default:return false;
 }
}
struct NativeRosterView {
 const uint32_t* pointers=nullptr;const uint32_t* ids=nullptr;int count=0;
 const uint16_t* ordinals=nullptr;
 uint32_t epoch=0;
 explicit operator bool()const{return pointers&&ids;}
 int ordinal(int i)const{return ordinals?ordinals[i]:i;}
};
enum NativeBasicField:uint32_t {
 BasicClass=1u,BasicOwner=2u,BasicHealth=4u,BasicMap=8u,
 BasicLife=16u,BasicCarrier=32u,BasicDisabled=64u,BasicType=128u,
 BasicPosition=256u,BasicMissions=512u,BasicTarget=1024u,
 BasicDestination=2048u,BasicQueuedTarget=4096u
};
struct NativeRosterBasic {
 int kind=0,hp=0,x=0,y=0,z=0,mission=0,queued=0;
 uint32_t owner=0,carrier=0,type=0,target=0,destination=0,queuedTarget=0;
 bool onMap=false,limbo=false,alive=false,disabled=false;
 bool live()const{return hp>0&&onMap&&!limbo&&alive;}
};
class NativeRosterDirectory {
 static constexpr int Capacity=16384;
 uint32_t pointers_[Capacity]{},ids_[Capacity]{},verify_[Capacity]{};
 uint32_t match_=0,house_=0,items_=0;int frame_=-1,count_=0;
 bool published_=false,verified_=false,classified_=false;
 // Compact projections preserve native array order, including Ground.
 uint16_t groups_[5][Capacity]{};int groupCounts_[5]{};
 int8_t kinds_[Capacity]{};
 struct BasicSlot {NativeRosterBasic value{};uint32_t epoch=0,mask=0;};
 BasicSlot basics_[Capacity]{};
 uint32_t observationEpoch_=1;
 mutable bool observationExposed_=false;
 void retireEpoch(){
  // Multiple opaque native calls without any intervening observation only
  // need one retirement. Every consumer that can publish epoch-keyed facts
  // obtains the epoch via observationEpoch(), observe(), or publish().
  if(!observationExposed_)return;
  observationExposed_=false;
  if(++observationEpoch_==0){for(auto&slot:basics_)slot.epoch=0;observationEpoch_=1;}
 }
 bool matches(uint32_t match,uint32_t house,int frame,uint32_t items,int count)const{
  return published_&&match==match_&&house==house_&&frame==frame_&&items==items_&&count==count_;
 }
 bool current(const NativeRosterView& view)const{
  return published_&&verified_&&view.pointers==pointers_&&view.ids==ids_&&view.epoch==observationEpoch_;
 }
public:
 void invalidateObservation(){
  verified_=classified_=false;
  retireEpoch();
 }
 // For a proven identity-preserving mutation only. Mutable fields and
 // external epoch-keyed projections are retired, while membership and
 // class buckets stay valid. Never use for an opaque native entry.
 void invalidateMutableFacts(){retireEpoch();}
 void invalidateWrite(uint32_t address,size_t bytes){
  if(!nativePresentationOnlyWrite(address,bytes))invalidateObservation();
 }
 void invalidate(){published_=false;invalidateObservation();}
 uint32_t observationEpoch()const{observationExposed_=true;return observationEpoch_;}
 bool begin(uint32_t match,uint32_t house,int frame,uint32_t items,int count,const uint32_t* pointers){
  invalidate();if(count<0||count>Capacity||(count&&!pointers))return false;
  match_=match;house_=house;frame_=frame;items_=items;count_=count;
  if(count){std::memcpy(pointers_,pointers,size_t(count)*sizeof(uint32_t));std::memset(ids_,0,size_t(count)*sizeof(uint32_t));}
  return true;
 }
 void identity(int ordinal,uint32_t id,int kind=-1){if(ordinal>=0&&ordinal<count_){ids_[ordinal]=id;if(kind>=0&&kind<=3){auto&slot=basics_[ordinal];slot.epoch=observationEpoch();slot.mask=BasicClass;slot.value.kind=kind;}}}
 void publish(){published_=verified_=true;observationExposed_=true;}
 // Verify the full sequence once after a native boundary. All projections
 // and pure collectors of the same observation then borrow that sequence.
 // A successful read of a changed sequence can feed an immediate rebuild.
 template<class Read>NativeRosterView observe(uint32_t match,uint32_t house,int frame,uint32_t items,int count,Read read,
                                              const uint32_t** changed=nullptr){
  if(changed)*changed=nullptr;
  if(!matches(match,house,frame,items,count))return {};
  if(!verified_){
   const size_t bytes=size_t(count)*sizeof(uint32_t);
   if(bytes&&!read(items,verify_,bytes)){invalidate();return {};}
   if(bytes&&std::memcmp(pointers_,verify_,bytes)){
    if(changed)*changed=verify_;
    invalidate();return {};
   }
   verified_=true;
  }
  return {pointers_,ids_,count_,nullptr,observationEpoch()};
 }
 template<class Kind>NativeRosterView select(NativeRosterView full,NativeRosterGroup group,Kind kind){
  if(!current(full)||full.ordinals||full.count!=count_)return {};
  if(group==NativeRosterGroup::All)return full;
  const unsigned at=unsigned(group)-1;
  if(at>=5)return {};
  if(!classified_){
   for(int&n:groupCounts_)n=0;
   for(int i=0;i<count_;++i){
    const uint32_t p=pointers_[i];kinds_[i]=-1;if(p<0x10000)continue;
    const auto&slot=basics_[i];
    const int k=slot.epoch==observationEpoch_&&(slot.mask&BasicClass)?slot.value.kind:kind(p);
    if(k<0||k>3)continue;kinds_[i]=int8_t(k);
    groups_[k][groupCounts_[k]++]=uint16_t(i);
    if(k==1||k==2)groups_[4][groupCounts_[4]++]=uint16_t(i);
   }
   classified_=true;
  }
  return {pointers_,ids_,groupCounts_[at],groups_[at],observationEpoch_};
 }
 // Only the requested fields are valid until the next native boundary.
 template<class Read>const NativeRosterBasic* basic(const NativeRosterView& view,int index,uint32_t fields,Read read){
  if(!current(view)||index<0||index>=view.count)return nullptr;
  const int n=view.ordinal(index);
  if(n<0||n>=count_||pointers_[n]<0x10000)return nullptr;
  auto&slot=basics_[n];
  if(slot.epoch!=observationEpoch_){slot.epoch=observationEpoch_;slot.mask=0;}
  if(fields&(BasicType|BasicDestination))fields|=BasicClass;
  if((fields&BasicClass)&&!(slot.mask&BasicClass)&&classified_){
   slot.value.kind=kinds_[n];slot.mask|=BasicClass;
  }
  const uint32_t missing=fields&~slot.mask;
  if(missing){read(pointers_[n],missing,slot.value);slot.mask|=missing;}
  return &slot.value;
 }
};
// InfantryClass has its own roster, including loaded or limbo infantry.
// Share a complete projection only within the same native observation.
struct NativePassengerLink {uint32_t pointer,carrier;};
struct NativePassengerView {
 const NativePassengerLink* links=nullptr;int count=0;
 explicit operator bool()const{return links!=nullptr;}
};
class NativePassengerDirectory {
 static constexpr int Capacity=16384;
 uint32_t pointers_[Capacity]{};
 NativePassengerLink links_[Capacity]{};
 uint32_t epoch_=0,items_=0;
 int count_=0,loaded_=0;
 bool checked_=false;
public:
 void invalidate(){epoch_=0;}
 template<class Read,class CarrierRead>NativePassengerView capture(uint32_t items,int count,Read read,CarrierRead carrierRead){
  invalidate();
  if(count<0||count>Capacity)return {};
  if(count&&(!items||!read(items,pointers_,size_t(count)*sizeof(uint32_t))))return {};
  int loaded=0;
  for(int n=0;n<count;++n){
   const uint32_t p=pointers_[n];if(!p)continue;
   uint32_t carrier=0;
   if(p<0x10000||p>0x7ffffedfu||!carrierRead(p,carrier))return {};
   if(carrier)links_[loaded++]={p,carrier};
  }
  return {links_,loaded};
 }
 template<class Read>NativePassengerView capture(uint32_t items,int count,Read read){
  return capture(items,count,read,[&](uint32_t p,uint32_t&carrier){return read(p+0x11C,&carrier,sizeof carrier);});
 }
 template<class Read,class CarrierRead>
 NativePassengerView observe(uint32_t epoch,uint32_t items,int count,bool checked,Read read,CarrierRead carrierRead){
  if(epoch&&epoch_==epoch&&items_==items&&count_==count&&(!checked||checked_))
   return {links_,loaded_};
  const auto observed=capture(items,count,read,carrierRead);
  if(observed){epoch_=epoch;items_=items;count_=count;loaded_=observed.count;checked_=checked;}
  return observed;
 }
};
// A bounded, target-keyed index shared by pure planning in one observation. It is
// intentionally not an execution-capacity cache: callers must not carry it
// across engine calls or order submission. Preserve native roster order.
class NativeEntryPlanningIndex {
public:
 struct Member {uint32_t target,pointer,id;unsigned ordinal;};
 struct Range {const Member* first;const Member* last;};
 static constexpr unsigned Capacity=16384;
private:
 Member members_[Capacity]{};
 unsigned count_=0;
 uint32_t house_=0;
 bool ready_=false;
public:
 void begin(uint32_t house){count_=0;house_=house;ready_=false;}
 bool add(uint32_t target,uint32_t pointer,uint32_t id){
  if(!target||!pointer||!id)return true;
  if(ready_||count_==Capacity)return false;
  members_[count_]={target,pointer,id,count_};++count_;return true;
 }
 void seal(){
  std::sort(members_,members_+count_,[](const Member&a,const Member&b){
   return a.target<b.target||(a.target==b.target&&a.ordinal<b.ordinal);
  });ready_=true;
 }
 bool ready(uint32_t house)const{return ready_&&house_==house;}
 Range range(uint32_t target)const{
  if(!ready_)return {members_,members_};
  auto first=std::lower_bound(members_,members_+count_,target,[](const Member&m,uint32_t t){return m.target<t;});
  auto last=std::upper_bound(first,members_+count_,target,[](uint32_t t,const Member&m){return t<m.target;});
  return {first,last};
 }
};
// Fixed storage: no allocator or OS reads in input hooks.
struct ObjectIndex {
 static constexpr unsigned Size=32768;
 uint32_t pointers[Size]{},ids[Size]{},objects[Size]{},pointerEpoch[Size]{},idEpoch[Size]{},epoch=1;
 static unsigned hash(uint32_t value){return (value*2654435761u)&(Size-1);}
 // UIDs are commonly consecutive; retain their cheap, permutation hash.
 // Aligned/pool pointers have many fixed low bits, so masking an odd
 // multiple clusters their homes. Fold the high address bits before masking.
 static unsigned pointerHash(uint32_t pointer){
  uint32_t value=pointer>>4;
  value^=value>>16;value*=0x7feb352du;value^=value>>15;
  value*=0x846ca68bu;value^=value>>16;return value&(Size-1);
 }
 void clear(){if(++epoch==0){for(unsigned i=0;i<Size;++i)pointerEpoch[i]=idEpoch[i]=0;epoch=1;}}
 void add(uint32_t pointer,uint32_t id,uint32_t value=0){
  if(!pointer)return;
  unsigned slot=pointerHash(pointer);
  for(unsigned n=0;n<Size;++n,slot=(slot+1)&(Size-1))if(pointerEpoch[slot]!=epoch||pointers[slot]==pointer){pointers[slot]=pointer;pointerEpoch[slot]=epoch;break;}
  if(!id)return;slot=hash(id);
  for(unsigned n=0;n<Size;++n,slot=(slot+1)&(Size-1))if(idEpoch[slot]!=epoch||ids[slot]==id){ids[slot]=id;objects[slot]=value?value:pointer;idEpoch[slot]=epoch;break;}
 }
 bool contains(uint32_t pointer)const{
  if(!pointer)return false;unsigned slot=pointerHash(pointer);
  for(unsigned n=0;n<Size;++n,slot=(slot+1)&(Size-1)){if(pointerEpoch[slot]!=epoch)return false;if(pointers[slot]==pointer)return true;}return false;
 }
 uint32_t byId(uint32_t id)const{
  if(!id)return 0;unsigned slot=hash(id);
  for(unsigned n=0;n<Size;++n,slot=(slot+1)&(Size-1)){if(idEpoch[slot]!=epoch)return 0;if(ids[slot]==id)return objects[slot];}return 0;
 }
};
// Native index remains static and allocation-free. When a worker hands off
// a sealed same-frame command roster, only this small observer binding changes;
// the object itself lives in CommandRoster's unique owner and is never copied.
// A missing/stale worker frame must NOT fall back to the old native roster.
class ObjectIndexView {
 ObjectIndex native_{};
 bool quarantined_=false;
 const std::unique_ptr<ObjectIndex>*background_=nullptr;
 bool(*valid_)()=nullptr;
 bool(*validateCandidateID_)(uint32_t,uint32_t)=nullptr;
 bool(*validateCandidatePointer_)(uint32_t)=nullptr;
 ObjectIndex*current()const{
  if(!background_)return quarantined_?nullptr:const_cast<ObjectIndex*>(&native_);
  return valid_&&valid_()?background_->get():nullptr;
 }
public:
 void bind(const std::unique_ptr<ObjectIndex>*owner,bool(*valid)()){
  discardQuarantine();background_=owner;valid_=valid;
  validateCandidateID_=nullptr;validateCandidatePointer_=nullptr;
 }
 // Candidates may have been captured in an earlier game frame. Every lookup
 // must validate the tiny UID or pointer identity in current native memory.
 // They cannot be trusted as execution authority merely because the table
 // contains an ID. No full roster scan ever runs on the game thread here.
 void bindCandidate(const std::unique_ptr<ObjectIndex>*owner,bool(*valid)(),
                    bool(*validateID)(uint32_t,uint32_t),
                    bool(*validatePointer)(uint32_t)){
  discardQuarantine();background_=owner;valid_=valid;
  validateCandidateID_=validateID;validateCandidatePointer_=validatePointer;
 }
 void unbind(){
  discardQuarantine();background_=nullptr;valid_=nullptr;
  validateCandidateID_=nullptr;validateCandidatePointer_=nullptr;
 }
 // Incomplete native coverage can still supply positive identity hints
 // to explicit read-only consumers. Ordinary membership and UID lookups
 // stay unavailable; absence in this table is never proof of removal.
 void quarantineNative(){if(!background_)quarantined_=true;}
 uint32_t positiveNativeHint(uint32_t id)const{return quarantined_&&!background_?native_.byId(id):0;}
 void discardQuarantine(){if(quarantined_){native_.clear();quarantined_=false;}}
 void clear(){if(quarantined_){discardQuarantine();return;}if(auto*index=current())index->clear();}
 void add(uint32_t pointer,uint32_t id,uint32_t value=0){
  if(auto*index=current())index->add(pointer,id,value);
 }
 bool contains(uint32_t pointer)const{
  auto*index=current();
  return index&&index->contains(pointer)&&
         (!validateCandidatePointer_||validateCandidatePointer_(pointer));
 }
 uint32_t byId(uint32_t id)const{
  auto*index=current();
  const uint32_t pointer=index?index->byId(id):0;
  return pointer&&(!validateCandidateID_||validateCandidateID_(id,pointer))
         ?pointer:0;
 }
};
struct ManualVersions {
 static constexpr unsigned Size=32768;
 uint32_t ids[Size]{},versions[Size]{},orePointers[Size]{};
 uint8_t oreState[Size]{},oreExpected[Size]{};
 uint16_t pausedSlots[Size]{},pausedPosition[Size]{};
 // Dense occupied hash slots: actor revision state does not need to scan or
 // zero all 32K entries after a short mission, reconnection or reset.
 // The hash and paused-slot layout remain unchanged for native consumers.
 uint16_t occupiedSlots[Size]{};unsigned used=0,pausedCount=0;
 unsigned slot(uint32_t id)const{unsigned s=ObjectIndex::hash(id)&(Size-1);for(unsigned n=0;n<Size;++n,s=(s+1)&(Size-1))if(!ids[s]||ids[s]==id)return s;return Size;}
 uint32_t get(uint32_t id)const{unsigned s=slot(id);return s<Size&&ids[s]==id?versions[s]:0;}
 unsigned reserve(uint32_t id){
  if(!id)return Size;
  const unsigned s=slot(id);
  if(s<Size&&!ids[s]){ids[s]=id;occupiedSlots[used++]=uint16_t(s);}
  return s;
 }
 bool trackable(uint32_t id)const{return slot(id)<Size;}
 void removePaused(unsigned s){if(!pausedPosition[s])return;unsigned at=pausedPosition[s]-1,last=pausedSlots[--pausedCount];pausedSlots[at]=uint16_t(last);if(at<pausedCount)pausedPosition[last]=uint16_t(at+1);pausedPosition[s]=0;}
 void addPaused(unsigned s){if(!orePointers[s]||!(oreState[s]&1)||pausedPosition[s])return;pausedSlots[pausedCount]=uint16_t(s);pausedPosition[s]=uint16_t(++pausedCount);}
 void change(uint32_t id,uint32_t pointer=0,bool miner=true){unsigned s=reserve(id);if(s<Size){removePaused(s);if(++versions[s]==0)++versions[s];oreState[s]=miner?1:0;oreExpected[s]=0;orePointers[s]=miner?pointer:0;addPaused(s);}}
 void expectOreMission(uint32_t id,int mission){unsigned s=slot(id);if(s<Size&&ids[s]==id)oreExpected[s]=mission>=0&&mission<32?uint8_t(mission+1):0;}
 void resumeOre(uint32_t id){unsigned s=slot(id);if(s<Size&&ids[s]==id){oreState[s]=0;removePaused(s);}}
 bool watchingOre(uint32_t id)const{unsigned s=slot(id);return s<Size&&ids[s]==id&&orePointers[s]&&(oreState[s]&1);}
 bool orePaused(uint32_t id)const{unsigned s=slot(id);return s==Size||(ids[s]==id&&(oreState[s]&1));}
 bool observeOre(uint32_t id,int mission,int queued){
  unsigned s=slot(id);if(s>=Size)return true;if(ids[s]!=id||!(oreState[s]&1))return false;
  // A click can precede its synchronized execution. An old Harvest snapshot
  // cannot undo that click: require an observed exit and then a fresh Harvest.
  // Cancellation-only input has no inferred mission (e.g. S or right DOWN).
  // Observe an actual non-mining mission; mining Return/Guard cycles do not
  // acknowledge a delayed manual order. A resolved click narrows this further.
  if(mission>=0&&mission<32&&mission!=10&&
     (oreExpected[s]?mission+1==oreExpected[s]:(mission!=5&&mission!=12&&mission!=16)))oreState[s]|=2;
  else if(mission==10&&(oreState[s]&2)&&(queued==-1||queued==10)){oreState[s]=0;removePaused(s);}
  return (oreState[s]&1)!=0;
 }
 template<class Keep> void copyLive(const ManualVersions& source,Keep keep){
  clear();
  for(unsigned n=0;n<source.used;++n){
   const unsigned i=source.occupiedSlots[n];
   if(!source.ids[i]||!keep(source.ids[i]))continue;
   const unsigned s=reserve(source.ids[i]);if(s>=Size)break;
   versions[s]=source.versions[i];oreState[s]=source.oreState[i];
   oreExpected[s]=source.oreExpected[i];orePointers[s]=source.orePointers[i];addPaused(s);
  }
 }
 void clear(){
  // Every live entry was registered exactly once by reserve(); zero precisely
  // those fields. No stale ID can survive into the next match.
  for(unsigned n=0;n<used;++n){
   const unsigned s=occupiedSlots[n];
   ids[s]=versions[s]=orePointers[s]=0;
   oreState[s]=oreExpected[s]=0;pausedPosition[s]=0;
   occupiedSlots[n]=0;
  }
  for(unsigned n=0;n<pausedCount;++n)pausedSlots[n]=0;
  used=pausedCount=0;
 }
};
}
