#include "../src/NearRelay.h"
#include <iostream>
#include <stdexcept>
using namespace hazeNearRelay;
void check(bool value){if(!value)throw std::runtime_error("near relay check failed");}
__declspec(noinline) int target(int x){return x*3+7;}
int main(){
 constexpr std::uintptr_t base=0x7FFA70000000ull;
 std::array<std::uintptr_t,4> calls{base+0x23779,base+0x238cd,base+0x6A1E3,base+0x6A8C8};
 auto oldPool=base-0x80000000ull;
 for(auto c:calls)check(!displacement(c+5,oldPool));
 auto b=bounds(calls,128,0x7FFFFFFEFFFFull);check(b.has_value());
 // VirtualQuery may report a free region whose base precedes the search cursor.
 auto p=candidate(b->low,oldPool-0x100000,base,*b,128,65536);check(p&&*p>=b->low);
 for(auto c:calls)check(displacement(c+5,*p).has_value());
 check(displacement(base,base+0x7FFFFFFF).has_value());check(!displacement(base,base+0x80000000));
 check(displacement(base,base-0x80000000).value()==INT32_MIN);check(!displacement(base,base-0x80000001));
 check(!bounds({},128,0x7FFFFFFEFFFFull));check(!allocate({},128));
 check(!candidate(100,0,110,{100,200},128,64));
 check(!call(base,oldPool));
 auto caller=static_cast<std::uint8_t*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));check(caller);
 std::array<std::uintptr_t,1> actual{reinterpret_cast<std::uintptr_t>(caller+4)};
 auto relay=allocate(actual,128);check(relay);
 auto stub=jump(reinterpret_cast<std::uintptr_t>(target));std::memcpy(relay,stub.data(),stub.size());
 const std::uint8_t prefix[]{0x48,0x83,0xEC,0x28},suffix[]{0x48,0x83,0xC4,0x28,0xC3};
 auto branch=call(actual[0],reinterpret_cast<std::uintptr_t>(relay));check(branch.has_value());
 std::memcpy(caller,prefix,4);std::memcpy(caller+4,branch->data(),5);std::memcpy(caller+9,suffix,5);
 FlushInstructionCache(GetCurrentProcess(),relay,128);FlushInstructionCache(GetCurrentProcess(),caller,4096);
 auto fn=reinterpret_cast<int(*)(int)>(caller);check(fn(11)==40&&fn(-3)==-2);
 VirtualFree(caller,0,MEM_RELEASE);VirtualFree(relay,0,MEM_RELEASE);
 std::cout<<"PASS: old placement rejected, containing-region clamp, rel32 signed boundaries, all-call intersection, allocation failure, executable relay ABI\n";
}
