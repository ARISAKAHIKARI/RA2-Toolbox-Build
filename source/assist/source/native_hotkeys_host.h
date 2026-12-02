#include "native_hotkeys.h"
namespace nativekeyhost {
static nativekeys::Bindings bindings;static uint32_t lastPID=0,lastMatch=0;static DWORD sampled=0;
static const nativekeys::Bindings& current(){
 // Only foreground input consumes these bindings. Reading the entire native
 // hotkey table on a background service tick can cost hundreds of RPM calls.
 if(!foregroundGame()){static const nativekeys::Bindings inactive{};return inactive;}
 const DWORD now=GetTickCount();
 if(lastPID!=pid||lastMatch!=commandMatch()||!sampled||DWORD(now-sampled)>=250){lastPID=pid;lastMatch=commandMatch();sampled=now;bindings=nativekeys::load([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);});}
 return bindings;
}
static void down(uint8_t(&keys)[256]){gameinput::keySnapshot(hook,keys);}
}
