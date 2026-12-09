#pragma once
#include <windows.h>
// v1.3.0: per-thread native cursor, post-WM_SETCURSOR repair, menu suspend.
// The new mapping name and magic prevent reusing an older Hook DLL.
constexpr DWORD MAGIC=0x4355523D;
constexpr int NATIVE_MAX_DIM=256;
constexpr unsigned RESOURCE_MAX_BYTES=4*1024*1024;
// Runtime publishes text copied from the native hover callback, never a game pointer.
struct TooltipPacket {DWORD tick=0,id=0;LONG x=0,y=0,positionValid=0;DWORD color=0x00ffff;wchar_t text[256]{};};
struct Shared {
 DWORD magic,pid,owner;
 volatile LONG command,state,error;
 volatile DWORD heartbeat;
 volatile LONG observedRef,hiddenRef,rehideCount,lastRehideReason;
 // Produced ONLY by the game-thread bridge (no cross-process VM_READ needed).
 volatile LONG sampleSeq,sampledGameW,sampledGameH;
 volatile LONG sampledFrame,sampledFirst,sampledCount,sampledTick,sampledHotX,sampledHotY;
 volatile LONG sampleAttempts,sampleSuccess,sampleReadError;
 volatile LONG sampleIntervalMs,nativeCacheHits,nativeCacheMisses;
 volatile LONG cursorCanvasW,cursorCanvasH;
 volatile LONG cursorFrameCount,sampledCursorID;
 // One-shot transfer of the game's original SHA and palette, then cached.
 volatile LONG resourceRequest,resourceState,resourceSeq;
 volatile DWORD resourceBytes;
 DWORD resourcePalette[256];
 BYTE resourcePixels[RESOURCE_MAX_BYTES];
 // menuSuspend: 0 active, 1 OS dialog, 2 outside game/client. Suspension
 // changes presentation only; the Runtime subscription and held hide remain.
 volatile LONG menuSuspend,postSetCursorRepairs;
 DWORD gameWindow;
 // Host produces complete color cursor frames. seq odd=writing, even=stable.
 volatile LONG nativeBlank,nativeEnabled,nativeSeq,nativeAck,nativeVisible;
 volatile LONG nativeW,nativeH,nativeHotX,nativeHotY;
 DWORD nativePixels[NATIVE_MAX_DIM*NATIVE_MAX_DIM];
 // In external mode only the native text slot is required. Legacy fixtures
 // may still exercise the native layout independently.
 volatile LONG tooltipState; // 0 waiting/inactive, 1 ready, -1 rejected/pending repair
 volatile LONG tooltipExternal,tooltipSeq;
 TooltipPacket tooltip;
};
inline void mapName(wchar_t* b,DWORD pid){wsprintfW(b,L"Local\\RA2CursorBridge_v157_%lu",pid);}
