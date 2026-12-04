// Enter is shown only for a compatible hovered destination with free capacity.
// It uses the same key resolver, feature switches and type filters as clicks.
#include "../../external_reader/source/shared_scene.h"
#include <optional>
static void serviceCommandCursorHint(const std::optional<external::display::State>& inputDisplay={}){
 using namespace commandcursor;
 if(!enabled||!shared||!commandFresh(GetTickCount())||!foregroundGame()||incoming.chat){clear();return;}
 if(formationInputOwns()||runtimeMiddleOwnsNow()){clear();return;}
 auto freshRead=[](uint32_t at,void*p,size_t n){return external::radar::liveRead(externalReader,at,p,n);};
 if(!(inputDisplay?*inputDisplay:external::display::inspectLive(freshRead)).visible()){clear();return;}
 if(serviceOfflineToolCursor())return;
 uint8_t keys[256]{};gameinput::keySnapshot(hook,keys);
 if(serviceChildCursor(keys))return;
 const uint32_t featureFlags=flags();uint32_t allowed=0;
 if(featureFlags&AdvancedInput)allowed|=pointerinput::Advanced;
 if(featureFlags&MagnetronInput)allowed|=pointerinput::Magnetron;
 if(featureFlags&CustomCS)allowed|=pointerinput::CS;
 if(featureFlags&AdvancedEnter)allowed|=pointerinput::Enter;
 if(featureFlags&AircraftSpread)allowed|=pointerinput::AirFirst|pointerinput::AirSecond;
 if(featureFlags&DiskPrimary)allowed|=256;
 const uint32_t holds[]={advancedKey,magnetronKey,csHoldKey,extra.enterKey,extra.airKey1,extra.airKey2,extra.diskKey};
 const uint32_t bits[]={pointerinput::Advanced,pointerinput::Magnetron,pointerinput::CS,pointerinput::Enter,pointerinput::AirFirst,pointerinput::AirSecond,256};
 uint32_t held=0;for(int n=0;n<7;++n){
  if(!extra.mouseButtons[n]||!(holds[n]&255))allowed&=~bits[n];
  if((allowed&bits[n])&&pointerinput::matchesHold(keys,holds[n],pointerinput::Enhanced))held|=bits[n];
 }
 // Mouse-only configurations do not leave a permanent special cursor.
 if(!held||keys[27]||((featureFlags&NativeAirWaypoints)&&airway::held(keys))){clear();return;}
 allowed&=held;
 static external::ReadSession previewReader;
 static uint32_t scanAt=0,scanPid=0,scanMatch=0,scanKeys=0,scanRevision=0;
 const uint32_t now=GetTickCount();
 if(scanAt&&scanPid==pid&&scanMatch==commandMatch()&&scanKeys==held&&scanRevision==settingsRevision&&uint32_t(now-scanAt)<32)return;
 scanAt=now;scanPid=pid;scanMatch=commandMatch();scanKeys=held;scanRevision=settingsRevision;
 if((previewReader.pid()!=pid||previewReader.generation()!=externalReader.generation())&&!previewReader.open(pid)){clear();return;}
 previewReader.begin();
 const uint32_t demand=worldframe::Resources|
   ((allowed&(pointerinput::Advanced|pointerinput::CS|pointerinput::Magnetron))?worldframe::HostVisualCombat:0)|
   ((allowed&pointerinput::Enter)?worldframe::HostVisualPassengers:0);
 external::radar::FrameScope worldScope(previewReader,commandMatch(),{},demand);if(!worldScope)return;
 auto read=[&](uint32_t at,void*p,size_t n){return previewReader.read(at,p,n);};
 auto input=[&](uint32_t at,void*p,size_t n){return external::radar::liveRead(previewReader,at,p,n);};
 external::GameView<decltype(read)> view(read);
 external::GameView<decltype(input)> uiView(input);
 uint32_t house=view.template get<uint32_t>(0xA83D4C);int frame=view.template get<int>(0xA8ED84,-1);
 // Native placement and native UI modes always retain their own cursor.
 uint8_t tools[5]{};
 if(house<0x10000||frame<0)return;
 if(!input(0x87F7E8+0x11B0,tools,sizeof tools)||tools[0]||tools[1]||tools[2]||tools[3]||tools[4]){clear();return;}
 uint32_t eligible=0,enterTarget=0;
 external::EntryCapacity enterCapacity{};
 if(allowed&pointerinput::Enter)for(uint32_t q:view.vec(0xA8EC78)){
  if(!view.live(q))continue;
  uint32_t qt=view.type(q,view.kind(q));char id[24]{};
  if(!qt||!read(qt+0x24,id,23)||!featuretypes::allowed(featureTypes,featuretypes::EnterTarget,id))continue;
  auto capacity=view.capacity(q);if(capacity.maximum<=capacity.used)continue;
  // Hover is an input fact. Only actual capacity candidates need this small
  // live flag/identity check; no world object is reacquired for the hint.
  uint8_t hovered=0;uint32_t identity=0;if(!input(q+0x431,&hovered,1))return;
  if(hovered&&input(q+0x10,&identity,4)&&identity==view.template get<uint32_t>(q+0x10)){enterTarget=q;enterCapacity=capacity;break;}
 }

 std::vector<uint32_t>selected,selectedAfter;if(!uiView.vecChecked(0xA8ECB8,selected,pointerinput::MaxSources))return;
 for(uint32_t p:selected){
  uint32_t liveID=0;if(!input(p+0x10,&liveID,4))return;if(!liveID||liveID!=view.template get<uint32_t>(p+0x10))continue;
  if(!view.live(p)||view.template get<uint32_t>(p+0x21C)!=house||view.template get<uint8_t>(p+0x1C8)||view.template get<uint32_t>(p+0x11C))continue;
  int k=view.kind(p);uint32_t t=view.type(p,k);char id[24]{};
  if(!t||!read(t+0x24,id,23))continue;
  auto accepts=[&](int f){return featuretypes::allowed(featureTypes,f,id);};
  if(k==0||(k==2&&(view.template get<uint8_t>(p+0x134)||view.template get<int>(p+0x94)==3||view.template get<uint8_t>(p+0x84)||view.template get<uint8_t>(p+0x8D)))){
   if(accepts(featuretypes::Aircraft))eligible|=pointerinput::AirFirst|pointerinput::AirSecond;
  }
  if((eligible&allowed)==allowed)break;
  if(k!=1&&k!=2)continue;
  planner::Actor combat{};
  if(allowed&(pointerinput::Advanced|pointerinput::CS|pointerinput::Magnetron))combat=view.combat(p,frame,true);
  bool armed=combat.weapons[0].range>0||combat.weapons[1].range>0;
  if(armed&&accepts(featuretypes::AdvancedAttack))eligible|=pointerinput::Advanced;
  if(armed)eligible|=pointerinput::CS;
  if(armed&&accepts(featuretypes::Magnetron)&&((combat.weapons[0].flags|combat.weapons[1].flags)&planner::LocomotorWeapon))eligible|=pointerinput::Magnetron;
  if(enterTarget&&accepts(featuretypes::EnterSource)&&view.entryCompatible(p,enterTarget,house,&enterCapacity)&&
     view.entrySlots(p,enterCapacity)<=enterCapacity.maximum-enterCapacity.used)eligible|=pointerinput::Enter;
  if(k==2&&accepts(featuretypes::Disk)&&oreconfig::equal(id,"DISK"))eligible|=256;
  if((eligible&allowed)==allowed)break;
 }
 pointerinput::Bindings c{advancedKey,magnetronKey,csHoldKey,extra.enterKey,extra.airKey1,extra.airKey2,extra.diskKey,extra.sellKey,allowed&eligible};
 auto resolved=pointerinput::resolveBindings(keys,pointerinput::Enhanced,c);
 Mode mode=commandcursor::None;uint32_t binding=0;
 if(resolved&pointerinput::AirSecond){mode=AirSecond;binding=extra.airKey2;}
 else if(resolved&pointerinput::AirFirst){mode=AirFirst;binding=extra.airKey1;}
 else if(resolved&pointerinput::Magnetron){mode=Magnetron;binding=magnetronKey;}
 else if(resolved&pointerinput::Advanced){mode=Advanced;binding=advancedKey;}
 else if(resolved&pointerinput::CS){mode=CS;binding=csHoldKey;}
 else if(resolved&pointerinput::Enter){mode=Enter;binding=extra.enterKey;}
 else if(resolved&pointerinput::Control){mode=Disk;binding=extra.diskKey;}
 uint32_t liveHouse=0;int liveFrame=-1;
 if(!external::radar::completeFrame(previewReader)||!input(0xA83D4C,&liveHouse,4)||!input(0xA8ED84,&liveFrame,4)||
    !uiView.vecChecked(0xA8ECB8,selectedAfter,pointerinput::MaxSources)||selected!=selectedAfter)return;
 if(liveHouse!=house||liveFrame<frame){clear();return;}
 if(auto source=external::radar::sourceFrame(previewReader)){
  uint32_t scenario=0,cells=0;if(!input(0xA8B230,&scenario,4)||!input(0x87F7E8+0x13C,&cells,4))return;
  if(scenario!=source->key.scenario||cells!=source->key.cells){clear();return;}
  if(liveFrame!=frame&&uint32_t(GetTickCount()-source->key.tick)>150)return;
 }
 publish({pid,commandMatch(),GetTickCount(),binding,mode});
}
