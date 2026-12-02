// Same pure Planner implementation as the EXE; invoked under the sole Runtime
// dispatcher lease. It operates on a bounded raw World, then uses common admission.
static planner::Planner runtimePlanner;
static std::vector<planner::Order> runtimePlanOrders;
static uint32_t runtimePlanPublication=0;
static void expireRuntimePlan(){
 for(const auto&order:runtimePlanOrders){
#ifdef FEATURE_MEASURE
  FEATURE_MEASURE(PlannerExpired,runtimePlanner.expired(order));
#else
  runtimePlanner.expired(order);
#endif
 }
 runtimePlanOrders.clear();
}
static void resetRuntimePlanner(){
 runtimePlanner.reset();runtimePlanOrders.clear();runtimePlanPublication=0;
 if(sh){sh->runtimeTracking=0;sh->runtimePlannerMicros=0;}
}
static void runtimePlanningTick(uint32_t house,int frame,DWORD now){
 // Do not advance planner state or expire proposals while the strict
 // same-frame Runtime UID index is unavailable.
 if(indexedFrame!=frame||!commandRosterReady())return;
 uint32_t selected=compute::plannerFlags(modeFlags(),sh->computeApplied,true);
 bool drop=modeDropDemand()&&compute::inside(sh->computeApplied,compute::MagnetronDrop);
 if(!selected&&!drop&&!runtimePlanner.hasJobs()){expireRuntimePlan();sh->runtimeTracking=0;return;}
 if(snap.chat)return;
 if(!freshness::valid(planningWorld.match,match,planningWorld.tick,planningWorld.frame,now,frame,freshness::Tactical)){
  expireRuntimePlan();return;
 }
 const int veteran=int(sh->veteranPercent),elite=int(sh->elitePercent),timeout=int(sh->pathTimeout),
  scanHz=int(sh->advancedScanHz),priority=int(sh->advancedPriority),range=int(sh->advancedRangeCells);
 const uint32_t modes=compute::magnetronIntents(sh->computeApplied,true);
 const bool observeDrop=modeDropDemand();
 const bool newPublication=runtimePlanPublication!=planningWorldPublication;
 const bool calculate=newPublication||!runtimePlanner.alreadyProcessed(planningWorld,selected,veteran,elite,timeout,scanHz,priority,range,drop,modes,observeDrop);
 LARGE_INTEGER begin{};
 if(calculate){
  expireRuntimePlan();
  if(newPublication)runtimePlanner.invalidateInput();
  QueryPerformanceCounter(&begin);
  #ifdef FEATURE_MEASURE
  runtimePlanOrders=FEATURE_MEASURE(PlannerCalculate,runtimePlanner.step(planningWorld,selected,veteran,elite,timeout,scanHz,priority,range,drop,modes,observeDrop));
#else
  runtimePlanOrders=runtimePlanner.step(planningWorld,selected,veteran,elite,timeout,scanHz,priority,range,drop,modes,observeDrop);
#endif
  runtimePlanPublication=planningWorldPublication;
  // Report local planning, not the deliberately empty Host world mailbox.
  const Vec selectedUnits=vec(0xA8ECB8,1024);
  for(int n=0;n<selectedUnits.count&&n<8;++n){
   const uint32_t p=item(selectedUnits,n);
   if(p&&own(p,house)&&rawMagnetron(p)&&orderIndex(p)>=0)
    magnetronTrace(p,0x68,(uint32_t(planningWorld.intentCount)&0xffffu)|(uint32_t(runtimePlanOrders.size())<<16));
  }
 }else{
#ifdef FEATURE_MEASURE
  FEATURE_MEASURE(PlannerReuse,true);
#endif
  if(runtimePlanOrders.empty()||!planningRoom(0)||!outgoingRoom())return;
 }

 // Temporary budget/arbiter deferrals retain the original proposal and its
 // identity proof. Only pending orders are retried on the same publication.
 size_t pending=0;
 for(const auto&o:runtimePlanOrders){
  const int liveFrame=get<int>(0xA8ED84);
  if(!freshness::valid(planningWorld.match,match,planningWorld.tick,planningWorld.frame,sampleClock(sh),liveFrame,freshness::Tactical)){
   #ifdef FEATURE_MEASURE
   FEATURE_MEASURE(PlannerExpired,runtimePlanner.expired(o));
#else
   runtimePlanner.expired(o);
#endif
   continue;
  }
  actorFrameArbiter.begin(match,liveFrame);
  if(!calculate&&!actorFrameArbiter.canIssue(o.unit,o.token)){runtimePlanOrders[pending++]=o;continue;}
  #ifdef FEATURE_MEASURE
  int result=FEATURE_MEASURE(PlannerAdmission,admitPlannerOrder(o,house,planningWorld.match,planningWorld.tick));
#else
  int result=admitPlannerOrder(o,house,planningWorld.match,planningWorld.tick);
#endif
  if(o.purpose==planner::MagnetronOrder){
   const uint32_t p=worldByID(o.unit);
   if(p&&own(p,house))magnetronTrace(p,result>0?0x69:result<0?0x6a:0x6b,unsigned(o.mission)|(uint32_t(snap.lastSubmitError&0xffff)<<8),o.target);
  }
  if(result>0)runtimePlanner.accepted(o,frame);
  else if(result<0)runtimePlanner.rejected(o,frame);
  else{
#ifdef FEATURE_MEASURE
   FEATURE_MEASURE(PlannerDeferred,true);
#endif
   runtimePlanOrders[pending++]=o;
  }
 }
 runtimePlanOrders.resize(pending);
 sh->runtimeTracking=runtimePlanner.trackingFlags();
 if(compute::inside(sh->computeApplied,compute::Ore)){snap.oreQueued=runtimePlanner.queued;snap.oreDocking=runtimePlanner.docking;snap.oreIssued=runtimePlanner.issued;snap.oreYielded=runtimePlanner.yielded;snap.oreDelivered=runtimePlanner.oreDelivered;snap.oreUnverified=runtimePlanner.oreUnverified;}
 snap.magnetShots=runtimePlanner.magnetShots;snap.magnetUnverified=runtimePlanner.magnetUnverified;
 if(calculate){LARGE_INTEGER end{},frequency{};QueryPerformanceCounter(&end);QueryPerformanceFrequency(&frequency);sh->runtimePlannerMicros=micros(begin,end,frequency);}
}
