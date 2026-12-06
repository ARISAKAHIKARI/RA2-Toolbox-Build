#include "native_hotkeys.h"
namespace nativekeyhost {
static nativekeys::Cache cache;static uint32_t lastPID=0,lastMatch=0;static bool wasForeground=false;
static const nativekeys::Bindings& current(){
 // Only foreground input consumes these bindings. Reading the entire native
 // hotkey table on a background service tick can cost hundreds of RPM calls.
 if(!foregroundGame()){wasForeground=false;static const nativekeys::Bindings inactive{};return inactive;}
 const DWORD now=GetTickCount();const auto match=commandMatch();
 if(!wasForeground||lastPID!=pid||lastMatch!=match){cache.invalidate();lastPID=pid;lastMatch=match;wasForeground=true;}
 return cache.refresh([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);},now);
}
static void down(uint8_t(&keys)[256]){gameinput::keySnapshot(hook,keys);}
}
