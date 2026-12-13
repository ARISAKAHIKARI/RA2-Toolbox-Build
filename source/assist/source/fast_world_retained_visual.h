#pragma once
#include "../../shared/source/gpu_surface_win32.h"
#include <dcomp.h>
// Host-only retained visual. The game HWND is never modified. One dedicated
// D3D context uploads a new raster only when its immutable owner changes;
// camera-only motion updates the DComp visual offset without a bitmap copy.
namespace fastworld {
class RetainedVisual {
 gpupresent::Com<ID3D11Device> device_;
 gpupresent::Com<ID3D11DeviceContext> context_;
 gpupresent::Com<IDCompositionDevice> composition_;
 gpupresent::Com<IDCompositionTarget> target_;
 gpupresent::Com<IDCompositionVisual> visual_;
 gpupresent::Com<IDCompositionSurface> surface_;
 HMODULE d3d_=nullptr,dcomp_=nullptr;
 int width_=0,height_=0;
public:
 ~RetainedVisual(){reset();}
 void reset(){
  surface_.reset();visual_.reset();target_.reset();composition_.reset();
  context_.reset();device_.reset();width_=height_=0;
  if(dcomp_)FreeLibrary(dcomp_);if(d3d_)FreeLibrary(d3d_);
  dcomp_=d3d_=nullptr;
 }
 bool initialize(HWND window){
  if(visual_)return true;
  d3d_=gpupresent::systemModule(L"d3d11.dll");dcomp_=gpupresent::systemModule(L"dcomp.dll");
  if(!d3d_||!dcomp_)return false;
  auto create=reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(d3d_,"D3D11CreateDevice"));
  using CreateComposition=HRESULT(WINAPI*)(IDXGIDevice*,REFIID,void**);
  auto compose=reinterpret_cast<CreateComposition>(GetProcAddress(dcomp_,"DCompositionCreateDevice"));
  if(!create||!compose)return false;
  if(FAILED(create(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
    nullptr,0,D3D11_SDK_VERSION,device_.put(),nullptr,context_.put())))return false;
  gpupresent::Com<IDXGIDevice> dxgi;
  if(FAILED(device_->QueryInterface(__uuidof(IDXGIDevice),reinterpret_cast<void**>(dxgi.put())))||
     FAILED(compose(dxgi.get(),__uuidof(IDCompositionDevice),reinterpret_cast<void**>(composition_.put())))||
     FAILED(composition_->CreateTargetForHwnd(window,TRUE,target_.put()))||
     FAILED(composition_->CreateVisual(visual_.put()))||
     FAILED(target_->SetRoot(visual_.get())))return false;
  return true;
 }
 bool upload(int w,int h,const uint32_t* pixels){
  if(!visual_||!pixels||w<=0||h<=0)return false;
  if(!surface_||width_!=w||height_!=h){
   surface_.reset();
   if(FAILED(composition_->CreateSurface(UINT(w),UINT(h),DXGI_FORMAT_B8G8R8A8_UNORM,
     DXGI_ALPHA_MODE_PREMULTIPLIED,surface_.put()))||
      FAILED(visual_->SetContent(surface_.get())))return false;
   width_=w;height_=h;
  }
  // BeginDraw can return an atlas subregion, not a w-by-h texture.
  // Copy precisely to the returned origin, and balance every BeginDraw.
  gpupresent::Com<IDXGISurface> dxgi;POINT offset{};
  if(FAILED(surface_->BeginDraw(nullptr,__uuidof(IDXGISurface),reinterpret_cast<void**>(dxgi.put()),&offset)))return false;
  gpupresent::Com<ID3D11Texture2D> texture;
  bool ok=SUCCEEDED(dxgi->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(texture.put())));
  if(ok){
   D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
   ok=offset.x>=0&&offset.y>=0&&uint64_t(offset.x)+w<=desc.Width&&uint64_t(offset.y)+h<=desc.Height;
   if(ok){D3D11_BOX box{UINT(offset.x),UINT(offset.y),0,UINT(offset.x+w),UINT(offset.y+h),1};
    context_->UpdateSubresource(texture.get(),0,&box,pixels,UINT(w)*4,0);}
  }
  texture.reset();dxgi.reset();
  const HRESULT ended=surface_->EndDraw();
  return ok&&SUCCEEDED(ended);
 }
 bool translate(int x,int y){
  return visual_&&SUCCEEDED(visual_->SetOffsetX(float(x)))&&SUCCEEDED(visual_->SetOffsetY(float(y)));
 }
 bool commit(){return composition_&&SUCCEEDED(composition_->Commit());}
};
}
