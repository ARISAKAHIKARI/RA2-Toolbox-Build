#pragma once
#include <stdint.h>
namespace buildtimetooltip {
enum class State : int32_t {
 Off=0,Ready=1,TextUnavailable=-2,QueryFault=-3,LayoutUnavailable=-4,QueryUnavailable=-5,RestorePending=-6
};
inline const wchar_t* reason(int32_t status){
 switch(static_cast<State>(status)){
  case State::Off:return L"off";
  case State::Ready:return L"ready";
  case State::TextUnavailable:return L"text-entry-unavailable";
  case State::QueryFault:return L"native-query-fault";
  case State::LayoutUnavailable:return L"cursor-layout-unavailable";
  case State::QueryUnavailable:return L"native-query-unavailable";
  case State::RestorePending:return L"text-entry-restore-pending";
 }
 return L"unknown";
}
}
// One Runtime-owned CCToolTip slot serves both cursor presentation and the
// optional build-time suffix. Call setters under the Assist execution lease.
extern "C" buildtimetooltip::State NativeTooltipBuildTime(bool wanted);
extern "C" void NativeTooltipMaintain(bool allowInstall);
extern "C" bool NativeTooltipDetached();
