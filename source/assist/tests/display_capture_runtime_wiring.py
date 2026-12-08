"""Verify that the already-proven display-only admission/lease policy is
actually called by production Runtime; without wiring, its unit test passes
while every passive Host overlay still triggers the full game-thread graph.
"""
import re
from pathlib import Path

root=Path(__file__).resolve().parents[1]/"source"
bridge=(root/"bridge.cpp").read_text(encoding="utf-8")
bridge=bridge.replace("FEATURE_MEASURE(Catalogue, scanTypes())", "scanTypes()")
bridge=re.sub(r"FEATURE_MEASURE\(WorldCapture, (captureWorldFrame\([^\n]*\))\)", r"\1", bridge)
runtime=(root/"world_frame_runtime.h").read_text(encoding="utf-8")
shared=root.parent.parent/"shared"/"source"
external=root.parent.parent/"external_reader"/"source"
transport=(shared/"world_frame_transport.h").read_text(encoding="utf-8")
reader=(external/"process_reader.h").read_text(encoding="utf-8")

assert "capturepolicy::needsNativeFlagWork(sh->flags,sh->externalDisplay!=0)" in bridge
assert "!cmd&&!resultsDue&&!newMatch&&!sh->flags" not in bridge
assert "worldDemand==uint32_t(worldframe::Base|worldframe::HostDisplayOnly)" in bridge
assert "sharedWorldWanted&&noCommandWork" in bridge
passive=bridge.split("static void capturePassiveWorld(",1)[1].split("static bool serviceReadOnlyRuntime(",1)[0]
assert "if(!connected)return;" in passive
assert "const uint32_t demand=worldFrameServer.demandMask();" in passive
assert "if(demand)captureWorldFrame(readLiveWorld,world,house,now,demand,true);" in passive
# Explicit read-only and view-only authority share the same strict boundary.
displayonly=bridge.split("static void captureDisplayOnlyWorld(",1)[1].split("static void capturePassiveWorld(",1)[0]
assert "const uint32_t demand=connected?worldFrameServer.demandMask():0u;" in displayonly
assert "if(demand==uint32_t(worldframe::Base|worldframe::HostDisplayOnly))" in displayonly
assert "captureWorldFrame(readLiveWorld,world,house,now,demand,true);" in displayonly
assert "else retireWorldFrame();" in displayonly
readonly=bridge.split("static bool serviceReadOnlyRuntime(",1)[1].split("static void tick()",1)[0]
assert "captureDisplayOnlyWorld(world,house,now,wanted);" in readonly
# Duplicate retirement may be skipped only for an unchanged, zero-demand
# explicit read-only context. All authority transitions and new demand
# must invalidate the idle marker; the existing display helper is retained.
assert "if(!wasReadOnly)idleRetired.valid=false;" in readonly
assert "if(admission==readonly::Admission::Commands){\n  idleRetired.valid=false;" in readonly
assert "if(admission==readonly::Admission::Retiring){idleRetired.valid=false;retireWorldFrame();" in readonly
assert "if(demand!=0u){\n  idleRetired.valid=false;\n  captureDisplayOnlyWorld(world,house,now,wanted);" in readonly
assert "idleRetired.needsRetirement(sh->owner,match,worldFrameServer.connection(),worldProducerGeneration," in readonly
assert '#include "readonly_idle_retirement.h"' in bridge
assert "worldFrameReady||haveCaptureAttempt||worldFrameCandidateAvailable||" in readonly
assert "!runtimeWorldDemands.empty()||runtimeDemandOverflow" in readonly
assert "retireWorldFrame();\n  idleRetired={true,sh->owner,match,worldFrameServer.connection(),worldProducerGeneration};" in readonly
assert "if(transition!=sessionepoch::Transition::None){idleRetired.valid=false;retireWorldFrame();}" in readonly

assert "capturePassiveWorld(" not in readonly
assert "captureWorldFrame(" not in readonly
assert "if(authority==worldlife::Authority::ViewOnly)\n   captureDisplayOnlyWorld(worldSample,house,now,sharedWorldWanted);" in bridge
assert "else capturePassiveWorld(worldSample,house,now,sharedWorldWanted);" in bridge
assert "if(hostDisplayOnly)" in bridge
assert "else if(directRuntime&&!idleWithoutGraph)" in bridge
assert "const uint32_t hostDemand=sharedWorldWanted?worldFrameServer.demandMask():0u;" in bridge
idle=bridge.split("const bool idleWithoutGraph=",1)[1].split(";",1)[0]
# Between catalogue deadlines the catalogue implementation is irrelevant.
# A due graph refresh, pending tasks and any actual page demand still exclude idle.
assert "nativeCatalogue" not in idle
for condition in ("noCommandWork", "sh->externalDisplay", "!graphCatalogueDue", "worldDemand==uint32_t(worldframe::Base)", "!hostDemand", "!localPageDemand"):
    assert condition in idle
