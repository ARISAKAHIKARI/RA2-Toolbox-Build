#pragma once
// Seqlock snapshot is already in world coordinates. Reproject for every
// camera change, without reading the native graph or issuing an order.
static std::vector<airway::Line> airEventLines(const nativeviewhost::Transform&transform){
 std::vector<airway::Line> out;
 if(!shared||snap.chat||!airpathpolicy::direct(snap.session,extra.nativeAirWaypoints&&!extra.airPathKey,extra.nativeAirNetwork))return out;
 const long seq=shared->airPreviewSeq;if(seq&1)return out;MemoryBarrier();const auto p=shared->airPreview;MemoryBarrier();
 if(seq!=shared->airPreviewSeq||!p.active||p.match!=commandMatch()||p.count>airevents::NativePoints||!p.count||DWORD(sampleClock(shared)-p.tick)>1000)return out;
 external::Projection projection{snap.cameraX,snap.cameraY,transform.active?transform.logical.w:snap.width,transform.active?transform.logical.h:snap.height};
 // One shared preview per selected cohort. Use the actual native Z scale,
 // and its lead aircraft's full sampled world Z for Move/loop nodes.
 static uint32_t scaleMatch=0,scalePid=0,scaleTick=0;static double scale=external::Projection{}.zScale;
 if(scaleMatch!=p.match||scalePid!=pid||scaleTick!=p.tick){scaleMatch=p.match;scalePid=pid;scaleTick=p.tick;
  scale=external::projectionZScale([](uint32_t at,void*out,size_t n){return externalReader.readFresh(at,out,n);});}
 projection.zScale=scale;
 int x=0,y=0;external::project(projection,p.startX,p.startY,p.startZ,x,y);
 auto append=[&](int tx,int ty,int kind){int a=x,b=y,c=tx,d=ty;if(nativeviewhost::localPoint(transform,a,b)&&nativeviewhost::localPoint(transform,c,d))out.push_back({a,b,c,d,kind});x=tx;y=ty;};
 for(unsigned n=0;n<p.count;++n){int tx=0,ty=0;const auto&point=p.points[n];external::project(projection,point.x,point.y,point.kind==0?std::max(p.startZ,point.z):point.z,tx,ty);append(tx,ty,point.kind);}
 if(p.loopStart>=0&&unsigned(p.loopStart)<p.count){const auto&point=p.points[p.loopStart];int tx=0,ty=0;external::project(projection,point.x,point.y,std::max(p.startZ,point.z),tx,ty);append(tx,ty,3);}
 return out;
}
static void serviceAirEventFeedback(){
 static const void*mapping=nullptr;static uint32_t epoch=0;static long seen=0;static int previous=0;
 if(!shared)return;const uint32_t current=commandMatch();
 if(mapping!=shared||epoch!=current){mapping=shared;epoch=current;seen=0;previous=0;}
 long seq=shared->airEventSeq;if((seq&1)||seq==seen)return;MemoryBarrier();auto r=shared->airEventReport;MemoryBarrier();
 if(seq!=shared->airEventSeq||r.match!=current)return;seen=seq;
 std::wstring text;
 critical(L"air-plan status="+std::to_wstring(r.status)+L" points="+std::to_wstring(r.points)+L" accepted="+std::to_wstring(r.accepted)+L" detail="+std::to_wstring(r.rejected)+L" match="+std::to_wstring(r.match));
 if(r.status==airevents::WaitingGraph)text=L"飞机路径等待原生节点确认："+std::to_wstring(r.rejected);
 else if(r.status==airevents::Released)text=L"已松开路径点键，正在确认并提交路线。";
 else if(r.status==airevents::Recorded)text=L"已记录 "+std::to_wstring(r.points)+L" 个路径点；逐点追加原生节点，松键提交执行。";
 else if(r.status==airevents::Sending&&previous!=airevents::Sending)text=L"正在添加飞机原生路径节点；队列繁忙时自动接续。";
 else if(r.status==airevents::Committed)text=L"飞机原生路径已提交执行："+std::to_wstring(r.points)+L" 个路径点、"+std::to_wstring(r.accepted)+L" 条节点命令。";
 else if(r.status==airevents::Partial)text=L"飞机路径设置已中断；已入队的节点仍由游戏处理，未提交的部分已停止。";
 else if(r.status==airevents::Full)text=L"飞机路径点已达 16 个，请先松开路径点键提交。";
 else if(r.status<0)text=L"飞机路径点未继续：选择、按键或对局状态已改变，请重新操作。";
 previous=r.status;if(!text.empty())notify(text);
}
