#pragma once
#include "local_ui_renderer.h"
#include "feedback_orders.h"
#include "shared_scene.h"
#include "world_ui_read.h"
#include "../../shared/source/latest_worker.h"
#include <functional>
namespace external {namespace localui {
template<class R>auto sameProfile(const R&a,const R&b,int)->decltype(a.profile==b.profile,bool()){return a.profile==b.profile;}
template<class R>bool sameProfile(const R&,const R&,long){return true;}
// One reader/cache owner and replaceable pending input. Font discovery, text
// layout, string-table lookup and rasterization never run on the UI thread.
template<class Request,class Reader>class Task {
 struct Input {Request request;std::vector<nativefeedback::Object>objects;worldframe::Token sourceFrame;};
public:
 struct Image {nativefeedback::Rect bounds;std::shared_ptr<const std::vector<uint32_t>>pixels;};
 struct Result {Request request;mainview::View view;uint32_t sampledTick=0;std::array<Image,LayerCount>images;unsigned messages=0,timers=0,primary=0,rallies=0;worldframe::Token sourceFrame;};
private:
 template<class R>static auto publishedOnly(R&r,int)->decltype(r.forbidRemoteReads(),void()){r.forbidRemoteReads();}
 template<class R>static void publishedOnly(R&,long){}
 Reader reader_;Engine engine_;uint32_t pid_=0,match_=0;std::function<uint32_t()>clock_;
 std::array<std::vector<nativefeedback::Primitive>,LayerCount>old_;std::array<Image,LayerCount>images_;
 asyncwork::Latest<Input,Result>worker_;
 std::shared_ptr<const Result>run(const Input&input){const auto&r=input.request;
  if(pid_!=r.pid||match_!=r.match){reader_.close();engine_.reset();for(auto&p:old_)p.clear();images_={};pid_=r.pid;match_=r.match;}
  publishedOnly(reader_,0);if(!reader_.open(r.pid))return {};reader_.begin();
  radar::FrameScope scope(reader_,r.match,input.sourceFrame,worldframe::Resources|worldframe::HostVisualPassengers);if(!scope)return {};
  worldui::WorldRead<Reader> world{&reader_};auto fresh=world;mainview::View before;
  if(!mainview::sample(fresh,before,r.view.transform)||!mainview::sameViewport(before,r.view)||before.frame<r.view.frame)return {};uint32_t sampled=clock_();Plan plan;
  const auto source=radar::sourceFrame(reader_);auto observed=before;
  if(source){if(source->key.scenario!=before.scenario||source->key.house!=before.house||before.frame<source->key.frame||
    (before.frame!=source->key.frame&&uint32_t(sampled-source->key.tick)>150))return {};observed.frame=source->key.frame;}
  worldui::Read read(world,fresh);if(!read.begin(input.objects)||!engine_.capture(read,fresh,observed,input.objects,r.width,r.height,plan,sampled)||!plan.complete||!read.stable()||!radar::completeFrame(reader_))return {};
  for(size_t lane=0;lane<plan.layers.size();++lane){auto&primitives=plan.layers[lane];if(primitives.empty()){images_[lane]={};old_[lane].clear();}
   else if(primitives!=old_[lane]){nativefeedback::Canvas canvas;nativefeedback::Rect bounds;if(!nativefeedback::paintInteractions(primitives,{},canvas,bounds)){images_[lane]={};old_[lane].clear();continue;}images_[lane]={bounds,std::make_shared<const std::vector<uint32_t>>(std::move(canvas.pixels))};old_[lane]=std::move(primitives);}
  }
  mainview::View after;if(!mainview::sample(fresh,after,r.view.transform)||!mainview::sameViewport(before,after)||after.frame<before.frame||uint32_t(clock_()-sampled)>150)return {};
  auto result=std::make_shared<Result>();result->request=r;result->view=before;result->sampledTick=sampled;result->sourceFrame=source;result->images=images_;result->messages=plan.messages;result->timers=plan.timers;result->primary=plan.primary;result->rallies=plan.rallies;return result;
 }
public:
 explicit Task(std::function<uint32_t()>clock):clock_(std::move(clock)),worker_([this](const Input&i){return run(i);}){}
 void submit(const Request&r,const std::vector<nativefeedback::Object>&objects,worldframe::Token source={}){Input input;input.request=r;input.sourceFrame=std::move(source);for(const auto&o:objects)if(o.kind>=0&&o.kind<=3)input.objects.push_back(o);worker_.submit(std::move(input));}
 std::shared_ptr<const Result>get(){return worker_.get();}
 std::shared_ptr<const Result>visible(const Request&r,uint32_t now,worldframe::Token source={}){auto result=worker_.get();if(!result||(source&&(!worldframe::sameObservation(source,result->sourceFrame)))||!sameProfile(result->request,r,0)||result->request.pid!=r.pid||result->request.match!=r.match||result->request.generation!=r.generation||result->request.width!=r.width||result->request.height!=r.height||result->request.context.token!=r.context.token||!mainview::sameViewport(result->view,r.view)||r.view.frame<result->view.frame||uint32_t(now-result->sampledTick)>150)return {};return result;}
 void invalidate(){worker_.invalidate();}void shutdown(){worker_.shutdown();}
};
}}