# A physical gesture can admit sampling before the next scheduled pulse.
capture_reasons=bridge.split("else if(!idleWithoutGraph&&(",1)[1].split(")){",1)[0].split("||")
assert all(reason in capture_reasons for reason in (
    "sharedWorldWanted", "frameDue", "inputEdgeWork", "cmd", "resultsDue",
    "fastDue", "newMatch", "hostFrameCaptureWanted(now)",
))
assert "runtimeDirectActions=!worldFrameCommandWorker.enabled()&&sh->computeApplied==compute::All&&gameentry::active(gameentry::Client::Assist);" in bridge
assert "if(!runtimeDirectActions||commandRosterReady())pointerTick();" in bridge
assert "selectionCommand(house,now,!runtimeDirectActions||commandRosterReady())" in bridge
selection=(root/"type_select_bridge.h").read_text(encoding="utf-8")
assert "if(runtimeDirectActions){if(!collect(true))return -12;}" in selection
assert "if(native&&all.count&&!directory)return false;" in selection
assert "worldByID(ids[i])!=p||!own(p,house)" in selection
assert "graphBlock((selectionPending&&!nativeCatalogue)||planPending||cooperativePending" in bridge
assert "case SelectType: case SelectVariant:" in (root/"command_sampling.h").read_text(encoding="utf-8")
assert "planningWorld.count=planningWorld.intentCount=planningWorld.refineryCount=planningWorld.combatCount=0" in (root/"external_orders_bridge.h").read_text(encoding="utf-8")
intent_dispatch=bridge.split("FEATURE_MEASURE(Superweapon, superweaponGrantTick(house,frame,now));",1)[1].split("FEATURE_MEASURE(NativePlacement, nativePlacementTick(now));",1)[0]
deferred=intent_dispatch.split("if(!deferIndexedWork)FEATURE_MEASURE(Input, consumeSubmittedIntents(house,frame,now));\n else{",1)[1]
assert "selectionCommand(house,now,false)" in deferred and "expireDeferredPointer(frame,now)" in deferred
assert "reservedSidebarTick(house,now)" in deferred
direct_admission=bridge.split("const uint32_t directGraphBlockers=",1)[1].split(";",1)[0]
policy=(root/"world_capture_admission.h").read_text(encoding="utf-8")
assert "const bool directRuntime=directGraphBlockers==0;" in bridge
assert "compute::hostResultDue(sh->computeApplied,compute::MissileDefense," in bridge
assert "compute::hostResultDue(sh->computeApplied,compute::Dodge," in bridge
assert "missileResultDue||dodgeResultDue" in bridge
assert "sh->pointer.request==sh->pointer.ack" not in direct_admission
assert "AutoOreReturn|AntiTheft" in policy
assert "|AirWaypoints|" in policy
assert "!newMatch" not in direct_admission
graph_jobs=bridge.split("const uint32_t graphJobs=",1)[1].split(";",1)[0]
assert "stickyCount" not in graph_jobs and "burstCount" not in graph_jobs
assert "const bool noGraphJobs=graphJobs==0;" in bridge
assert "sh->reservedAssist91Tail=directGraphBlockers;" in bridge
assert "scrollRefreshHz" not in graph_jobs and "scrollRefreshActive" not in graph_jobs
assert "!nativeCatalogue&&moOrdersNeedWorldSample()?moAreaCellPlan()" in bridge
assert "graphBlock(areaPlan.revision!=0,capturepolicy::AreaDiscovery)" in graph_jobs
assert "captureWorldFrame(readLiveWorld,worldSample,house,now,worldDemand,false,areaPlan)" in bridge
assert "loadCalculationPending" not in graph_jobs and "ownground::job.pending" not in graph_jobs
no_command_work=bridge.split("const bool noCommandWork=",1)[1].split(";",1)[0]
assert all(job in no_command_work for job in ("!inputEdgeWork","!loadCalculationPending","!ownground::job.pending","!moOrdersPending()"))
assert "commandsampling::directInput(sh->command)" in bridge and "commandsampling::directInput(c)" in bridge
assert "graphBlock(graphCatalogueDue,capturepolicy::DueCatalogue)" in direct_admission
assert "hostDemand!=uint32_t(worldframe::Base|worldframe::HostDisplayOnly)" in direct_admission
assert "const bool localPageDemand=runtimeCoveragePending||runtimeDemandOverflow;" in bridge
assert "!hostDemand&&localPageDemand" in direct_admission
assert "pointerNeedsGraph(sh->flags,sh->pointer)" in direct_admission
assert "capturepolicy::mailboxDue(worldSample.frame,lastMailboxFrame,elapsed,mailboxes,lastMailboxes)" in bridge
# Failed observations hold their prior jobs/publication and deny execution.
# Complete lifecycle transitions still use the old retirement route.
tick=bridge.split("static void tick(){",1)[1]
for gate in ("WorldUnknown","AuthorityUnknown","DisplayUnknown"):
    branch=next(line for line in tick.splitlines() if f"activation::{gate});return;" in line)
    assert "deferObservation(now," in branch and "retireWorldFrame" not in branch
