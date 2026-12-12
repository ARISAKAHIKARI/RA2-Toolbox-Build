#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "overlay_dpi.h"
namespace overlaydpi {
// Query the DPI corresponding to the coordinate domain of the calling UI
// thread. In a system/unaware domain Windows virtualizes the window already;
// use that domain's DPI, not the target monitor's physical DPI a second time.
// Never query the foreign game HWND (an unaware game reports 96 on a 200% screen).
inline Scale at(POINT anchor,HWND overlay=nullptr){
 const auto user=GetModuleHandleW(L"user32.dll");
 using ContextFn=HANDLE(WINAPI*)();using AwarenessFn=int(WINAPI*)(HANDLE);
 using SystemDpiFn=UINT(WINAPI*)();using WindowDpiFn=UINT(WINAPI*)(HWND);
 using MonitorDpiFn=HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*);
 static const auto context=reinterpret_cast<ContextFn>(GetProcAddress(user,"GetThreadDpiAwarenessContext"));
 static const auto awareness=reinterpret_cast<AwarenessFn>(GetProcAddress(user,"GetAwarenessFromDpiAwarenessContext"));
 static const auto systemDpi=reinterpret_cast<SystemDpiFn>(GetProcAddress(user,"GetDpiForSystem"));
 static const auto windowDpi=reinterpret_cast<WindowDpiFn>(GetProcAddress(user,"GetDpiForWindow"));
 const int domain=context&&awareness?awareness(context()):-1;
 if(domain==0)return {};
 if(domain!=1){
  const HMONITOR monitor=MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST);
  // An existing overlay on the destination monitor is authoritative.
  if(windowDpi&&overlay&&MonitorFromWindow(overlay,MONITOR_DEFAULTTONEAREST)==monitor){
   const UINT dpi=windowDpi(overlay);if(dpi)return {dpi,dpi};
  }
  static const auto shcore=LoadLibraryW(L"shcore.dll");
  static const auto monitorDpi=shcore?reinterpret_cast<MonitorDpiFn>(GetProcAddress(shcore,"GetDpiForMonitor")):nullptr;
  UINT dx=96,dy=96;if(monitor&&monitorDpi&&SUCCEEDED(monitorDpi(monitor,0,&dx,&dy)))return {dx,dy};
 }
 if(systemDpi){const UINT dpi=systemDpi();if(dpi)return {dpi,dpi};}
 if(HDC dc=GetDC(nullptr)){
  const Scale dpi{unsigned(GetDeviceCaps(dc,LOGPIXELSX)),unsigned(GetDeviceCaps(dc,LOGPIXELSY))};ReleaseDC(nullptr,dc);return dpi;
 }
 return {};
}
}
