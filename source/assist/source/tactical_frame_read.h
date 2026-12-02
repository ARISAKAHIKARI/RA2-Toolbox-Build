#pragma once
// Only pure collector code calls this helper. Preserve a successfully observed
// empty engine vector; do not turn a failed header/items read into an empty list.
// Item bytes are decoded through the same scoped read/get path as the header.
#ifndef ASSIST_FIXTURE_ROSTER_READER
static bool sampleRoster(uint32_t address,Vec&out,int limit=16384){
 out={};
#ifdef ASSIST_NATIVE_ROSTER_VIEW_AVAILABLE
 const bool observed=nativeReadCollectorRoster(address,out);
#else
 const bool observed=read(address,&out,sizeof out);
#endif
 return observed&&out.count>=0&&out.count<=limit&&out.capacity>=out.count&&
  (!out.count||(out.items>=0x10000&&uint64_t(out.items)+uint64_t(out.count)*4<0x80000000ull));
}
#endif

// Native collectors can share the identity directory published by indexWorld.
// Standalone model/legacy fixtures retain the ordinary scoped item reader.
#ifndef ASSIST_NATIVE_ROSTER_VIEW_AVAILABLE
static NativeRosterView nativeRosterView(const Vec&,NativeRosterGroup=NativeRosterGroup::All){return {};}
static const NativeRosterBasic* nativeRosterBasic(const NativeRosterView&,int,uint32_t){return nullptr;}
static NativePassengerView nativePassengerView(const Vec&,bool=false){return {};}
static bool nativeObservedTypeCapacity(uint32_t,int&){return false;}
static bool nativeObservedPassengerSize(uint32_t,double&){return false;}
static bool nativeObservedPassengerLimit(uint32_t,double&){return false;}
#endif
static uint32_t rosterPointer(const NativeRosterView& view,const Vec& roster,int ordinal){
 return view?view.pointers[view.ordinal(ordinal)]:item(roster,ordinal);
}
static int rosterCount(const NativeRosterView& view,const Vec& roster){return view?view.count:roster.count;}
static int kind(uint32_t p);
static inline int rosterKind(const NativeRosterView& view,int ordinal,uint32_t p){
 if(const auto* actor=nativeRosterBasic(view,ordinal,BasicClass))return actor->kind;
 return p?kind(p):-1;
}

// Native consumers share the loaded-infantry observation API. The fallback
// retains the exact scoped reader semantics, including missing-page handling.
static int passengerRosterCount(const NativePassengerView& view,const Vec& roster){return view?view.count:roster.count;}
static uint32_t passengerRosterPointer(const NativePassengerView& view,const Vec& roster,int ordinal){
 return view?view.links[ordinal].pointer:item(roster,ordinal);
}
static uint32_t passengerRosterCarrier(const NativePassengerView& view,uint32_t pointer,int ordinal){
 return view?view.links[ordinal].carrier:(pointer?get<uint32_t>(pointer+0x11C):0);
}
