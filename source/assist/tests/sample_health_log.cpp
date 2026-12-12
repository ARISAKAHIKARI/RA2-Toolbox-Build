#include "../source/sample_health_log.h"
#include <cassert>
#include <cstdio>
using namespace assist::samplinglog;
int main(){
 Monitor monitor;Input input{};Summary s;
 input.pid=42;input.match=1;input.tick=100;input.serial=1;input.controlFrame=input.sampleFrame=100;
 assert(!monitor.observe(input,s));
 input.tick+=5000;input.serial+=298;input.controlFrame+=300;input.sampleFrame=input.controlFrame+1;
 assert(monitor.observe(input,s)&&!s.starved&&s.lastFrameLag==0&&s.sampleAheadFrames==1&&s.maxFrameLag==0);
 input.tick+=5000;input.controlFrame=input.sampleFrame;
 // No logic or sample changes in a paused game.
 input.tick+=5000;assert(monitor.observe(input,s)&&!s.starved&&s.lastPublicationObservedAgoMs==10000);
 input.tick+=5000;assert(monitor.observe(input,s)&&!s.starved&&s.lastPublicationObservedAgoMs==15000);
 // A live progressing game with a genuine stale sample still fails.
 input.tick+=5000;input.controlFrame+=2;
 assert(monitor.observe(input,s)&&s.starved&&s.lastFrameLag==2);
 input.tick+=5000;input.controlFrame+=5;
 assert(monitor.observe(input,s)&&s.starved&&s.lastFrameLag==7);
 input.tick+=5000;input.sampleFrame=input.controlFrame;++input.serial;
 assert(monitor.observe(input,s)&&!s.starved&&s.lastPublicationObservedAgoMs==0);
 ++input.match;input.tick+=1;input.serial=0;input.sampleFrame=-1;
 assert(!monitor.observe(input,s));input.tick+=5000;
 assert(monitor.observe(input,s)&&s.starved&&!s.sampleEverSeen&&s.lastFrameLag<0);
 std::puts("PASS independent sample/control publication skew, pause age, real stale/missing sample, match reset");
}
