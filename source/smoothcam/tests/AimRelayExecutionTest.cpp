#include "../src/AimRelay.h"
#include <array>
#include <cstddef>
#include <iostream>
#include <stdexcept>
using Bytes=std::vector<std::uint8_t>;
void check(bool b,const char* what){if(!b)throw std::runtime_error(what);}
void append(Bytes& b,std::initializer_list<std::uint8_t> x){b.insert(b.end(),x);}
void imm64(Bytes& b,std::uint64_t v){auto n=b.size();b.resize(n+8);std::memcpy(b.data()+n,&v,8);}
void imm32(Bytes& b,std::uint32_t v){auto n=b.size();b.resize(n+4);std::memcpy(b.data()+n,&v,4);}
void* executable(const Bytes& b){auto p=VirtualAlloc(nullptr,b.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);check(p,"test allocation");std::memcpy(p,b.data(),b.size());DWORD old;check(VirtualProtect(p,b.size(),PAGE_EXECUTE_READ,&old),"test RX");check(FlushInstructionCache(GetCurrentProcess(),p,b.size()),"test icache");return p;}
struct Self {std::array<std::uint8_t,0x28> pad{};void* config=nullptr;};
static_assert(offsetof(Self,config)==0x28);
struct alignas(16) State {
 std::array<std::uint64_t,6> in{},out{};
 std::array<std::array<std::uint8_t,16>,6> xmmIn{},xmmOut{};
 std::uint64_t result=0,observedConfig=0;
};
// A stand-in for an arbitrary optimized C++ callback: record call alignment,
// then intentionally overwrite EVERY caller-saved GPR/XMM. R9 points to a
// readable false owner whose config is null, reproducing the crash precursor.
void* clobbering(std::uint64_t boolean,Self* falseOwner,std::uint64_t* alignment){
 Bytes b;append(b,{0x48,0x89,0xE0,0x83,0xE0,0x0F,0x49,0xBB});imm64(b,reinterpret_cast<std::uint64_t>(alignment));append(b,{0x49,0x89,0x03});
 for(unsigned i=0;i<6;++i){if(i<2)append(b,{0x48,static_cast<std::uint8_t>(0xB9+i)});else append(b,{0x49,static_cast<std::uint8_t>(0xB8+i-2)});imm64(b,i==3?reinterpret_cast<std::uint64_t>(falseOwner):0xBAD0000000000000ull+i);}
 for(unsigned i=0;i<6;++i)append(b,{0x66,0x0F,0x76,static_cast<std::uint8_t>(0xC0+9*i)}); // pcmpeqd xmmN,xmmN
 append(b,{0x48,0xB8});imm64(b,boolean);append(b,{0xC3});return executable(b);
}
// RCX is a State*, RDX is the leaf replacement. Nonvolatile RDI/RBX hold those
// two values, exactly leaving volatile R9 live across the private leaf call.
void* caller(){
 Bytes b;append(b,{0x57,0x53,0x48,0x83,0xEC,0x28,0x48,0x89,0xCF,0x48,0x89,0xD3});
 // Load distinct sentinel values into RCX/RDX/R8/R9/.
 const std::array<std::array<std::uint8_t,3>,6> loads{{{0x48,0x8B,0x8F},{0x48,0x8B,0x97},{0x4C,0x8B,0x87},{0x4C,0x8B,0x8F},{0x4C,0x8B,0x97},{0x4C,0x8B,0x9F}}};
 const std::array<std::array<std::uint8_t,3>,6> stores{{{0x48,0x89,0x8F},{0x48,0x89,0x97},{0x4C,0x89,0x87},{0x4C,0x89,0x8F},{0x4C,0x89,0x97},{0x4C,0x89,0x9F}}};
 for(unsigned i=0;i<6;++i){b.insert(b.end(),loads[i].begin(),loads[i].end());imm32(b,static_cast<std::uint32_t>(offsetof(State,in)+i*8));}
 for(unsigned i=0;i<6;++i){append(b,{0xF3,0x0F,0x6F,static_cast<std::uint8_t>(0x87+8*i)});imm32(b,static_cast<std::uint32_t>(offsetof(State,xmmIn)+i*16));}
 append(b,{0xFF,0xD3}); // call RBX
 append(b,{0x48,0x89,0x87});imm32(b,offsetof(State,result));
 for(unsigned i=0;i<6;++i){b.insert(b.end(),stores[i].begin(),stores[i].end());imm32(b,static_cast<std::uint32_t>(offsetof(State,out)+i*8));}
 for(unsigned i=0;i<6;++i){append(b,{0xF3,0x0F,0x7F,static_cast<std::uint8_t>(0x87+8*i)});imm32(b,static_cast<std::uint32_t>(offsetof(State,xmmOut)+i*16));}
 append(b,{0x49,0x8B,0x41,0x28}); // mov RAX,[R9+28], exact crash precursor
 append(b,{0x48,0x89,0x87});imm32(b,offsetof(State,observedConfig));
 append(b,{0x48,0x83,0xC4,0x28,0x5B,0x5F,0xC3});return executable(b);
}
int main(){try{
 check(!hazeAimRelay::allocate(0),"zero target must fail closed");
 std::uint8_t config=1;Self realOwner,falseOwner;realOwner.config=&config;
 auto invoke=reinterpret_cast<void(*)(State*,void*)>(caller());
 unsigned cases=0;
 for(std::uint64_t result:{0ull,1ull}){
  std::uint64_t alignment=999;auto callback=clobbering(result,&falseOwner,&alignment);auto relay=hazeAimRelay::allocate(reinterpret_cast<std::uintptr_t>(callback));check(relay,"real relay allocation");
  MEMORY_BASIC_INFORMATION region{};check(VirtualQuery(relay,&region,sizeof(region))&&region.Protect==PAGE_EXECUTE_READ,"relay must be RX");
  State state;for(unsigned i=0;i<6;++i){state.in[i]=0x1234000000000000ull+i;for(unsigned j=0;j<16;++j)state.xmmIn[i][j]=static_cast<std::uint8_t>(i*23+j);}
  state.in[3]=reinterpret_cast<std::uint64_t>(&realOwner);
  invoke(&state,callback);check(alignment==8,"direct callback stack alignment");check(state.observedConfig==0,"old direct reproduces null config");check(state.in!=state.out&&state.xmmIn!=state.xmmOut,"old direct must fail register contract");check(state.result==result,"direct bool result");
  for(unsigned repeat=0;repeat<100;++repeat){invoke(&state,relay);check(state.in==state.out,"relay GPR preservation");check(state.xmmIn==state.xmmOut,"relay XMM0..5 preservation");check(state.observedConfig==reinterpret_cast<std::uint64_t>(&config),"relay retained owner config");check(state.result==result,"relay bool return");check(alignment==8,"relay callback stack alignment");++cases;}
  hazeAimRelay::release(relay);VirtualFree(callback,0,MEM_RELEASE);
 }
 VirtualFree(reinterpret_cast<void*>(invoke),0,MEM_RELEASE);
 std::cout<<"PASS: old direct path reproduces null config; "<<cases<<" relayed cases preserve RCX/RDX/R8-R11/XMM0-5, bool0/1, config owner, 16-byte call alignment; RX and zero-target fail-closed verified.\n";
 return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
