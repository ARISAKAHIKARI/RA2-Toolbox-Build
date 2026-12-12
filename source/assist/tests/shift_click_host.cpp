// Exercise production input polling and the resource-read gate; only Win32
// input and the external reader are controlled, not a real game window.
#include "../../external_reader/source/display_state.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <cwctype>
#include <cstdio>
using DWORD=uint32_t;using HANDLE=void*;
static HANDLE INVALID_HANDLE_VALUE=reinterpret_cast<HANDLE>(intptr_t(-1));
constexpr DWORD TH32CS_SNAPMODULE=8,TH32CS_SNAPMODULE32=16;
struct MODULEENTRY32W {size_t dwSize;wchar_t szModule[256];};
struct POINT {int x=790,y=300;};
struct RECT {int left=0,top=0,right=800,bottom=600;};
constexpr int VK_LBUTTON=1,VK_RBUTTON=2,VK_MBUTTON=4,VK_XBUTTON1=5,VK_XBUTTON2=6,VK_SHIFT=16,VK_CONTROL=17,VK_MENU=18;
static bool keyDown[256]{};
static uint32_t tick=1000,pid=21;
static int calls=0,pairs=0;
static bool enabled=true,shiftClickEnabled=true,foreground=true,displayVisible=true;
struct {bool chat=false;}snap;
static int shiftClickMode=1,shiftSidebarWidth=160,shiftSidebarTop=200,shiftClickGap=0,game=0;
static uint32_t GetTickCount(){return tick;}
static unsigned GetAsyncKeyState(int key){return keyDown[key]?0x8000u:0;}
static void GetCursorPos(POINT*p){*p=POINT{};}
static bool foregroundGame(){return foreground;}
static HANDLE CreateToolhelp32Snapshot(DWORD,DWORD){return INVALID_HANDLE_VALUE;}
static bool Module32FirstW(HANDLE,MODULEENTRY32W*){return false;}
static bool Module32NextW(HANDLE,MODULEENTRY32W*){return false;}
static void CloseHandle(HANDLE){}
static bool GetClientRect(int,RECT*out){*out=RECT{};return true;}
static bool ScreenToClient(int,POINT*){return true;}
static void critical(const std::wstring&){}
struct Reader {
 bool readFresh(uint32_t p,void*out,size_t n){
  ++calls;std::memset(out,0,n);
  if(p==0xA8E378&&n==1){*static_cast<uint8_t*>(out)=displayVisible?1:0;return true;}
  if(p==0xA8ED8C&&n==24)return true;
  if((p==0x8A00A4||p==0x8A00A8)&&n==4){int v=p==0x8A00A4?800:600;std::memcpy(out,&v,4);return true;}
  assert(false);return false;
 }
}externalReader;
namespace gameinput {struct Sent{int sent=2,error=0;};static Sent clickPair(int,uint32_t){++pairs;return {};}}
#include "../source/shift_click_host.h"
int main(){
 auto poll=[](unsigned n=1){while(n--){shiftClickTick();tick+=4;}};
 poll(1000);assert(calls==0&&pairs==0);
 keyDown[VK_SHIFT]=keyDown[VK_CONTROL]=true;poll(100);assert(calls==0);
 keyDown[VK_CONTROL]=false;keyDown[VK_MENU]=true;poll(100);assert(calls==0);
 keyDown[VK_MENU]=false;poll();assert(calls==4);
 keyDown[VK_LBUTTON]=true;poll();keyDown[VK_LBUTTON]=false;poll();assert(pairs==4&&calls==4);
 keyDown[VK_SHIFT]=false;poll(1000);assert(calls==4&&pairs==4);
 // A fresh eligible press must check the new display before it can arm.
 displayVisible=false;keyDown[VK_SHIFT]=keyDown[VK_LBUTTON]=true;poll();
 keyDown[VK_LBUTTON]=false;poll();assert(pairs==4&&calls==8);
 displayVisible=true;++pid;poll();assert(calls==12);
 keyDown[VK_LBUTTON]=true;poll();keyDown[VK_LBUTTON]=false;poll();assert(pairs==8);
 foreground=false;poll(100);assert(calls==12&&pairs==8);
 std::puts("PASS idle/modified/unfocused Shift5 has zero RPM; eligible press reads current UI, four extra clicks, PID rebind and hidden gate");
}
