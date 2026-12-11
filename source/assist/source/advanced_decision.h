// Included inside Planner: source-aware ranking over Runtime-published evidence.
 void stepAdvanced(const World&w,const Actor&a,Advanced&task,std::vector<Order>&out,int veteran,int elite,int pathTimeout,int scanHz,int priority){
  if(a.combatFirst<0||a.combatCount<0||a.combatFirst>w.combatCount||a.combatCount>w.combatCount-a.combatFirst)return;
  if(task.continuation.awaiting()){
   task.urgent=false;if(task.continuation.mission==1)task.progress.combat(a.x,a.y,w.frame);return;
  }
  if(task.areaAnchor){stepAreaGuard(w,a,task,out,scanHz,pathTimeout,false);return;}
  const auto source=targetselection::sourceForIntent(task.global,
   task.stance==unitmodes::GuardStance,task.stance==unitmodes::AreaGuardStance);
  const auto priorityId=targetselection::priorityFor(source,uint32_t(priority));
  const bool nativeRanking=priorityId==targetselection::PriorityId::Native;
  // A single-winner publication need not include the previous target. An
  // observed native burst/continuous shot is nevertheless a commitment.
  // Do not require that target to win this scan before protecting the shot.
  if(a.target&&((a.flags&(BurstFiring|SustainedFire))||
     (task.global&&a.queued==1&&a.mission!=1))){
   task.progress.combat(a.x,a.y,w.frame);return;
  }
  const Actor* best=nullptr;bool bestReady=false,bestReposition=false;int32_t retailScore=0;targetselection::CandidateRank bestRank{};
  bool currentReady=false,currentReposition=false;
  for(int n=0;n<a.combatCount;++n){const auto&probe=w.combat[a.combatFirst+n];const Actor*t=actor(probe.target);++targetChecks;
   if(!t||!positionValid(*t)||!(t->flags&Enemy)||t->flags&(Protected|Limbo|OffMap|Transported)||
      ((t->flags&Cloaked)&&!(probe.flags&DetectedASWTarget)))continue;
   if(!(probe.flags&RetailCandidate))continue;
   bool ready=(probe.flags&InWeaponRange)!=0;
   const bool inNativeArea=(probe.flags&InNativeArea)!=0||(source==targetselection::Source::AreaGuard&&t->id==a.target);
   const bool inRoute=(probe.flags&InAcquisitionRange)!=0;
   if(!targetselection::admitted(source,true,targetselection::Threat::Accepted,ready,inNativeArea,inRoute))continue;
   // Ordinary stationary AreaGuard may replace an automatically selected
   // in-range target using the area scan. Its native pursuit stays intact.
   if(task.global&&task.stance==unitmodes::AreaGuardStance){if(!ready)continue;}
   else if(task.global&&!unitmodes::automaticTargetAllowed(task.stance,ready,t->id==a.target))continue;
   if(t->id==task.target){currentReady=ready;currentReposition=(probe.flags&NeedsReposition)!=0;}
   if(t->id==task.skipTarget&&w.frame<task.skipUntil)continue;
   const targetselection::CandidateRank rank{ready,
    nativeorders::value(t->cost,t->veterancy,veteran,elite),double(probe.effectiveness),
    t->id==a.target,0,t->id};
   if(!nativeRanking&&!std::isfinite(targetselection::primaryScore(priorityId,rank)))return;
   const bool better=nativeRanking?targetselection::retailReplaceWinner(probe.retailScore,retailScore):
    (!best||targetselection::preferCustom(priorityId,rank,bestRank));
   if(better){
    best=t;bestReady=ready;bestReposition=(probe.flags&NeedsReposition)!=0;
    retailScore=probe.retailScore;bestRank=rank;
   }
  }
  if(task.global&&best&&!bestReady&&!unitmodes::automaticPursuitAllowed(task.stance,best->id==a.target))return;
  const bool moving=a.mission==2||a.mission==29||a.queued==2||a.queued==29||a.destination||a.destinationCell;
  if(task.pendingShot&&a.target==task.target&&a.mission==1&&(!moving||currentReposition))task.pendingShot=false;
  // Observe an in-flight Attack before issuing a duplicate. An in-range enemy
  // still suppresses all Move proposals while that event crosses the network.
  const bool pendingBest=(bestReady||bestReposition)&&best->id==task.target;
  const bool pendingNative=task.global&&currentReady&&a.target==task.target&&a.queued==1&&!moving;
  if(task.pendingShot&&(pendingBest||pendingNative)&&w.frame-task.sent<12){task.progress.combat(a.x,a.y,w.frame);return;}
  // The scan publication can contain only the new winner. A still-live
  // automatic target need not appear in that publication. Respect the
  // configured periodic re-selection cadence independently of currentReady,
  // but do not delay urgent receipt recovery or replacement of a lost target.
  const Actor* incumbent=actor(a.target);
  const bool stableAutomatic=a.target&&a.target==task.target&&a.mission==1&&a.queued==-1&&
   incumbent&&positionValid(*incumbent)&&(incumbent->flags&Enemy)&&
   !(incumbent->flags&(Protected|Limbo|OffMap|Transported|Cloaked));
  if(best&&best->id!=a.target&&stableAutomatic&&!task.urgent&&!task.continuation.renew()&&
     task.scanned&&scanHz>0&&uint32_t(w.tick-task.scannedAt)<uint32_t(1000/std::clamp(scanHz,10,60))){
   task.progress.combat(a.x,a.y,w.frame);return;
  }
  if(currentReady&&a.target==task.target&&!moving){
   if(a.rearmDuration>0&&a.rearmStart!=task.lastFireStamp){task.attackProgress=w.frame;task.lastFireStamp=a.rearmStart;}
   if(a.flags&(BurstFiring|SustainedFire)){task.progress.combat(a.x,a.y,w.frame);return;}
   // UI clamps this to 10-60Hz: faster than the retail 27/36-frame default retarget delays.
   // A passive native target can be replaced between shots; active bursts and queued native attacks stay committed.
   if(!task.urgent&&task.scanned&&scanHz>0&&uint32_t(w.tick-task.scannedAt)<uint32_t(1000/std::clamp(scanHz,10,60))){task.progress.combat(a.x,a.y,w.frame);return;}
  }
  // Hold a valid in-range launcher target while native dispatch is active.
  // Manual commands still cancel the task through the existing revision.
  if(task.global&&spawnLauncher(a)&&currentReady&&a.target==task.target&&a.mission==1&&!moving){task.progress.combat(a.x,a.y,w.frame);return;}
  task.urgent=false;task.scanned=true;task.scannedAt=w.tick;
  if(task.global&&(task.stance==unitmodes::GuardStance||task.stance==unitmodes::AreaGuardStance)){
   const int passiveMission=unitmodes::releaseMission(task.stance);
   // No duplicate Attack if the native automatic target is already the
   // winner. Ownership admission has already rejected manual targets.
   if(best&&bestReady&&a.target==best->id&&(a.mission==passiveMission||a.mission==1)){
    task.target=best->id;task.stopped=false;task.progress.combat(a.x,a.y,w.frame);return;
   }
   if(best&&bestReady){
    if(!moving&&a.queued==-1&&w.frame-task.sent>=2)add(out,{a.id,task.token,best->id,0,1,0,CombatOrder});
    return;
   }
   // An area-selected native pursuit is not ours to cancel. Only restore
   // AreaGuard after our accepted attack; never issue a replacement Move.
   const bool area=task.stance==unitmodes::AreaGuardStance;
   if(a.queued==-1&&w.frame-task.sent>=2&&(!area||task.attacking)&&
      (a.mission!=passiveMission||a.target)&&(task.attacking||a.mission==1))
    add(out,{a.id,task.token,0,0,passiveMission,0,CombatOrder});
   return;
  }
  if(task.global&&!best){
   // Independent Attack stance has no movement anchor. It waits for the
   // next target rather than returning to a cell from an older manual order.
   if(task.pendingShot&&w.frame-task.sent<12)return;
   if(task.attacking||task.pursuit||(!task.stopped&&(a.target||moving)))add(out,{a.id,task.token,0,0,unitmodes::releaseMission(task.stance),0,CombatOrder});
   else task.stopped=true;
   return;
  }
  if(bestReposition&&task.attacking&&task.target==best->id)attackMadeProgress(a,task,w.frame);
  bool minimumStalled=bestReposition&&task.attacking&&task.target==best->id&&w.frame-task.attackProgress>=24;
  bool minimumMove=bestReposition&&!task.attacking&&task.pursuit==best->id;
  if((minimumStalled||minimumMove)&&best){
   uint32_t destination=rangeMoveCell(a,*best,true);bool pending=minimumMove&&!task.continuation.renew()&&w.frame-task.sent<12;
   bool movingTo=a.mission==2&&a.destinationCell==task.moveCell;int64_t dx=int64_t(a.x)-(int(task.moveCell%1000)*256+128),dy=int64_t(a.y)-(int(task.moveCell/1000)*256+128);
   if(destination&&!pending&&(!movingTo||dx*dx+dy*dy<=128*128))add(out,{a.id,task.token,0,destination,2,11,CombatOrder,0,best->id});
   return;
  }
  if(bestReady||bestReposition){
   task.progress.combat(a.x,a.y,w.frame);
   bool attack=!task.attacking||task.target!=best->id||a.target!=best->id||a.mission!=1;
   if(attack&&w.frame-task.sent>=2)add(out,{a.id,task.token,best->id,0,1,0,CombatOrder});
   return;
  }
  // Targets inside minimum range use the native Attack mission above; walking
  // onto their occupied cell would make the range problem worse. For distant
  // targets retain the verified IFV/AA approach: vanilla pursuit can use
  // the wrong IFV/AA approach distance. Approach with a normal Move and switch
  // to an object-target Attack with an empty destination as soon as in range.
  uint32_t destination=task.cell,pursuit=0;
  if(best){int x=best->x/256,y=best->y/256;if(x>0&&x<512&&y>0&&y<512){destination=uint32_t(y*1000+x);pursuit=best->id;}}
  // Hold belongs to one goal; a completed waypoint must not pin a new pursuit.
  if(task.attacking||task.moveCell!=destination||task.pursuit!=pursuit){task.pendingShot=false;task.progress={};task.progress.begin(a.x,a.y,w.frame);}
  task.progress.update(a.x,a.y,w.frame,a.mission,int(destination%1000)*256+128,int(destination/1000)*256+128,std::clamp(pathTimeout,30,900));
  if(task.progress.hold){if(!task.stopped)add(out,{a.id,task.token,0,0,5,0,CombatOrder});return;}
  bool pending=task.moveCell==destination&&task.pursuit==pursuit&&!task.continuation.renew()&&w.frame-task.sent<12&&!task.attacking;
  bool observed=a.mission==2&&a.destinationCell==destination;
  if(!pending&&!observed&&a.queued==-1&&w.frame-task.sent>=(pursuit&&moving&&!task.continuation.renew()?12:2))add(out,{a.id,task.token,0,destination,2,11,CombatOrder,0,pursuit});
 }
