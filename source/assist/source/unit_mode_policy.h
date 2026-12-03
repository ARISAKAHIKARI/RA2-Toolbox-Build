#pragma once
#include "../../shared/source/unit_mode_wire.h"
#include <vector>
#include <unordered_map>
namespace unitmodes {
// Runtime-only, never written into a game object or the global preferences.
// Dense iteration is limited to units with an explicit override; UID lookup
// stays constant-time. A reused pointer or a changed House/epoch cannot inherit.
struct Entry {
 Identity unit{};uint32_t house=0,match=0;int mode=Normal;
 // Used only by the separate stance directory; magnetic preferences never
 // borrow its delivery/temporary-manual-command state.
 uint32_t manual=0,manualAt=0,queuedAt=0;bool force=false,manualWait=false,waiting=false;
};
class Overrides {
 static constexpr unsigned Capacity=8192;
 std::vector<Entry> entries_;
 std::unordered_map<uint32_t,unsigned> indices_;
 unsigned counts_[4]{};
 void adjust(int mode,int delta){counts_[mode]=unsigned(int(counts_[mode])+delta);}
 void eraseAt(unsigned i){
  adjust(entries_[i].mode,-1);indices_.erase(entries_[i].unit.id);
  if(i+1!=entries_.size()){entries_[i]=entries_.back();indices_[entries_[i].unit.id]=i;}
  entries_.pop_back();
 }
public:
 unsigned size()const{return unsigned(entries_.size());}
 unsigned remaining()const{return Capacity-size();}
 bool hasMode(int mode)const{return validMode(mode)&&counts_[mode]!=0;}
 bool hasInfinite()const{return hasMode(Infinite)||hasMode(Combined);}
 bool hasDrop()const{return hasMode(Drop)||hasMode(Combined);}
 Entry& at(unsigned i){return entries_[i];}
 const Entry& at(unsigned i)const{return entries_[i];}
 const Entry* find(Identity unit,uint32_t house,uint32_t match)const{
  auto i=indices_.find(unit.id);if(i==indices_.end())return nullptr;
  const auto&e=entries_[i->second];return equal(e.unit,unit)&&e.house==house&&e.match==match?&e:nullptr;
 }
 Entry* findMutable(Identity unit,uint32_t house,uint32_t match){return const_cast<Entry*>(static_cast<const Overrides&>(*this).find(unit,house,match));}
 int mode(Identity unit,uint32_t house,uint32_t match)const{const auto*e=find(unit,house,match);return e?e->mode:Mixed;}
 bool set(Identity unit,uint32_t house,uint32_t match,int mode){
  if(!unit.id||!unit.pointer||!house||!match||!validMode(mode))return false;
  auto i=indices_.find(unit.id);
  if(i!=indices_.end()){auto&e=entries_[i->second];adjust(e.mode,-1);e={unit,house,match,mode};adjust(mode,1);return true;}
  if(size()>=Capacity)return false;
  indices_[unit.id]=size();entries_.push_back({unit,house,match,mode});adjust(mode,1);return true;
 }
 template<class Valid>void prune(Valid valid){for(unsigned i=0;i<size();)if(!valid(entries_[i]))eraseAt(i);else ++i;}
 void clear(){entries_.clear();indices_.clear();for(auto&count:counts_)count=0;}
};
// First acquisition requires no target/beam/Guard receipt. A passive
// mission (including residual destination/target fields) can begin scanning;
// an active manual move, native route or a newer input cannot be overridden.
inline bool panelAttackMayExecute(int mission,int queued,bool manualWait,bool started){
 const auto passive=[](int m){return m==-1||m==0||m==5||m==11||m==13||m==23;};
 if(manualWait)return passive(mission)&&passive(queued);
 const auto allowed=[&](int m){return passive(m)||m==1||(started&&m==2);};
 return allowed(mission)&&allowed(queued);
}
inline bool stanceIdle(int mission,int queued,bool target,bool destination){
 return !target&&!destination&&(queued==-1||queued==mission)&&
  (mission==0||mission==5||mission==11||mission==13||mission==23);
}
// Persistent authority, not the one-shot panel transition, permits
// adopting an already executing native Attack after manual ownership ends.
inline bool stanceNativeAttack(int mission,int queued,bool persistentAuthority){
 if(mission==5||mission==11)return queued==-1||queued==mission||queued==1;
 return persistentAuthority&&mission==1&&(queued==-1||queued==1);
}
// A Drop preference authorizes hazard release only, never infinite rotation.
// Inherited settings use the same Drop precedence as the panel display.
inline bool pureDropMode(int mode,bool globalDrop){return mode==Drop||(mode==Mixed&&globalDrop);}
inline bool infiniteEnabled(int mode,bool global,bool globalDrop=false){
 return mode==Mixed?global&&!globalDrop:mode==Infinite||mode==Combined;
}
// Combined uses automatic rotation for tracked toolbox attacks and patrol;
// native one-shot attacks retain hazard-drop behaviour.
inline bool dropEnabled(int mode,bool global,bool automatic=false){return mode==Mixed?global:mode==Drop||(mode==Combined&&!automatic);}
inline int displayMode(int mode,bool infinite,bool drop){return mode==Mixed?(drop?Drop:infinite?Infinite:Normal):mode;}
}