deferred=bridge.split("static void deferObservation(",1)[1].split("static bool controllerExited",1)[0]
assert "snap.commandStatus=reason;" in deferred and "publishSnapshot(now)" in deferred
assert not any(call in deferred for call in ("resetChildControl(","pointerTick(","retireWorldFrame(","captureWorldFrame("))
assert "if(graphCatalogueDue)worldDemand|=worldframe::TypeCatalogue;" in bridge
isolated=bridge.split("if(nativeCatalogue&&catalogueDue){",1)[1].split("uint32_t worldDemand=",1)[0]
assert "worldFramePublication.takeCatalogue(catalogueKey,catalogue,&catalogueRows)" in isolated
assert "worldFramePublication.requestCatalogue(catalogueKey)" in isolated
assert "SampleReadScope sample(false,&catalogue)" in isolated
assert "scanPreparedTypes(catalogueRows))&&sample.complete()" in isolated and "readLiveWorld" not in isolated
assert "stampTypeCatalogue(staging_,true,&stagingRows_)" in (shared/"world_frame_catalogue.h").read_text(encoding="utf-8")
assert "if(!isolated)requestWorldRange(at,n)" in runtime
assert "if(!isolated)rememberMissingWorldSpan(at,n)" in runtime
assert "if(internal&&runtimeDirectActions)" in bridge
assert "if(runtimeDirectActions){if(!collect())return -12;}" in bridge
assert "allowDirect" not in runtime
assert "captureWorldFrame(readLiveWorld,worldSample,house,now,worldDemand,true);" in bridge

assert '#include "world_capture_requests.h"' in runtime
assert "if(boundaryOnly)requests.clear(); // Do not even EVALUATE Server::requests()." in runtime
assert "else assist::capturepolicy::prepareRequestedPages(false,key.tick," in runtime
assert "worldFrameServer.requests(),runtimeWorldDemands,runtimeDemandLeases,requests," in runtime
assert "&worldFrameCaptureScratch.warmSortScratch)" in runtime
assert "runtimeWorldDemands.clear();runtimeDemandBits.fill(0);\n worldFrameCapturedDemand=graphDemand;" in runtime
assert "if(boundaryOnly){" in runtime
assert runtime.index("if(boundaryOnly){") < runtime.index("worldframe::CaptureGraph<Live>capture(")
assert "sh->worldSamplePages=0;sh->worldSampleReads=0;sh->worldSampleBytes=0;" in runtime
reuse=runtime.split("const bool reuseSync=",1)[1].split(";",1)[0]
for condition in ("!asyncCommand","worldFrameReady","haveCaptureAttempt","lastCaptureAttempt.sameFrame(key)",
                  "boundaryOnly||(!worldFrameBoundaryOnly","!syncCoverageMissing",
                  "!area.revision||worldFrame.areaRevision==area.revision"):
    assert condition in reuse
assert "worldFrameServer.observe(key,boundaryOnly||reuseSync);" in runtime
assert "if(reuseSync||(asyncCommand&&reuseAsync))" in runtime
assert "const bool asyncCommand=!boundaryOnly&&worldFrameCommandWorker.enabled()" in runtime
assert "const bool stable=" in runtime and "before.same(after)" in runtime
assert "worldFrameServer.retire()" in runtime

