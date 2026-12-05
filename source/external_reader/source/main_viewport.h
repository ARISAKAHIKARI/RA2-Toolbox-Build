#pragma once
#include <cstdint>
#include <cmath>
#include "display_state.h"
#include "projection.h"
#include "../../shared/source/native_viewport_projection.h"
namespace external { namespace mainview {
struct View {
 uint32_t scenario=0,house=0,tactical=0;int frame=-1;
 int cameraX=0,cameraY=0,screenW=0,screenH=0,x=0,y=0,width=0,height=0;
 nativeviewportprojection::Transform transform{};
 nativeviewportprojection::Rect physical()const{return transform.active?transform.physical:nativeviewportprojection::Rect{x,y,width,height};}
 bool valid()const{
  return scenario>=0x10000&&house>=0x10000&&tactical>=0x10000&&frame>=0&&
   screenW>=320&&screenH>=200&&screenW<=8192&&screenH<=8192&&
   x>=0&&y>=0&&width>0&&height>0&&
   (!transform.active||(nativeviewportprojection::valid(transform.logical)&&nativeviewportprojection::valid(transform.physical)&&transform.logical==nativeviewportprojection::Rect{x,y,width,height}))&&
   physical().x>=0&&physical().y>=0&&int64_t(physical().x)+physical().w<=screenW&&int64_t(physical().y)+physical().h<=screenH&&
   uint64_t(screenW)*screenH<=16*1024*1024&&std::abs(int64_t(cameraX))<1000000&&std::abs(int64_t(cameraY))<1000000;
 }
};
inline View physicalView(View view){
 if(view.transform.active){const auto a=view.physical();view.x=a.x;view.y=a.y;view.width=a.w;view.height=a.h;view.transform={};}
 return view;
}
inline bool sameViewport(const View&a,const View&b){
 return a.scenario==b.scenario&&a.house==b.house&&a.tactical==b.tactical&&
  a.cameraX==b.cameraX&&a.cameraY==b.cameraY&&a.screenW==b.screenW&&a.screenH==b.screenH&&
  a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height&&a.transform==b.transform;
}
enum class ReadStatus : unsigned {
 NotAttempted,Ready,DisplayHidden,IdentityUnreadable,GeometryUnreadable,InvalidGeometry,
 VerificationUnreadable,IdentityChanged,CameraChanged,RectangleChanged,TransformUnstable,Count
};
inline const wchar_t* readStatusName(ReadStatus status){
 constexpr const wchar_t* names[]={L"not-attempted",L"ready",L"display-hidden-or-unreadable",L"identity-unreadable",
  L"geometry-unreadable",L"geometry-invalid",L"verification-unreadable",L"identity-changed",
  L"camera-changed",L"rectangle-changed",L"transform-unstable"};
 static_assert(sizeof names/sizeof names[0]==unsigned(ReadStatus::Count));
 return names[unsigned(status)];
}
template<class Read>bool sample(Read read,View&out,const nativeviewportprojection::Transform&transform={},
 const display::State* presentation=nullptr,ReadStatus* status=nullptr){
 const auto report=[&](ReadStatus value){if(status)*status=value;return value==ReadStatus::Ready;};
 if(presentation&&!presentation->visible())return report(ReadStatus::DisplayHidden);
 const auto pair=[&](uint32_t at,int&first,int&second){
  int values[2]{};
  if(presentation&&read(at,values,sizeof values)){first=values[0];second=values[1];return true;}
  return read(at,&first,4)&&read(at+4,&second,4);
 };
 View a;a.transform=transform;int rect[4]{};uint8_t running=0;
 if(!read(0xA8B230,&a.scenario,4)||!read(0xA83D4C,&a.house,4)||!read(0x887324,&a.tactical,4)||a.tactical<0x10000||
  !read(0xA8ED84,&a.frame,4)||!read(0xA8E9A0,&running,1))return report(ReadStatus::IdentityUnreadable);
 if(running!=1||(!presentation&&!display::inspect(read).visible()))return report(ReadStatus::DisplayHidden);
 if(!pair(0x8A00A4,a.screenW,a.screenH)||!pair(a.tactical+0xB0,a.cameraX,a.cameraY)||
  !read(0x886FA0,rect,sizeof rect))return report(ReadStatus::GeometryUnreadable);
 a.x=rect[0];a.y=rect[1];a.width=rect[2];a.height=rect[3];
 if(!a.valid())return report(ReadStatus::InvalidGeometry);
 int verify[4]{},camera[2]{};uint32_t tactical=0,scenario=0,house=0;
 if(!read(0x887324,&tactical,4))return report(ReadStatus::VerificationUnreadable);
 if(tactical!=a.tactical)return report(ReadStatus::IdentityChanged);
 if(!read(a.tactical+0xB0,camera,sizeof camera))return report(ReadStatus::VerificationUnreadable);
 if(camera[0]!=a.cameraX||camera[1]!=a.cameraY)return report(ReadStatus::CameraChanged);
 if(!read(0x886FA0,verify,sizeof verify)||!read(0xA8B230,&scenario,4))return report(ReadStatus::VerificationUnreadable);
 if(scenario!=a.scenario)return report(ReadStatus::IdentityChanged);
 if(!read(0xA83D4C,&house,4))return report(ReadStatus::VerificationUnreadable);
 if(house!=a.house)return report(ReadStatus::IdentityChanged);
 for(int i=0;i<4;++i)if(verify[i]!=rect[i])return report(ReadStatus::RectangleChanged);
 out=a;return report(ReadStatus::Ready);
}
struct Crop {double x=0,y=0,width=0,height=0;};
// Camera is the native projected origin, not unit/world coordinates and not
// a radar percentage. Destination viewport origin is kept separate.
inline Crop crop(const View&v,int radarOffsetX,int radarOffsetY){
 return {double(v.cameraX)+radarOffsetX*30.,double(v.cameraY)-radarOffsetY*15.,double(v.width),double(v.height)};
}
}}
