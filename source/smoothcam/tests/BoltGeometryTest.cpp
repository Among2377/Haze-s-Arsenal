#include "../src/BoltGeometry.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <iostream>
#include <fstream>
#include <limits>
#include <stdexcept>
using namespace hazeBoltShape;
void require(bool ok){if(!ok)throw std::runtime_error("bolt geometry verification failed");}
int main(){
 require(cleanStyle(99)==6&&cleanStyle(0)==0&&cleanScale(-1)==.5f&&cleanScale(9)==3&&cleanScale(std::numeric_limits<float>::quiet_NaN())==1);
 require(geometry(0).empty()&&geometry(7).empty());
 Microsoft::WRL::ComPtr<ID3D11Device> device;Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
 require(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf())));
 std::ofstream output("bolt-geometry.json");output<<"[";
 for(unsigned s=1;s<=6;++s){
  auto v=geometry(s);require(v.size()>0&&v.size()%3==0&&v.size()<4000);
  if(s>1)output<<",";output<<"[";
  for(std::size_t i=0;i<v.size();++i){auto& p=v[i];require(std::isfinite(p.x)&&std::isfinite(p.y)&&std::abs(p.x)<1.1f&&std::abs(p.y)<1.1f&&p.z==0&&p.a==1);
   if(i)output<<",";output<<"["<<p.x<<","<<p.y<<","<<p.r<<"]";
  }
  output<<"]";
  for(std::size_t i=0;i<v.size();i+=3){auto&a=v[i];auto&b=v[i+1];auto&c=v[i+2];require(std::abs((b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x))>1e-8f);}
  D3D11_BUFFER_DESC desc{};desc.ByteWidth=UINT(v.size()*sizeof(Vertex));desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
  D3D11_SUBRESOURCE_DATA data{};data.pSysMem=v.data();Microsoft::WRL::ComPtr<ID3D11Buffer> gpu,staging;
  require(SUCCEEDED(device->CreateBuffer(&desc,&data,gpu.GetAddressOf())));
  desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  require(SUCCEEDED(device->CreateBuffer(&desc,nullptr,staging.GetAddressOf())));
  context->CopyResource(staging.Get(),gpu.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
  require(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
  require(std::memcmp(mapped.pData,v.data(),v.size()*sizeof(Vertex))==0);context->Unmap(staging.Get(),0);
  std::array<std::byte,0x60> drawer{},buffer{};drawer.fill(std::byte(0x55));buffer.fill(std::byte(0x33));
  auto beforeDrawer=drawer,beforeBuffer=buffer;
  std::array<float,16> transform{};for(unsigned i=0;i<16;++i)transform[i]=float(i+1);
  DrawProxy proxy(drawer.data(),buffer.data(),transform.data(),gpu.Get(),unsigned(v.size()),2);
  require(drawer==beforeDrawer&&buffer==beforeBuffer);
  require(read<void*>(proxy.drawer.data(),0x28)==proxy.buffer.data());
  require(read<ID3D11Buffer*>(proxy.buffer.data(),0x38)==gpu.Get());
  require(read<unsigned>(proxy.buffer.data(),0)==48&&read<unsigned>(proxy.buffer.data(),4)==v.size()&&read<unsigned>(proxy.buffer.data(),8)==4);
  require(read<void*>(proxy.drawer.data(),0x30)==read<void*>(drawer.data(),0x30));
  for(unsigned i=0;i<16;++i)require(proxy.matrix[i]==transform[i]*(i<8?2:1));
  std::cout<<"style "<<s<<": "<<v.size()<<" vertices; GPU upload/readback and borrowed ABI passed\n";
 }
 output<<"]";
}
