#pragma once
// Draw the immutable Runtime rally model; never probe game memory from paint.
namespace airportdisplay {
static void append(std::vector<airway::Line>&lines,const nativeviewhost::Transform&transform){
 if(!shared||!commandMatch()||snap.chat||(shared->techEnhance&3u)!=3u||(snap.session!=0&&snap.session!=5))return;
 namespace nf=external::nativefeedback;
 const auto source=externalWorldSource;
 if(!source||!source->tacticalDisplay)return;
 const auto&model=*source->tacticalDisplay;
 const auto&rally=model.rally;
 if(!(model.complete&external::presentation::Tactical::Rally)||!rally.present||
    !rally.valid(model.state)||model.state.match!=commandMatch())return;
 double x=double(rally.x)-snap.cameraX,y=double(rally.y)-snap.cameraY;
 double tx=double(rally.tx)-snap.cameraX,ty=double(rally.ty)-snap.cameraY;
 if(!nativeviewhost::localPoint(transform,x,y)||!nativeviewhost::localPoint(transform,tx,ty))return;
 auto clip=nativeviewhost::clip(transform,snap.width,snap.height);
 // Clip the connector, retaining the flag only when its actual endpoint is
 // visible. Offscreen endpoints never masquerade as a rally on the edge.
 if(!nativeviewportprojection::contains(clip,int(std::lround(tx)),int(std::lround(ty))))return;
 double a=x-clip.x,b=y-clip.y,c=tx-clip.x,d=ty-clip.y;
 if(!nf::clipStroke(a,b,c,d,clip.w,clip.h))return;
 lines.push_back({int(std::lround(a))+clip.x,int(std::lround(b))+clip.y,
                  int(std::lround(tx)),int(std::lround(ty)),4});
}
static void draw(Gdiplus::Graphics&g,const airway::Line&l){
 using namespace Gdiplus;
 const float x=float(l.tx),y=float(l.ty);
 Pen line(Color(220,255,224,105),1.5f);line.SetDashStyle(DashStyleDash);
 g.DrawLine(&line,float(l.x),float(l.y),x,y);
 Pen shadow(Color(240,30,35,25),3.f),pole(Color(255,255,235,150),1.5f);
 g.DrawLine(&shadow,x,y+2,x,y-23);g.DrawLine(&pole,x,y+2,x,y-23);
 PointF flag[4]={{x,y-23},{x+19,y-18},{x,y-12},{x,y-23}};
 SolidBrush fill(Color(245,255,211,78));g.FillPolygon(&fill,flag,4);
 Pen border(Color(240,65,51,19),1.f);g.DrawPolygon(&border,flag,4);
 g.DrawEllipse(&pole,x-4,y-3,8.f,6.f);
}
}
