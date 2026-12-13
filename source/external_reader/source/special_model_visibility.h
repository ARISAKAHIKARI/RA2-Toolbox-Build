#pragma once
#include "native_draw_state.h"
namespace external { namespace enemies {
// Unlike the text marker (which can identify a unit by its class), an
// additive model is allowed only where the native appearance is absent
// or actually different. Do not infer a tree from the MGTK type or
// infer concealment from cloak phase/waterline alone.
template<class Read>bool modelNeeded(Read read,uint32_t p,uint32_t type,int kind,uint32_t observer,int frame){
 if(kind<0||kind>2||p<0x10000||type<0x10000||observer<0x10000||frame<0)return false;
 uint8_t invisible=0,active=0;int cloak=0;
 if(!read(type+0xC9A,&invisible,1)||invisible||
    !read(p+0x220,&cloak,4)||cloak<0||cloak>3)return false;
 if((kind==1||kind==2)&&!read(p+0x1D8,&active,1))return false;
 // The common case (an ordinary visible tank/surfaced ship/real spy)
 // needs no Cell, alliance, disguise catalogue or material read at all.
 if(!cloak&&!active)return false;
 bool complete=true;auto checked=[&](uint32_t at,void*out,size_t n){const bool ok=read(at,out,n);complete&=ok;return ok;};
 const auto native=nativedraw::appearance(checked,p,type,kind,observer,frame,{},false);
 if(!complete)return false;
 if(!native.visible)return cloak>0;
 // Tree-form vehicles only; an active flag, a blink or a detected real
 // tank is insufficient. Infantry likewise needs a real disguise.
 return native.disguised&&((kind==2&&native.kind==4)||kind==1);
}
}}
