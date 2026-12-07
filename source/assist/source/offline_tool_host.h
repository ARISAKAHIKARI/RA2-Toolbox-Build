// Host publishes a small coordinate request, not a world graph. A reply is
// visual feedback only; the physical click and game thread revalidate it.
static bool offlineToolPoint(offlinetools::Point&out,POINT clientPoint,int clientW,int clientH,uint32_t generation,offlinetools::Mode mode){
 if(!shared||!offlinetools::supportedSession(snap.session)||!mode||!(shared->offlineToolMask&uint32_t(mode))||clientW<=0||clientH<=0)return false;
 auto read=[](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);};
 uint32_t tactical=0;
 if(offlinetools::current(read)!=mode||!offlinetools::denied(mode,read)||
    !read(0xA83D4C,&out.house,4)||out.house<0x10000||!read(0xA8ED84,&out.frame,4)||out.frame<0||
    !read(0x887324,&tactical,4)||tactical<0x10000||!read(tactical+0xB0,&out.cameraX,4)||!read(tactical+0xB4,&out.cameraY,4)||
    !read(0x8A00A4,&out.width,4)||!read(0x8A00A8,&out.height,4)||out.width<=0||out.height<=0||out.width>32768||out.height>32768)return false;
 if(clientPoint.x<0||clientPoint.y<0||clientPoint.x>=clientW||clientPoint.y>=clientH)return false;
 out.x=int(int64_t(clientPoint.x)*out.width/clientW);out.y=int(int64_t(clientPoint.y)*out.height/clientH);
 out.match=commandMatch();out.generation=generation;out.tool=mode;out.tick=GetTickCount();return out.match!=0;
}
static bool offlineToolHint(const offlinetools::Point&p,offlinetools::Hint&h){
 if(!shared)return false;const auto seq=shared->offlineToolHintSeq;if(seq&1)return false;
 MemoryBarrier();h=shared->offlineToolHint;MemoryBarrier();
 return seq==shared->offlineToolHintSeq&&offlinetools::usable(h,p,GetTickCount());
}
static bool serviceOfflineToolCursor(){
 if(!shared||!shared->offlineToolMask||!offlinetools::supportedSession(snap.session))return false;
 // The passive preview consumes the same Runtime-owned viewport publication
 // as the child cursor. Native tool clicks keep offlineToolPoint's live checks.
 const uint32_t match=commandMatch();worldframe::ViewportFrame viewport{};
 if(!match||!externalReader.displayViewport(match,viewport)||!viewport.offlineToolsReadable||
    !offlinetools::supportedSession(viewport.world.session))return false;
 const auto mode=offlinetools::mode(viewport.offlineTools);if(!mode)return false;
 auto clear=[](){commandcursor::clear();return true;};
 const auto&view=viewport.view;
 if(!readonly::commands(shared)||shared->viewZoomBusy||!(shared->offlineToolMask&uint32_t(mode))||
    !viewport.display.visible()||!view.valid()||!nativeviewhost::stable(shared,view.transform)||
    !viewport.offlineCursorReadable||(viewport.offlineCursorState[0]&255)>1||
    viewport.offlineCursorState[1]!=uint32_t(offlinetools::rejectedCursor(mode)))return clear();
 POINT screen{},client{};RECT r{};DWORD targetPid=0;
 if(!GetCursorPos(&screen)||!GetClientRect(game,&r)||r.right<=0||r.bottom<=0)return clear();
 GetWindowThreadProcessId(WindowFromPoint(screen),&targetPid);if(targetPid!=pid)return clear();
 client=screen;if(!ScreenToClient(game,&client)||client.x<0||client.y<0||client.x>=r.right||client.y>=r.bottom)return clear();
 offlinetools::Point p{};p.match=match;p.house=view.house;p.frame=view.frame;
 p.cameraX=view.cameraX;p.cameraY=view.cameraY;p.width=view.screenW;p.height=view.screenH;
 p.generation=view.transform.generation;p.tool=mode;p.tick=GetTickCount();
 p.x=int(int64_t(client.x)*p.width/r.right);p.y=int(int64_t(client.y)*p.height/r.bottom);
 static offlinetools::Point last{};static DWORD submitted=0;
 const auto now=GetTickCount();
 if(!offlinetools::samePoint(last,p)||DWORD(now-submitted)>=32){
  if(!submitted||DWORD(now-submitted)>=16){last=p;submitted=now;
   InterlockedIncrement(&shared->offlineToolPointSeq);shared->offlineToolPoint=p;MemoryBarrier();InterlockedIncrement(&shared->offlineToolPointSeq);}
 }
 offlinetools::Hint h{};
 if(!offlineToolHint(p,h))return clear();
 commandcursor::publish({pid,p.match,now,0,mode==offlinetools::Repair?commandcursor::OfflineRepair:commandcursor::OfflineSell,screen.x,screen.y});
 return true;
}
// Consume only a real left down/up pair matching the same validated hover
// target and camera. Native input is never swallowed by this feature.
static bool captureOfflineToolClick(const gameinput::PointerPress&e,const nativeviewhost::Transform&viewport){
 static offlinetools::Point down{};static offlinetools::Hint target{};static uint32_t serial=0,revision=0;static bool armed=false;
 if(!shared||!shared->offlineToolMask||!offlinetools::supportedSession(snap.session)){armed=false;return false;}
 auto read=[](uint32_t at,void*p,size_t n){return externalReader.readFresh(at,p,n);};
 const auto mode=offlinetools::current(read);
 if(!mode){armed=false;return false;}
 if(e.operation!=6&&e.operation!=7){armed=false;return true;}
 if(!(shared->offlineToolMask&uint32_t(mode))){armed=false;return true;}
 offlinetools::Point p{};offlinetools::Hint h{};
 const bool valid=!e.keys[16]&&!e.keys[17]&&!e.keys[18]&&offlineToolPoint(p,e.point,e.width,e.height,viewport.generation,mode)&&offlineToolHint(p,h);
 if(e.operation==7){armed=valid;down=p;target=h;serial=e.serial;revision=settingsRevision;return true;}
 const bool pair=armed&&valid&&serial==e.serial&&revision==settingsRevision&&offlinetools::samePoint(down,p)&&
  DWORD(p.tick-down.tick)<=1000&&target.pointer==h.pointer&&target.id==h.id;
 armed=false;if(!pair)return true;
 auto&box=shared->pointer;if(box.request!=box.ack)return true;
 pointerinput::Intent i{};i.tick=e.tick;i.inputSerial=e.serial;i.match=p.match;i.house=p.house;i.frame=p.frame;
 i.operation=mode==offlinetools::Repair?pointerinput::OfflineRepair:pointerinput::OfflineSell;i.bindings=pointerinput::LeftClick;
 i.x=p.x;i.y=p.y;i.width=p.width;i.height=p.height;i.cameraX=p.cameraX;i.cameraY=p.cameraY;i.count=1;i.sources[0]={h.id,h.pointer};
 shared->pointerViewportGeneration=viewport.generation;box.intent=i;MemoryBarrier();InterlockedIncrement((volatile LONG*)&box.request);wakeGame();return true;
}
