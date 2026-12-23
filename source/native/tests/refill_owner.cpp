#include "../../marksmanship/src/PerkPolicy.h"
#include "../src/Magazine.h"
#include <cstdio>
#include <cstdlib>
static unsigned checks=0;
static void check(bool ok,const char* why){++checks;if(!ok){std::printf("FAIL: %s\n",why);std::exit(1);}}
static bool accepts(unsigned expected,unsigned owner,unsigned current,unsigned cached,unsigned worn){
#ifdef HAZE_BEFORE
    // Original PapyrusMessages/Update guard: equipped() && gun FormID == request.
    return expected&&expected==current;
#else
    return haze::marksmanship::refillOwnerMatches(expected,owner,current,cached,worn);
#endif
}
static void apply(ufg::Magazine& mag,unsigned expected,unsigned owner,unsigned current,unsigned cached,unsigned worn){
    if(accepts(expected,owner,current,cached,worn))mag.refillUpToCapacity(30,3);
}
int main(){
    constexpr unsigned gun=0x1234,other=0x1235,A=17,B=18;
    ufg::Magazine a,b;a.capacity=b.capacity=10;a.loaded=b.loaded=2;
    // Proc from A is queued; B with the same WEAP is equipped before execution.
    apply(b,gun,A,gun,B,B);
    check(b.loaded==2,"queued refill must not move from modified A to same-WEAP B");
    apply(a,gun,A,gun,A,A);check(a.loaded==5,"same modified instance still gains three reserved rounds");
    check(!accepts(gun,A,gun,A,B),"reject physical equip changed before cached owner sync");
    check(!accepts(gun,A,gun,B,A),"reject magazine cache belongs to different instance");
    check(!accepts(gun,0,gun,B,B),"unmodified proc cannot transfer to modified gun");
    check(!accepts(gun,A,gun,0,0),"modified proc cannot transfer to unmodified gun");
    check(accepts(gun,0,gun,0,0),"unmodified shared ledger semantics preserved");
    check(!accepts(gun,A,other,A,A),"different WEAP rejected");
    check(!accepts(0,0,0,0,0),"no weapon rejected");
    // Endless can wait for the active Fire transaction: revalidate again later.
    check(accepts(gun,A,gun,A,A),"accepted pending refill initially belongs to A");
    apply(b,gun,A,gun,B,B);check(b.loaded==2,"pending refill also rechecks owner at consumption");
    // Same owner keeps the existing cap/inventory reservation (no ammo creation).
    a.loaded=9;apply(a,gun,A,gun,A,A);check(a.loaded==10,"capacity still caps refill");
    std::printf("refill_owner: %u checks pass; queue/cached/live ownership\n",checks);
}