# Exercise the actual tactical HUD subscriber, not just the generic reader.
# Base/Passengers/Combat are native demand bits: using them in sampleExternal
# silently defeats the display-only boundary even if ProcessReader is correct.
main=(root/"main.cpp").read_text(encoding="utf-8-sig")
passenger=(root/"passenger_draw.h").read_text(encoding="utf-8-sig")
display=main.split("uint32_t demand=worldframe::HostVisualBase;",1)[1].split("externalReader.setWorldDemand(demand);",1)[0]
assert "worldframe::HostVisualPassengers" in display
assert "worldframe::HostVisualCombat" in display
assert "worldframe::Passengers" not in display
assert "worldframe::Combat" not in display
assert "worldframe::Base" not in display
air_path=(root/"air_path_host.h").read_text(encoding="utf-8")
assert "externalReader.setWorldDemand(worldframe::HostVisualBase|worldframe::HostVisualCombat)" in air_path
assert "source->tacticalDisplay" in passenger
assert "sampleChecked" not in passenger
worker=(shared/"world_frame_display_worker_win.h").read_text(encoding="utf-8")
graph=(shared/"world_frame_capture.h").read_text(encoding="utf-8")
assert "sampler->prepareDisplay(*prepared,options,true)" in worker
assert "if(published&&needModel){" in worker and "sampler->commitSample();" in worker
assert "prepared->finishCargo(cargoComplete," in worker
assert "sampler->discardDisplayCandidate()" in worker
assert "if(!profile&&capture&&uint32_t(now-idleAt)>1000)" in worker
assert "prepareCargo(prepared->cargo,state,options,reads" in worker
assert "bool live(" not in worker
assert "capture->capturePrepared(" in worker
# A new world must retire old native artwork addresses before its first
# capture attempt; a failed generation allocation must stop further writes.
world_change=worker.split("if(!sampledWorld.sameWorld(boundary)){",1)[1].split("sampledWorld=boundary;",1)[0]
assert "artBank.close();artPending.reset();" in world_change
assert "if(!artBank.rotate())artBank.close();" not in worker
assert "if(artBank.revision())artPending.collect(" in worker
assert "artBank.revision()&&writer.observes(sampledWorld)" in worker
# Resource work is after dynamic publication and shares the remaining
# interval. Verification resumes at its prior cursor and has no byte quota.
artwork=(shared/"world_frame_artwork_win.h").read_text(encoding="utf-8")
pending=(shared/"world_frame_artwork_capture.h").read_text(encoding="utf-8")
assert worker.index("health.finish(reason,finishedAt)") < worker.index("artPending.workUntil(")
assert worker.index("artPending.workUntil(") < worker.index("artBank.validateUntil(")
assert "const uint64_t spareUs=periodUs>sceneUs+2000?periodUs-sceneUs-2000:0;" in worker
assert "elapsedUs(artAt)<budgetUs" in worker and "std::chrono::steady_clock" in worker
assert "Result::ValidationChanged" in artwork and "Result::ValidationUnreadable" in artwork
assert "artwork-validation-trigger pid=" in main
assert "validationAt_" not in artwork and "while(more()&&validationIndex_<seen_)" in artwork
assert "std::min<size_t>(16,pending())" not in pending
assert "const auto max=pending();" in pending
assert "frame->capture(live,address,out,size)" in worker
assert "exactWanted" not in worker and "appendRequests(" not in worker
assert "readDisplayRequests(" not in worker
transport=(shared/"world_frame_transport.h").read_text(encoding="utf-8")
assert "readDisplayRequests(" not in transport
assert "(observational||key.frame<=observed.frame)" in transport
assert "worldChange==worldlife::Change::Same&&sharedWorldWanted&&worldFrameReady" in bridge
assert "displayRequestCount" not in transport
assert "displayWanted_" not in transport
assert "void requestDisplay(" not in transport
assert "vector(0xA8ECB8,4096,list)" in graph and "vector(0xA8E390,8192,list)" in graph
assert "externalSampler.adoptDisplay(*prepared)" in main
assert "externalSampler.sample(" not in main
assert "worldClient_->acquireDisplay(match,worldDemand_" in reader
assert "worldClient_->visual(frame,worldDemand_" not in reader
assert "unitPanelLiveEmpty" not in main
assert "externalSourceConfirmed=true;" in main
assert "sidebar::captureDependencies(read,state.width,state.height)" in worker
assert "sidebarSource->read(at,out,size)" in main
assert "reader_.beginWorldFrame" in reader
assert runtime.index("++d.syncGraphAttempts") < runtime.index("worldframe::CaptureGraph<Live>capture(")
assert runtime.index("++sh->sampling.boundaryAttempts") < runtime.index("++sh->sampling.boundaryCompleted")
assert runtime.index("++sh->sampling.reuseHits") < runtime.index("++d.syncGraphAttempts")
assert "sampling-admission pid=" in main
for counter in ("syncGraphAttempts", "syncGraphCompleted", "boundaryAttempts", "boundaryCompleted", "reuseHits", "graphHostDemand", "graphDisplayOnly", "graphNoHost", "graphCatalogue", "graphRequestedPages"):
    assert counter in runtime and counter in main
