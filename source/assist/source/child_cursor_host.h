#pragma once
// Publish only a small coordinate request; no world graph or command mailbox.
static bool serviceChildCursor(const uint8_t*keys){
 using namespace commandcursor;
 if(!extra.childControlExperiment||!shared||!readonly::commands(shared)||shared->viewZoomBusy||
    keys[VK_CONTROL]||keys[VK_MENU]||keys[VK_SHIFT]||keys[VK_LBUTTON]||keys[VK_RBUTTON])return false;
 const auto match=commandMatch();
 worldframe::ViewportFrame viewport{};
 if(!match||!externalReader.displayViewport(match,viewport)||!viewport.display.visible()||
    !viewport.view.valid()||!nativeviewhost::stable(shared,viewport.view.transform))return false;
 const auto&view=viewport.view;
 POINT screen{},client{};RECT rect{};DWORD targetPID=0;
 if(!GetCursorPos(&screen)||!GetClientRect(game,&rect)||rect.right<=0||rect.bottom<=0)return false;
 GetWindowThreadProcessId(WindowFromPoint(screen),&targetPID);client=screen;
 if(targetPID!=pid||!ScreenToClient(game,&client)||client.x<0||client.y<0||client.x>=rect.right||client.y>=rect.bottom)return false;
 offlinetools::Point p{};
 p.house=view.house;p.frame=view.frame;p.cameraX=view.cameraX;p.cameraY=view.cameraY;
 p.width=view.screenW;p.height=view.screenH;
 p.match=match;p.generation=view.transform.generation;p.tick=GetTickCount();
 p.x=int(int64_t(client.x)*p.width/rect.right);p.y=int(int64_t(client.y)*p.height/rect.bottom);
 if(!nativeviewportprojection::contains(view.physical(),p.x,p.y))return false;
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
