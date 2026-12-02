#pragma once
// Publish only a small coordinate request; no world graph or command mailbox.
static bool serviceChildCursor(const uint8_t*keys){
 using namespace commandcursor;
 if(!extra.childControlExperiment||!shared||!readonly::commands(shared)||shared->viewZoomBusy||
    keys[VK_CONTROL]||keys[VK_MENU]||keys[VK_SHIFT]||keys[VK_LBUTTON]||keys[VK_RBUTTON])return false;
 auto read=[](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);};
 int nativeCount=-1;uint8_t tools[5]{};
 if(!read(0xA8ECB8+16,&nativeCount,4)||nativeCount!=0||!read(0x87F7E8+0x11B0,tools,sizeof tools)||
    tools[0]||tools[1]||tools[2]||tools[3]||tools[4])return false;
 POINT screen{},client{};RECT rect{};nativeviewhost::Transform view{};DWORD targetPID=0;
 if(!GetCursorPos(&screen)||!GetClientRect(game,&rect)||rect.right<=0||rect.bottom<=0||!nativeviewhost::sampleTransform(shared,view))return false;
 GetWindowThreadProcessId(WindowFromPoint(screen),&targetPID);client=screen;
 if(targetPID!=pid||!ScreenToClient(game,&client)||client.x<0||client.y<0||client.x>=rect.right||client.y>=rect.bottom)return false;
 offlinetools::Point p{};uint32_t tactical=0;
 if(!read(0xA83D4C,&p.house,4)||p.house<0x10000||!read(0xA8ED84,&p.frame,4)||p.frame<0||
    !read(0x887324,&tactical,4)||tactical<0x10000||!read(tactical+0xB0,&p.cameraX,4)||!read(tactical+0xB4,&p.cameraY,4)||
    !read(0x8A00A4,&p.width,4)||!read(0x8A00A8,&p.height,4)||p.width<=0||p.height<=0)return false;
 p.match=commandMatch();p.generation=view.generation;p.tick=GetTickCount();
 p.x=int(int64_t(client.x)*p.width/rect.right);p.y=int(int64_t(client.y)*p.height/rect.bottom);
 if(!p.match||!nativeviewportprojection::contains(view.physical,p.x,p.y))return false;
 static offlinetools::Point previous{};static uint32_t previousPid=0;static DWORD submitted=0;
 const DWORD now=p.tick;
 // Motion updates at up to 125 Hz; a stationary cursor only refreshes
 // its short-lived read-only hint at 32 ms. No extra world graph capture.
 if(previousPid!=pid||!submitted||DWORD(now-submitted)>=8){
  if(previousPid!=pid||!offlinetools::samePoint(previous,p)||DWORD(now-submitted)>=32){
   previous=p;previousPid=pid;submitted=now;
   InterlockedIncrement(&shared->childCursorPointSeq);shared->childCursorPoint=p;MemoryBarrier();InterlockedIncrement(&shared->childCursorPointSeq);
  }
 }
 const long seq=shared->childCursorHintSeq;if(seq&1)return false;MemoryBarrier();
 const auto h=shared->childCursorHintPoint;const int definition=shared->childCursorHintDefinition;MemoryBarrier();
 if(seq!=shared->childCursorHintSeq||!offlinetools::samePoint(h,p)||p.frame<h.frame||DWORD(now-h.tick)>100)return false;
 const commandcursor::Mode mode=definition==17?commandcursor::ChildSelect:definition==18?commandcursor::ChildMove:definition==19?commandcursor::ChildDenied:definition==20?commandcursor::ChildAttack:commandcursor::None;
 if(mode==commandcursor::None)return false;
 publish({pid,p.match,h.tick,0,mode,screen.x,screen.y});return true;
}