print("PASS production display split: passive subscriptions request Runtime display frames; Host consumes completed presentation data")

# A failed metadata stamp must not immediately rewalk the same type arrays.
# Preserve only the same-epoch catalogue, and discard it on identity change.
sampler=(external/"tactical_sampler.h").read_text(encoding="utf-8")
assert "catalogueDependencies_.capture(read_,stamp)" in sampler
assert "if(readCatalogue&&(fresh||!catalogueAt_||uint32_t(now-catalogueAt_)>=uint32_t(catalogueReady_?500:100)))" in sampler
epoch_reset=sampler.split("void worldEpoch(uint32_t epoch){if(epoch!=sharedMatch_){",1)[1].split("}sharedMatch_=epoch;",1)[0]
# Unrelated display-state retirement may precede the catalogue retirement.
# Check all catalogue fields inside the actual identity-change branch.
assert "catalogueDependencies_.clear();catalogueReady_=false;catalogueHash_=0;catalogueAt_=0;state_.typeCount=0;" in epoch_reset
assert "house_=house;catalogueReady_=false;catalogueHash_=0;state_.typeCount=0;" in sampler
catalogue_refresh=sampler.split("if(isolated(read_,[&]{return catalogueDependencies_.capture(read_,stamp);},0))",1)[1].split("state_.status=1;",1)[0]
assert catalogue_refresh.count("types();")==1
assert "types();" not in catalogue_refresh.split("}else{",1)[1]
assert "catalogueReady_=false;" in catalogue_refresh.split("}else{",1)[1]
print("PASS ordinary catalogue missing-data retry does not rewalk the unavailable source")

# Catalogue projection is transactional: a successful stamp alone is not a
# successful list publication, and missing metadata cannot overwrite old rows.
projection=sampler.split(" bool types(){",1)[1].split("\npublic:",1)[0]
publish_at=projection.index("std::copy(rows.begin(),rows.end(),state_.types);")
assert "if(!view.vecChecked(arrays[c],list,4096))return false;" in projection
assert "state_.typeCount" not in projection[:publish_at]
assert "state_.types" not in projection[:publish_at]
assert "if(!tracked(namePointer,t.name,sizeof t.name))return false;" in projection
assert "!tracked(p+0x610,&t.cost,sizeof t.cost))return false;" in projection
assert projection.index("state_.typeCount=int(rows.size());return true;")>publish_at
assert "catalogueReady_=isolated(read_,[&]{return types();},0);\n     if(catalogueReady_){sceneFrame_=-1;catalogueHash_=stamp.hash;}" in sampler
print("PASS UI catalogue commits only after complete projection")

assert "return catalogueDependencies_.captureProjection(read_,[&](auto tracked){" in projection
assert "GameView<decltype(tracked)> view(tracked);" in projection
assert "read_(" not in projection

# Reservation artwork is optional to the panel's input model. The paint worker
# must consume a published resource scope and must never read live game memory.
reservation=(root/"construction_host.h").read_text(encoding="utf-8")
assert "paintReader.forbidRemoteReads()" in reservation
assert "external::WorldFrameScope source(paintReader,request.match)" in reservation
assert "externalReader.readPublishedResource(at,out,size)" in reservation
assert "externalReader.readLive(" not in reservation
watch=(root/"watch_host.h").read_text(encoding="utf-8")
assert "const bool watch=watchhost::needsScene();" in main
watch_demand=watch.split("static bool needsScene(){",1)[1].split("static std::shared_ptr",1)[0]
assert "pendingPin.pid==pid" in watch_demand and "std::any_of" in watch_demand and "extra.watchDanger&&!autoSuppressed" in watch_demand
print("PASS passive reservation assets and actual watch demand are publication-bound")

