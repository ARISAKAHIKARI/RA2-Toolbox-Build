#pragma once
// Read-only feedback for the experimental airport Archive event.
// No optimistic click cache: only a selected, live, locally owned airport
// with an actual native ArchiveTarget cell can draw a rally marker.
namespace airportdisplay {
static void append(std::vector<airway::Line>&lines,const nativeviewhost::Transform&transform){
 if(!shared||!commandMatch()||snap.chat||(shared->techEnhance&3u)!=3u||(snap.session!=0&&snap.session!=5))return;
 namespace nf=external::nativefeedback;
 const auto read=[](uint32_t at,void*out,size_t n){return nf::range(at,n)&&externalReader.readFresh(at,out,n);};
 uint32_t head[6]{},again[6]{},p=0,house=0,owner=0,type=0,cell=0,id=0,verify=0,vt=0;
 if(!read(0xA8ECB8,head,sizeof head)||head[4]!=1||head[2]<1||
    !read(head[1],&p,4)||!nf::range(p,0x524)||
    !read(0xA83D4C,&house,4)||!house||
    !read(p,&vt,4)||vt!=0x7E3EBC||
    !read(p+0x10,&id,4)||!id||
    !read(p+0x21C,&owner,4)||owner!=house||
    !read(p+0x520,&type,4)||!nf::range(type,0xEBC))return;
 int factory=-1,hp=0;uint8_t state[4]{};
 if(!read(type+0xEB8,&factory,4)||factory!=3||
    !read(p+0x6C,&hp,4)||hp<=0||!read(p+0x80,state,4)||state[1]||
    !read(p+0x218,&cell,4)||!nf::range(cell,0x144)||
    !read(cell,&vt,4)||vt!=0x7E4EEC)return;
 external::mainview::View view{};view.cameraX=snap.cameraX;view.cameraY=snap.cameraY;
 const double zscale=external::projectionZScale(read);
 double x=0,y=0,tx=0,ty=0;
 if(!nf::actionPoint(read,p,view,zscale,x,y)||!nf::actionPoint(read,cell,view,zscale,tx,ty)||
    !read(p+0x218,&verify,4)||verify!=cell||
    !read(p+0x10,&verify,4)||verify!=id||
    !read(p+0x21C,&verify,4)||verify!=house||
    !read(0xA8ECB8,again,sizeof again)||again[1]!=head[1]||again[4]!=1||
    !read(head[1],&verify,4)||verify!=p||
    !read(0xA83D4C,&verify,4)||verify!=house)return;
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
