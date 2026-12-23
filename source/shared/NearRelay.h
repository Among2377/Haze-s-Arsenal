#pragma once
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
namespace hazeNearRelay {
inline std::optional<std::int32_t> displacement(std::uintptr_t next,std::uintptr_t target){
 if(target>=next){auto d=target-next;if(d>0x7FFFFFFFull)return {};return static_cast<std::int32_t>(d);}
 auto d=next-target;if(d>0x80000000ull)return {};
 if(d==0x80000000ull)return (std::numeric_limits<std::int32_t>::min)();
 return -static_cast<std::int32_t>(d);
}
struct Bounds {std::uintptr_t low,high;};
inline std::optional<Bounds> bounds(std::span<const std::uintptr_t> calls,std::size_t size,std::uintptr_t maximum){
 if(calls.empty()||!size||maximum<size)return {};
 Bounds b{0,maximum-size};
 for(auto call:calls){
  if(call>maximum-5)return {};auto next=call+5;
  b.low=std::max(b.low,next>=0x80000000ull?next-0x80000000ull:0);
  auto high=next>maximum-std::min(maximum,std::uintptr_t(0x7FFFFFFF))?maximum:next+0x7FFFFFFFull;
  b.high=std::min(b.high,static_cast<std::uintptr_t>(high));
 }
 if(b.low>b.high)return {};return b;
}
inline std::optional<std::uintptr_t> candidate(std::uintptr_t cursor,std::uintptr_t regionBase,std::uintptr_t regionEnd,Bounds b,std::size_t size,std::size_t alignment){
 if(!alignment||!size)return {};
 auto start=std::max({cursor,regionBase,b.low});auto rem=start%alignment;
 if(rem){auto increment=alignment-rem;if(start>(std::numeric_limits<std::uintptr_t>::max)()-increment)return {};start+=increment;}
 if(start>b.high||start>=regionEnd||size>regionEnd-start)return {};
 return start;
}
inline void* allocate(std::span<const std::uintptr_t> calls,std::size_t size){
 SYSTEM_INFO info{};GetSystemInfo(&info);
 auto b=bounds(calls,size,reinterpret_cast<std::uintptr_t>(info.lpMaximumApplicationAddress));if(!b)return nullptr;
 b->low=std::max(b->low,reinterpret_cast<std::uintptr_t>(info.lpMinimumApplicationAddress));
 auto cursor=b->low;
 while(cursor<=b->high){
  MEMORY_BASIC_INFORMATION region{};
  if(!VirtualQuery(reinterpret_cast<void*>(cursor),&region,sizeof(region)))return nullptr;
  auto start=reinterpret_cast<std::uintptr_t>(region.BaseAddress);
  if(region.RegionSize>(std::numeric_limits<std::uintptr_t>::max)()-start)return nullptr;
  auto end=start+region.RegionSize;if(end<=cursor)return nullptr;
  if(region.State==MEM_FREE){
   auto address=candidate(cursor,start,end,*b,size,info.dwAllocationGranularity);
   if(address){
    auto mem=VirtualAlloc(reinterpret_cast<void*>(*address),size,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
    if(mem){
     bool valid=true;for(auto call:calls)valid&=displacement(call+5,reinterpret_cast<std::uintptr_t>(mem)).has_value();
     if(valid)return mem;VirtualFree(mem,0,MEM_RELEASE);
    }
   }
  }
  cursor=end;
 }
 return nullptr;
}
inline std::array<std::uint8_t,14> jump(std::uintptr_t target){
 std::array<std::uint8_t,14> bytes{0xFF,0x25,0,0,0,0};std::memcpy(bytes.data()+6,&target,8);return bytes;
}
inline std::optional<std::array<std::uint8_t,5>> call(std::uintptr_t source,std::uintptr_t relay){
 if(source>(std::numeric_limits<std::uintptr_t>::max)()-5)return {};
 auto d=displacement(source+5,relay);if(!d)return {};
 std::array<std::uint8_t,5> bytes{0xE8};std::memcpy(bytes.data()+1,&*d,4);return bytes;
}
}
