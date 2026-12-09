#pragma once
#include <windows.h>
namespace performancethread {
// Best effort on supported Windows builds; no new import or recurring work.
// Do not rename the original game thread or change its scheduling.
inline void name(const wchar_t*label)noexcept{
 using SetDescription=HRESULT(WINAPI*)(HANDLE,PCWSTR);
 static const auto set=reinterpret_cast<SetDescription>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SetThreadDescription"));
 if(set)set(GetCurrentThread(),label);
}
}
