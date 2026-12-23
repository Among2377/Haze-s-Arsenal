#pragma once
#include "BoltGeometry.h"
#include <d3d11.h>
#include <wrl/client.h>
namespace hazeCrosshair::boltShapes {
inline std::atomic_uint selected=0,tint=0;
inline std::atomic<float> size=1.f;
inline std::atomic_bool ready=false;
using Render=void(*)(void*,void*,bool);
using Submit=void(*)(void*,const float*);
inline Render originalRender{};
inline Submit originalSubmit{};
struct Selection {void* mesh{};void* context{};unsigned style=0;float scale=1;unsigned color=0;};
inline thread_local Selection active{};
struct Cache {
 Microsoft::WRL::ComPtr<ID3D11Device> device;
 std::array<Microsoft::WRL::ComPtr<ID3D11Buffer>,30> buffers;
 std::array<unsigned,30> counts{};
 std::array<bool,30> attempted{};
 ID3D11Buffer* get(ID3D11Device* d,unsigned s,unsigned color){
  if(!d||s<1||s>6)return nullptr;
  if(device.Get()!=d){for(auto& b:buffers)b.Reset();counts={};attempted={};device=d;}
  auto i=(s-1)*5+hazeReticle::clean(color);if(!attempted[i]){
   attempted[i]=true;auto vertices=hazeBoltShape::geometry(s,color);
   D3D11_BUFFER_DESC desc{};desc.ByteWidth=UINT(vertices.size()*sizeof(hazeBoltShape::Vertex));
   desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
   D3D11_SUBRESOURCE_DATA data{};data.pSysMem=vertices.data();
   if(SUCCEEDED(d->CreateBuffer(&desc,&data,buffers[i].GetAddressOf())))counts[i]=unsigned(vertices.size());
   else SKSE::log::warn("Bolt 3D shape {} allocation failed; original retained",s);
  }
  return buffers[i].Get();
 }
};
// SmoothCam uses the D3D immediate context from its single render thread.
inline Cache cache;
// Color the original style through a private vertex buffer; retain native
// geometry, alpha, UVs and black outlines. The original GPU resource is read
// only. Cache once per original buffer/color/device, not every frame.
struct NativeTint {
 Microsoft::WRL::ComPtr<ID3D11Buffer> source,buffer;
 Microsoft::WRL::ComPtr<ID3D11Device> device;
 unsigned color=99,count=0;
 ID3D11Buffer* get(ID3D11Device* d,ID3D11DeviceContext* ctx,ID3D11Buffer* src,unsigned n,unsigned c){
  if(source.Get()==src&&device.Get()==d&&count==n&&color==c)return buffer.Get();
  source=src;device=d;count=n;color=c;buffer.Reset();
  if(!src||!d||!ctx||!n||n>65536)return nullptr;
  D3D11_BUFFER_DESC desc{};src->GetDesc(&desc);
  if(desc.ByteWidth<n*sizeof(hazeBoltShape::Vertex))return nullptr;
  auto stagingDesc=desc;stagingDesc.Usage=D3D11_USAGE_STAGING;
  stagingDesc.BindFlags=0;stagingDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;stagingDesc.MiscFlags=0;
  Microsoft::WRL::ComPtr<ID3D11Buffer> staging;
  if(FAILED(d->CreateBuffer(&stagingDesc,nullptr,staging.GetAddressOf())))return nullptr;
  ctx->CopyResource(staging.Get(),src);D3D11_MAPPED_SUBRESOURCE mapped{};
  if(FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))return nullptr;
  std::vector<hazeBoltShape::Vertex> vertices(n);
  std::memcpy(vertices.data(),mapped.pData,n*sizeof(hazeBoltShape::Vertex));ctx->Unmap(staging.Get(),0);
  const auto rgb=hazeReticle::color(c);
  for(auto& v:vertices){const float brightness=std::max({v.r,v.g,v.b});v.r=brightness*rgb.r;v.g=brightness*rgb.g;v.b=brightness*rgb.b;}
  D3D11_BUFFER_DESC out{};out.ByteWidth=UINT(vertices.size()*sizeof(hazeBoltShape::Vertex));out.Usage=D3D11_USAGE_IMMUTABLE;out.BindFlags=D3D11_BIND_VERTEX_BUFFER;
  D3D11_SUBRESOURCE_DATA data{};data.pSysMem=vertices.data();
  if(FAILED(d->CreateBuffer(&out,&data,buffer.GetAddressOf())))return nullptr;
  return buffer.Get();
 }
};
inline NativeTint nativeTint;
inline void submit(void* self,const float* matrix){
 using namespace hazeBoltShape;
 if(!active.mesh||!active.context||self!=active.mesh||!matrix){originalSubmit(self,matrix);return;}
 auto vb=read<void*>(self,0x28);
 auto device=read<ID3D11Device*>(active.context,8);
 auto ctx=read<ID3D11DeviceContext*>(active.context,0x10);
 if(!vb||read<unsigned>(vb,0)!=48||read<unsigned>(vb,8)!=4||read<void*>(vb,0x20)!=ctx||read<void*>(self,0x10)!=ctx){originalSubmit(self,matrix);return;}
 if(active.style==0&&active.color!=0){
  auto count=read<unsigned>(vb,4);
  auto gpu=nativeTint.get(device,ctx,read<ID3D11Buffer*>(vb,0x38),count,active.color);
  if(gpu){DrawProxy proxy(self,vb,matrix,gpu,count,active.scale);originalSubmit(proxy.drawer.data(),proxy.matrix.data());return;}
 }
 if(active.style==0){
  alignas(16) std::array<float,16> adjusted;std::memcpy(adjusted.data(),matrix,64);
  for(unsigned i=0;i<8;++i)adjusted[i]*=active.scale;
  originalSubmit(self,adjusted.data());return;
 }
 auto gpu=cache.get(device,active.style,active.color);if(!gpu){originalSubmit(self,matrix);return;}
 DrawProxy proxy(self,vb,matrix,gpu,cache.counts[(active.style-1)*5+hazeReticle::clean(active.color)],active.scale);
 originalSubmit(proxy.drawer.data(),proxy.matrix.data());
}
inline void render(void* self,void* context,bool depth){
 auto previous=active;active={};
 const auto shape=selected.load();const auto scale=size.load();const auto color=tint.load();
 if(ready&&(shape!=0||scale!=1.f||color!=0)&&session){
  auto p=RE::PlayerCharacter::GetSingleton();auto object=p?p->GetEquippedObject(false):nullptr;
  auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
  if(gun&&boltTrajectory(gun)&&gameplay())active={hazeBoltShape::read<void*>(self,0xA0),context,shape,scale,color};
 }
 originalRender(self,context,depth);active=previous;
}
inline void configure(unsigned shape,float scale){selected=hazeBoltShape::cleanStyle(shape);size=hazeBoltShape::cleanScale(scale);}
inline void loadSettings(){
 auto file=std::filesystem::absolute("Data/MCM/Settings/Haze_Arsenal.ini");
 tint=std::min(4u,GetPrivateProfileIntW(L"Crosshair",L"iBoltColor",0,file.c_str()));
 wchar_t value[64]{};GetPrivateProfileStringW(L"Crosshair",L"fBoltScale",L"1",value,64,file.c_str());
 configure(GetPrivateProfileIntW(L"Crosshair",L"iBoltStyle",0,file.c_str()),std::wcstof(value,nullptr));
}
inline bool install(std::uintptr_t base){
 // Caller has already verified the entire supported SmoothCam DLL SHA256.
 auto r=reinterpret_cast<void*>(base+hazeSmoothRuntime::render),s=reinterpret_cast<void*>(base+hazeSmoothRuntime::submit);
 constexpr unsigned char rp[]{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x60};
 constexpr unsigned char sp[]{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40};
 if(std::memcmp(r,rp,sizeof(rp))||std::memcmp(s,sp,sizeof(sp))){SKSE::log::warn("Bolt 3D render entry changed; styles unavailable");return false;}
 if(MH_CreateHook(r,reinterpret_cast<void*>(render),reinterpret_cast<void**>(&originalRender))!=MH_OK)return false;
 if(MH_CreateHook(s,reinterpret_cast<void*>(submit),reinterpret_cast<void**>(&originalSubmit))!=MH_OK){MH_RemoveHook(r);return false;}
 // Enable Submit first. Until Render is enabled its thread-local selection is empty.
 if(MH_EnableHook(s)!=MH_OK){MH_RemoveHook(s);MH_RemoveHook(r);return false;}
 if(MH_EnableHook(r)!=MH_OK){MH_DisableHook(s);MH_RemoveHook(s);MH_RemoveHook(r);return false;}
 loadSettings();ready=true;SKSE::log::info("Bolt 3D shapes A-F ready; style={}, scale={}",selected.load(),size.load());return true;
}
}