# Feedback reuse is admitted only for the same completed immutable scene
# and compatible view. Native viewport/cutout/cursor checks still execute.
feedback=(root/"render_feedback_host.h").read_text(encoding="utf-8")
assert "const bool reuseInteractions=source&&interactionScene.lock()==scene&&" in feedback
assert "renderpresentation::compatible(interactionRequest,r)" in feedback
assert feedback.index("if(!externalReader.displayViewport(")<feedback.index("const bool reuseInteractions=")
assert feedback.index("if(!reuseInteractions){")<feedback.index("nf::selected(read,scene->objects,selected)")
assert feedback.index("if(source){interactionScene=scene;interactionRequest=r;}")<feedback.index("GetCursorPos(&pos)")
assert "const bool nativeEffectsAligned=nativeAligned&&(!source||source->key.frame==before.frame);" in feedback
assert "interactionScene.reset();" in feedback.split("static void hide(){",1)[1].split("static void shutdown()",1)[0]
print("PASS sealed feedback reuse preserves independent native viewport and cursor checks")

# Only semantic INI fields enter the immutable bank. Failures during a single
# render cannot restart an index for each unrelated resource append.
assert "bool ok=cap(at,sizeof h);" in pending
assert "ok=cap(root?r.address:r.address+0xC,4)&&ok;" in pending
ini=(external/"live_ini.h").read_text(encoding="utf-8")
assert "published=presentationProgress_;" in ini
watch_scene=(root/"watch_scene.h").read_text(encoding="utf-8")
assert "preparedSource_.lock()==bank" in watch_scene
assert "progress==preparedProgress_" in watch_scene
assert "timings.failureDeferred=true;return false;" in watch_scene
assert "duplicateDeferred=" in watch

# Completed artwork sweeps cool down; loading remains unthrottled except for
# the existing spare-time deadline. A stable display subscription does not
# repeatedly poll kernel thread handles on the game callback.
assert "validationResumeAt_=GetTickCount()+1000" in artwork
assert "artPending.pending()||artBank.validationDue(GetTickCount())" in worker
assert "uint32_t(now-threadProbeAt_)<250" in worker

# Archive metadata excludes unrelated mutable fields. Minimap duplicate
# throttling is scoped to an identical immutable source and resource stamp.
archive=pending.split("case ArchiveNode:{",1)[1].split("case IniRoot:",1)[0]
assert "for(unsigned i:{1u,3u,5u,8u})ok=cap(r.address+i*4,4)&&ok;" in archive
minimap=(root/"minimap_overlay.h").read_text(encoding="utf-8")
assert "attemptedScene.lock()==shared&&progress==attemptedProgress&&files==attemptedFiles" in minimap
assert "if(ok&&!deferred&&(r.mode==1||previousScene.lock()!=shared))" in minimap
assert "minimap prepare-dedup duplicateDeferred=" in minimap

# A transient read failure leaves the exact validation cursor intact and
# is confirmed before a bank is discarded. A real byte mismatch is not ignored.
assert "validationRetryAt_=GetTickCount()+50" in artwork
assert "Result::ValidationRetry,1,at,uint32_t(n)" in artwork
assert "Result::ValidationUnreadable,2,at,uint32_t(n)" in artwork
assert "artwork-validation-retry pid=" in main
assert "return cap(r.address+4,4)&&cap(r.address+0x1C,4)&&cap(f,36);" in pending

# All resource kinds use component-local repair; shared/overlapping ranges
# requeue their owners together. Never reset a bank on validation failure.
assert "if(!artBank.repairAffected(artPending))artBank.deferRepair();" in worker
assert "if(!pending.retryRoot(r))" in artwork
assert "if(e.address<limit){join(furthest,i)" in artwork
assert "adoptGeneration(handle,head,revision,std::move(roots),std::move(aliases),cursor)" in artwork
assert "aliases_[covered->offset]" in artwork
assert "artwork-local-repair pid=" in main
assert "artwork-repair-deferred pid=" in main
# A mapping replacement is not automatically a scene/archive/INI change.
assert "head->revisions=head_->revisions" in artwork
assert "changedDomain(head->revisions,r.kind,revision)" in artwork
assert "publishedResourceRevisions()const" in (external/"process_reader.h").read_text(encoding="utf-8")
assets=(external/"camera_assets.h").read_text(encoding="utf-8")
assert "Context::resourceRevisions(*reader,0).archive" in assets
assert "if(sceneRevision_!=revisions.scene)" in assets
assert "if(iniContentRevision_!=revisions.ini)" in assets
assert "out=files.revision()^(uint64_t(sceneRevision_)" in assets
assert "match_!=match||rawRevision_!=raw" not in assets
