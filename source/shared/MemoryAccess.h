#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <limits>
#include <type_traits>
namespace hazeMemory {
// Install-time only. The owner must keep its published object alive; this is
// validation of page access, not synchronization against arbitrary frees.
inline bool readable(const void* pointer,std::size_t size){
 auto cursor=reinterpret_cast<std::uintptr_t>(pointer);
 if(!cursor||!size||size>(std::numeric_limits<std::uintptr_t>::max)()-cursor)return false;
 const auto end=cursor+size;
 while(cursor<end){
  MEMORY_BASIC_INFORMATION region{};
  if(!VirtualQuery(reinterpret_cast<const void*>(cursor),&region,sizeof(region))||region.State!=MEM_COMMIT||
     (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
  switch(region.Protect&0xff){
   case PAGE_READONLY:case PAGE_READWRITE:case PAGE_WRITECOPY:
   case PAGE_EXECUTE_READ:case PAGE_EXECUTE_READWRITE:case PAGE_EXECUTE_WRITECOPY:break;
   default:return false;
  }
  const auto start=reinterpret_cast<std::uintptr_t>(region.BaseAddress);
  if(region.RegionSize>(std::numeric_limits<std::uintptr_t>::max)()-start)return false;
  const auto next=start+region.RegionSize;if(next<=cursor)return false;cursor=next;
 }
 return true;
}
template<class T> bool read(const void* pointer,T& value){
 static_assert(std::is_trivially_copyable_v<T>);
 if(!readable(pointer,sizeof(T)))return false;
 std::memcpy(&value,pointer,sizeof(T));return true;
}
inline bool executable(const void* pointer){
 MEMORY_BASIC_INFORMATION region{};
 return pointer&&VirtualQuery(pointer,&region,sizeof(region))&&region.State==MEM_COMMIT&&
    !(region.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&
    (region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY));
}
}
