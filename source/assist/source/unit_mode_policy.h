#pragma once
#include "../../shared/source/unit_mode_wire.h"
#include <vector>
#include <unordered_map>
namespace unitmodes {
// Runtime-only, never written into a game object or the global preferences.
// Dense iteration is limited to units with an explicit override; UID lookup
// stays constant-time. A reused pointer or a changed House/epoch cannot inherit.
struct Entry {Identity unit{};uint32_t house=0,match=0;int mode=Normal;};
class Overrides {
 static constexpr unsigned Capacity=8192;
 std::vector<Entry> entries_;
 std::unordered_map<uint32_t,unsigned> indices_;
 unsigned infinite_=0,drop_=0;
 void adjust(int mode,int delta){if(mode==Infinite||mode==Drop||mode==Combined)infinite_=unsigned(int(infinite_)+delta);if(mode==Drop||mode==Combined)drop_=unsigned(int(drop_)+delta);}
 void eraseAt(unsigned i){
  adjust(entries_[i].mode,-1);indices_.erase(entries_[i].unit.id);
  if(i+1!=entries_.size()){entries_[i]=entries_.back();indices_[entries_[i].unit.id]=i;}
  entries_.pop_back();
 }
public:
 unsigned size()const{return unsigned(entries_.size());}
 unsigned remaining()const{return Capacity-size();}
 bool hasInfinite()const{return infinite_!=0;}
 bool hasDrop()const{return drop_!=0;}
 const Entry& at(unsigned i)const{return entries_[i];}
 const Entry* find(Identity unit,uint32_t house,uint32_t match)const{
  auto i=indices_.find(unit.id);if(i==indices_.end())return nullptr;
  const auto&e=entries_[i->second];return equal(e.unit,unit)&&e.house==house&&e.match==match?&e:nullptr;
 }
 int mode(Identity unit,uint32_t house,uint32_t match)const{const auto*e=find(unit,house,match);return e?e->mode:Mixed;}
 bool set(Identity unit,uint32_t house,uint32_t match,int mode){
  if(!unit.id||!unit.pointer||!house||!match||!validMode(mode))return false;
  auto i=indices_.find(unit.id);
  if(i!=indices_.end()){auto&e=entries_[i->second];adjust(e.mode,-1);e={unit,house,match,mode};adjust(mode,1);return true;}
  if(size()>=Capacity)return false;
  indices_[unit.id]=size();entries_.push_back({unit,house,match,mode});adjust(mode,1);return true;
 }
 template<class Valid>void prune(Valid valid){for(unsigned i=0;i<size();)if(!valid(entries_[i]))eraseAt(i);else ++i;}
 void clear(){entries_.clear();indices_.clear();infinite_=drop_=0;}
};
inline bool infiniteEnabled(int mode,bool global){return mode==Mixed?global:mode==Infinite||mode==Drop||mode==Combined;}
// Combined uses automatic rotation for tracked toolbox attacks and patrol;
// native one-shot attacks retain hazard-drop behaviour.
inline bool dropEnabled(int mode,bool global,bool automatic=false){return mode==Mixed?global:mode==Drop||(mode==Combined&&!automatic);}
inline int displayMode(int mode,bool infinite,bool drop){return mode==Mixed?(drop?Drop:infinite?Infinite:Normal):mode;}
}
