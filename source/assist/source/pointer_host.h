#include "middle_input_host.h"
#include "../../shared/source/native_viewport_projection.h"
// Host capture uses polling. Optional suppression lives only in the common Runtime message boundary.
#include "control_mode_policy.h"
#include "activation_diagnostic.h"
#include <optional>
static void servicePointer(std::optional<external::display::State>* display=nullptr){
 static pointerinput::Intent leftCapture{};static bool leftCaptured=false;static uint32_t pointerCaptureGeneration=0;
 static pointerinput::KeyOnlyEdges keyOnly;
 static pointerinput::Intent normalChildStart{},pendingChild{};static bool normalChildArmed=false,childPending=false;static uint32_t normalChildGeneration=0,pendingChildGeneration=0;
 static uint32_t childTSerial=0,childTEpoch=0;static DWORD childTAt=0,childTLast=0;static bool childTReady=false,childTPending=false,childTGlobal=false,childTFirst=false;
 static uint32_t readyPid=0,readyMatch=0,readyRevision=0;static DWORD readyAt=0;
 const DWORD capturedNow=GetTickCount();
 nativeviewportprojection::Transform viewport{};
 const bool localEligible=enabled&&shared&&!shared->stop&&readonly::commands(shared)&&!shared->viewZoomBusy&&
  foregroundGame()&&!incoming.chat;
 const bool eligible=localEligible&&commandFresh(capturedNow);
 // Let an existing capture keep its input serial during one transient
 // read gap. The polling context and the intent still expire at 150 ms.
 if(localEligible&&activation::observationDeferred(incoming.commandStatus)&&
    readyPid==pid&&readyMatch&&readyMatch==commandMatch()&&readyRevision==settingsRevision&&DWORD(capturedNow-readyAt)<=150)return;
 const bool viewportStable=eligible&&nativeviewhost::sampleTransform(shared,viewport);
 // Never ask the target process for display facts when local admission
 // already excludes pointer input. Keep every actual input's live checks.
 bool inputReady=false;
 if(viewportStable&&!formationInputOwns()&&!runtimeMiddleOwnsNow()){
  const auto state=external::display::inspectLive([](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);});
  if(display)*display=state;
  inputReady=state.visible();
 }
 if(inputReady){readyPid=pid;readyMatch=commandMatch();readyRevision=settingsRevision;readyAt=capturedNow;}
 gameinput::setPointerContext(hook,commandMatch(),inputReady,viewport.generation);
 if(pointerMatches.active()&&(!inputReady||!extra.allHotkeys||pointerMatches.revision!=settingsRevision||
    pointerMatches.capture.match!=commandMatch()||pointerMatches.capture.inputSerial!=gameinput::pointerCancelSerial(hook)))pointerMatches.clear();
 // Input suspension cancels gestures, not the independent selection.
 if(!inputReady){normalChildArmed=childPending=false;}
 if(!extra.childControlExperiment||!enabled||!shared||
    (childdisplay::selectionPid&&childdisplay::selectionPid!=pid)||
    (childdisplay::selectionMatch&&commandMatch()&&childdisplay::selectionMatch!=commandMatch())){normalChildArmed=childPending=false;childdisplay::clear();}
 if(!inputReady)leftCaptured=false;
 if(!shared){keyOnly.ready=false;return;}
 uint32_t allowed=0;const auto featureFlags=flags();
 if(featureFlags&AdvancedInput)allowed|=pointerinput::Advanced;
 if(featureFlags&MagnetronInput)allowed|=pointerinput::Magnetron;
 if(featureFlags&CustomCS)allowed|=pointerinput::CS;
 if(featureFlags&AdvancedEnter)allowed|=pointerinput::Enter;
 if(featureFlags&AircraftSpread)allowed|=pointerinput::AirFirst|pointerinput::AirSecond;
 if(featureFlags&DiskPrimary)allowed|=256;
 if(featureFlags&(SellDrained|SellVehicles|SellEnemy))allowed|=512;
 pointerinput::Bindings bindings{advancedKey,magnetronKey,csHoldKey,extra.enterKey,extra.airKey1,extra.airKey2,extra.diskKey,pointerinput::packedSellKeys(extra.sellKey,extra.sellVehicleKey),pointerinput::bindingOptions(allowed|pointerinput::IndependentSellKeys|(extra.childControlExperiment?pointerinput::ChildControlEnabled:0u)|(extra.childControlExperiment&&!childdisplay::selected.empty()?pointerinput::ChildSelectionActive:0u),extra.attackMoveKey)};
 InterlockedIncrement(&shared->pointerPolicySeq);shared->pointerPolicy={};shared->pointerPolicy.match=commandMatch();shared->pointerPolicy.enabled=inputReady;shared->pointerPolicy.overrideNative=extra.overrideNative;shared->pointerPolicy.bindings=bindings;memcpy(shared->pointerPolicy.buttons,extra.mouseButtons,sizeof extra.mouseButtons);MemoryBarrier();InterlockedIncrement(&shared->pointerPolicySeq);
 auto&box=shared->pointer;box.cancelSerial=gameinput::pointerCancelSerial(hook);static uint32_t ack=0;
 uint32_t saleEnabled=0;
 if(featureFlags&(SellDrained|SellEnemy))saleEnabled|=pointerinput::SellDrainedInput;
 if(featureFlags&SellVehicles)saleEnabled|=pointerinput::SellVehicleInput;
 // Reuse the one existing input sample; do not generate native mouse events.
 uint8_t keyboard[256]{};uint32_t keySerials[256]{};
 bool wantsKeyOnly=false;for(unsigned i=0;i<pointerinput::MouseCount;++i)if(!extra.mouseButtons[i]){wantsKeyOnly=true;break;}
 const bool childTActive=inputReady&&extra.childControlExperiment&&!childdisplay::selected.empty()&&childdisplay::selectionMatch==commandMatch();
 uint16_t chords[256]{};uint32_t keyTimes[256]{};
 if(inputReady&&(wantsKeyOnly||childTActive))gameinput::keySnapshot(hook,keyboard,keySerials,chords,keyTimes);
 if(!childTActive||!childTReady||childTEpoch!=commandMatch()){childTPending=childTFirst=false;childTSerial=keySerials['T'];childTEpoch=commandMatch();childTReady=childTActive;}
 else if(childTSerial!=keySerials['T']){childTSerial=keySerials['T'];if(chords['T']=='T'&&DWORD(capturedNow-keyTimes['T'])<=150){childTPending=true;childTAt=keyTimes['T'];childTGlobal=childTFirst&&DWORD(childTAt-childTLast)<=keygesture::Window;childTFirst=!childTGlobal;childTLast=childTAt;}}
 pointerinput::MouseRoute keyboardRoutes[pointerinput::MouseCount+1]{};
 const int keyboardCount=keyOnly.resolve(keyboard,keySerials,extra.mouseButtons,bindings,saleEnabled,extra.allHotkeys,
   inputReady&&wantsKeyOnly,commandMatch(),settingsRevision,keyboardRoutes);
 if(ack!=box.ack){ack=box.ack;MemoryBarrier();
  if(box.intent.operation==pointerinput::C4Test){
   infantryEntryResultMatch=box.intent.match;
   infantryEntryResult=std::wstring(pointerinput::entryLabel((box.intent.bindings&pointerinput::EntrySabotage)?1:0))+L"：命令已入队 "+std::to_wstring(std::max(0,box.accepted))+L" 个";
   if(box.result==-8)infantryEntryResult+=L"；未点中建筑";
   else if(box.result==-4)infantryEntryResult+=L"；点击位置或对象已变化";
   else if(box.result==-7)infantryEntryResult+=L"；输入已过期或被新操作取消";
   else if(box.result<0)infantryEntryResult+=L"；提交未完成";
   else if(box.rejected)infantryEntryResult+=L"；跳过 "+std::to_wstring(box.rejected)+L" 个非己方有效步兵";
   notify(L"步兵强制进入建筑："+infantryEntryResult);
  }
  if(box.intent.operation==pointerinput::AirWaypoint)airway::capture(box.intent,box);
  const bool childOrderReceipt=box.intent.operation==pointerinput::ChildOrder||(box.intent.operation==pointerinput::ChildBox&&(box.intent.bindings&pointerinput::ChildNativeClick)&&(box.resolvedCell||box.resolvedTarget));
  // The mailbox is serialized: even if a newer physical click is queued,
  // the last committed selection remains authoritative until its own successor
  // is acknowledged. A newer click may be Move rather than a selection.
  if(pointerinput::childSelectionOperation(box.intent.operation)&&!childOrderReceipt){
   critical(L"child-selection op="+std::to_wstring(box.intent.operation)+L" result="+std::to_wstring(box.result)+L" accepted="+std::to_wstring(box.accepted)+L" prior="+std::to_wstring(childdisplay::selected.size())+L" nativeSources="+std::to_wstring(box.intent.count)+
    L" reject="+childcontrol::inputRejectName(box.result<0?box.sourceTokens[0]:0)+L" x="+std::to_wstring(box.intent.x)+L" y="+std::to_wstring(box.intent.y));
   if(box.result>0&&enabled&&extra.childControlExperiment&&box.intent.match==commandMatch()){
   childdisplay::capture(box);if(box.intent.operation!=pointerinput::ChildType){childTPending=childTFirst=false;}
  }}
  if(childOrderReceipt){critical(L"child-order frame="+std::to_wstring(box.intent.frame)+L" result="+std::to_wstring(box.result)+L" accepted="+std::to_wstring(box.accepted)+L" cell="+std::to_wstring(box.resolvedCell)+L" target="+std::to_wstring(box.resolvedTarget)+
    L" reject="+childcontrol::inputRejectName(box.result<0?box.sourceTokens[0]:0));if(box.result>0&&box.intent.match==commandMatch()&&box.intent.inputSerial==box.cancelSerial)childdisplay::order(box,incoming.frame);notify(box.result>0?L"已登记 "+std::to_wstring(box.accepted)+L" 个子单位的任务，等待原生事件执行。":L"子单位命令未登记，请重新指定对象。");}
  if(pointerMatches.active()){
   pointerMatches.accepted+=std::max(0,box.accepted);pointerMatches.rejected+=std::max(0,box.rejected);
   if(box.result==-7){pointerMatches.clear();notify(L"匹配组合已失效，未提交的操作已取消。");}
   else if(!pointerMatches.waiting()){notify(L"匹配组合已接收 "+std::to_wstring(pointerMatches.accepted)+L" 项；未接收 "+std::to_wstring(pointerMatches.rejected)+L" 项。");pointerMatches.clear();}
  }else if(box.intent.operation!=pointerinput::Cancel&&box.intent.operation!=pointerinput::FollowNative&&box.intent.operation!=pointerinput::AirWaypoint&&box.intent.operation!=pointerinput::C4Test&&!pointerinput::childSelectionOperation(box.intent.operation)&&box.intent.operation!=pointerinput::ChildOrder){
   if(box.result<0)notify(L"增强输入未提交：已失效、目标不支持或队列繁忙，请重新操作。");
   else notify(L"增强输入已接收 "+std::to_wstring(box.accepted)+L" 个；未接收 "+std::to_wstring(box.rejected)+L" 个。");
  }
 }
 if(box.request!=box.ack)return;
 if(pointerMatches.waiting()){
  if(DWORD(GetTickCount()-pointerMatches.capture.tick)>1500){pointerMatches.clear();notify(L"匹配组合已超时，未提交的操作已取消。");return;}
  // The previous cooperative request must be consumed, including retries,
  // before another mode can reuse the sole cooperative mailbox.
  if(shared->cooperativeRequest.serial!=pointerMatches.cooperativeBefore&&
     (shared->cooperativeRequest.serial!=cooperativeDelivered||shared->cooperativePlan!=shared->cooperativeAck||retryCooperative))return;
  pointerMatches.cooperativeBefore=shared->cooperativeRequest.serial;
  if(!viewportStable||viewport.generation!=pointerCaptureGeneration){pointerMatches.clear();return;}
  shared->pointerViewportGeneration=pointerCaptureGeneration;box.intent=pointerMatches.next();MemoryBarrier();InterlockedIncrement((volatile LONG*)&box.request);wakeGame();return;
 }
 const auto submitChild=[&](){
  if(!childPending||box.request!=box.ack)return false;
  childPending=false;
  if(!inputReady||pendingChildGeneration!=viewport.generation||pendingChild.match!=commandMatch()||pendingChild.inputSerial!=box.cancelSerial||DWORD(GetTickCount()-pendingChild.tick)>150)return false;
  shared->pointerViewportGeneration=pendingChildGeneration;box.intent=pendingChild;MemoryBarrier();InterlockedIncrement((volatile LONG*)&box.request);wakeGame();return true;
 };
 if(submitChild())return;
 if(childTPending){
  childTPending=false;
  if(childTActive&&DWORD(capturedNow-childTAt)<=150){
   pointerinput::Intent i{};i.operation=pointerinput::ChildType;i.bindings=childTGlobal?uint32_t(pointerinput::ChildTypeGlobal):0;i.tick=childTAt;i.match=commandMatch();i.inputSerial=box.cancelSerial;
   auto read=[](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);};uint32_t tactical=0;
   if(read(0xA83D4C,&i.house,4)&&i.house==childdisplay::selectionHouse&&read(0xA8ED84,&i.frame,4)&&read(0x887324,&tactical,4)&&tactical>=0x10000&&read(tactical+0xB0,&i.cameraX,4)&&read(tactical+0xB4,&i.cameraY,4)&&read(0x8A00A4,&i.width,4)&&read(0x8A00A8,&i.height,4)){
    shared->pointerViewportGeneration=viewport.generation;box.intent=i;MemoryBarrier();InterlockedIncrement((volatile LONG*)&box.request);wakeGame();return;
   }
  }
 }
 gameinput::PointerPress e{};DWORD dropped=0;
 const bool hasMouse=gameinput::takePointer(hook,e,dropped);
 if(dropped)notify(L"输入过密，部分增强请求未接收。");
 const bool keyboardOnly=!hasMouse&&keyboardCount>0;
 if(!hasMouse&&!keyboardOnly)return;
 if(keyboardOnly){
  DWORD hitPID=0;POINT hit{};RECT rect{};
  if(!GetCursorPos(&hit))return;GetWindowThreadProcessId(WindowFromPoint(hit),&hitPID);
  if(hitPID!=pid||!ScreenToClient(game,&hit)||!GetClientRect(game,&rect))return;
  if(hit.x<0||hit.y<0||hit.x>=rect.right||hit.y>=rect.bottom)return;
  e.tick=capturedNow;e.serial=box.cancelSerial;e.match=commandMatch();e.viewportGeneration=viewport.generation;
  e.point=hit;e.width=rect.right;e.height=rect.bottom;memcpy(e.keys,keyboard,sizeof e.keys);
 }
 if(!inputReady||e.viewportGeneration!=viewport.generation||e.serial!=box.cancelSerial||e.match!=commandMatch())return;
 // Resolve captured down-edge keys too: Runtime preview publication may follow this edge.
 if(!keyboardOnly&&middleinput::ownsPointer(e.operation==7?6:e.operation,runtimeGesturePolicy(),runtimeGestureEnabled(),e.keys))return;
 // The explicit unload command owns this same chord. A polled native D/S/X
 // cancellation arriving afterwards must not erase its passenger follow-up.
 if(e.operation==5&&hookSmartUnload&&LOBYTE(unloadKey)&&
    pointerinput::matchesHold(e.keys,unloadKey,pointerinput::Enhanced))return;
 if(!keyboardOnly){if(buildreserve::nativePointer(e)){leftCaptured=false;return;}if(captureOfflineToolClick(e,viewport)){leftCaptured=false;return;}airway::manual(e);}
 // Native Z planning owns the original click; do not append another feature.
 if((airway::native()||airpathpolicy::direct(snap.session,extra.nativeAirWaypoints&&!extra.airPathKey,extra.nativeAirNetwork))&&airway::held(e.keys)&&airway::selectedAircraft()){leftCaptured=false;return;}
 RECT client{};if(!GetClientRect(game,&client)||client.right!=e.width||client.bottom!=e.height)return;
 DWORD now=GetTickCount();if(!commandFresh(now)||!foregroundGame()||DWORD(now-e.tick)>150||snap.chat)return;
 static pointerinput::Intent in;in={};in.tick=e.tick;in.inputSerial=e.serial;in.match=e.match;
 pointerinput::MouseRoute routes[pointerinput::MouseCount+1]{};
 int routeCount=keyboardOnly?keyboardCount:pointerinput::resolveMouseMatches(e.keys,e.operation==7?6:e.operation,extra.mouseButtons,
  bindings,saleEnabled,extra.allHotkeys,routes);
 if(keyboardOnly)memcpy(routes,keyboardRoutes,size_t(keyboardCount)*sizeof(routes[0]));
 if(airway::active()&&!airway::ended&&airway::selectedAircraft()&&airway::held(e.keys)&&(e.operation==4||e.operation==6||e.operation==7)){routes[0]={pointerinput::AirWaypoint,e.operation==4?uint32_t(pointerinput::RightClick):uint32_t(pointerinput::LeftClick)};routeCount=1;}
 if(extra.c4Test&&extra.c4Mouse&&uint32_t(e.operation==7?6:e.operation)==extra.c4Mouse&&pointerinput::matchesHold(e.keys,extra.c4Key,pointerinput::Enhanced)){
  pointerinput::MouseRoute test{pointerinput::C4Test,pointerinput::PerFeatureMouse|(extra.c4Mode==1?uint32_t(pointerinput::EntrySabotage):0)|(extra.c4Mouse==4?uint32_t(pointerinput::RightClick):extra.c4Mouse==6?uint32_t(pointerinput::LeftClick):0)};
  if(extra.allHotkeys&&routeCount&&routes[0].operation!=pointerinput::FollowNative)routes[routeCount++]=test;else{routes[0]=test;routeCount=1;}
 }
 if(playertest::Available&&shared&&controlmode::proxyOrders(shared->controlAll)&&e.keys[VK_MENU]&&!e.keys[VK_CONTROL]&&(e.operation==7||e.operation==6||e.operation==4)){routes[0]={e.operation==4?pointerinput::PlayerOrder:pointerinput::PlayerSelect,(e.keys[VK_SHIFT]?uint32_t(pointerinput::Shift):0)};routeCount=1;}
 if(e.operation==7){normalChildArmed=false;leftCaptured=false;}
 const bool normalChild=extra.childControlExperiment&&!keyboardOnly&&!e.keys[VK_CONTROL]&&!e.keys[VK_MENU]&&(e.operation==7||e.operation==6||e.operation==4)&&routeCount==1&&routes[0].operation==pointerinput::FollowNative;
 if(!routeCount)return;in.operation=routes[0].operation;in.bindings=routes[0].bindings;
 if(in.operation==pointerinput::Sell&&!(in.bindings&pointerinput::Control))return;
 // Plain native clicks also carry mining hand-back, even when Auto CS is off.
 if(!keyboardOnly&&(e.keys[VK_CONTROL]||e.keys[VK_MENU]))for(int n=0;n<routeCount;++n)routes[n].bindings|=pointerinput::NativeForced;
 auto read=[](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);};
 uint32_t tactical=0,items=0;int count=0,frameAfter=0;uint32_t houseAfter=0;
 if(!read(0xA83D4C,&in.house,4)||in.house<0x10000||!read(0xA8ED84,&in.frame,4)||
    !read(0x887324,&tactical,4)||tactical<0x10000||!read(tactical+0xB0,&in.cameraX,4)||!read(tactical+0xB4,&in.cameraY,4)||
    !read(0x8A00A4,&in.width,4)||!read(0x8A00A8,&in.height,4)||in.width<=0||in.height<=0||in.width>32768||in.height>32768)return;
 in.x=int(int64_t(e.point.x)*in.width/e.width);in.y=int(int64_t(e.point.y)*in.height/e.height);
 // Observe normal left selection without stealing native orders or gestures.
 if(normalChild&&e.operation==7){normalChildStart=in;normalChildGeneration=e.viewportGeneration;normalChildArmed=true;}
 if(e.operation==6){
  if(normalChild&&normalChildArmed&&normalChildStart.match==in.match&&normalChildStart.house==in.house&&normalChildStart.inputSerial==in.inputSerial&&normalChildGeneration==e.viewportGeneration&&normalChildStart.width==in.width&&normalChildStart.height==in.height&&childcontrol::coherentGesture(normalChildStart.cameraX==in.cameraX&&normalChildStart.cameraY==in.cameraY,normalChildStart.x,normalChildStart.y,in.x,in.y)){
   pendingChild=in;pendingChild.operation=pointerinput::ChildBox;pendingChild.bindings=pointerinput::ChildNativeClick|(e.keys[VK_SHIFT]?uint32_t(pointerinput::Shift):0);pendingChild.sources[0]={uint32_t(normalChildStart.x),uint32_t(normalChildStart.y)};pendingChildGeneration=e.viewportGeneration;childPending=true;
  }
  normalChildArmed=false;
 }
 if(normalChild&&e.operation==4&&!e.keys[VK_SHIFT]&&!childdisplay::selected.empty()){
  pendingChild=in;pendingChild.operation=pointerinput::ChildClear;pendingChild.bindings=0;pendingChildGeneration=e.viewportGeneration;childPending=true;
 }
 bool selectionNeeded=false;for(int route=0;route<routeCount;++route)if(routes[route].operation!=pointerinput::Sell&&routes[route].operation!=pointerinput::PlayerSelect&&routes[route].operation!=pointerinput::ChildPick&&routes[route].operation!=pointerinput::ChildOrder&&routes[route].operation!=pointerinput::ChildBox)selectionNeeded=true;
 if(selectionNeeded&&e.operation==6&&(!leftCaptured||leftCapture.match!=in.match||leftCapture.inputSerial!=in.inputSerial)){submitChild();return;}
 if(selectionNeeded&&e.operation==6&&leftCaptured&&in.operation==pointerinput::FollowNative&&(std::abs(int64_t(in.x)-leftCapture.x)>5||std::abs(int64_t(in.y)-leftCapture.y)>5)){leftCaptured=false;submitChild();return;}
 if(selectionNeeded&&e.operation==6&&leftCaptured&&leftCapture.match==in.match&&leftCapture.inputSerial==in.inputSerial){
  in.count=leftCapture.count;memcpy(in.sources,leftCapture.sources,size_t(in.count)*sizeof(in.sources[0]));
  if(normalChild&&childPending&&pendingChild.operation==pointerinput::ChildBox&&
     pendingChild.bindings==pointerinput::ChildNativeClick&&pendingChild.tick==in.tick&&leftCapture.house==in.house&&
     nativeviewportprojection::contains(viewport.physical,normalChildStart.x,normalChildStart.y)){
   pendingChild.count=in.count;
   memcpy(pendingChild.sources,in.sources,size_t(in.count)*sizeof(in.sources[0]));
  }
 }
 else if(selectionNeeded){
  if(!read(0xA8ECB8+16,&count,4)||count<0||count>pointerinput::MaxSources||!read(0xA8ECB8+4,&items,4))return;
  for(int i=0;i<count;++i){auto&src=in.sources[in.count];uint32_t owner=0;
   if(!read(items+i*4,&src.pointer,4)||src.pointer<0x10000||!read(src.pointer+0x10,&src.id,4)||!src.id||!read(src.pointer+0x21C,&owner,4))return;
   if(owner==in.house||in.operation==pointerinput::PlayerOrder)++in.count;
  }
  if(!in.count){bool sale=false;for(int j=0;j<routeCount;++j)sale|=routes[j].operation==pointerinput::Sell;if(!sale){submitChild();return;}}
 }
 int cameraX=0,cameraY=0;
 // The multi-read Host capture may span dozens of fast logic frames.
 // Validity is bounded by wall time, House, camera and pointer serial.
 if(!read(0xA8ED84,&frameAfter,4)||frameAfter<in.frame||
    !read(0xA83D4C,&houseAfter,4)||houseAfter!=in.house||
    !read(tactical+0xB0,&cameraX,4)||!read(tactical+0xB4,&cameraY,4)||cameraX!=in.cameraX||cameraY!=in.cameraY||DWORD(GetTickCount()-in.tick)>150)return;
 if(e.operation==7&&in.operation==pointerinput::PlayerSelect)return;
 if(e.operation==7){leftCapture=in;leftCaptured=true;return;}
 if(e.operation==6)leftCaptured=false;
 pointerCaptureGeneration=e.viewportGeneration;pointerMatches.begin(in,routes,routeCount,settingsRevision);pointerMatches.cooperativeBefore=shared->cooperativeRequest.serial;
 shared->pointerViewportGeneration=pointerCaptureGeneration;box.intent=pointerMatches.next();MemoryBarrier();InterlockedIncrement((volatile LONG*)&box.request);wakeGame();
}



