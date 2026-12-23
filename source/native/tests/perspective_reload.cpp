#include "ReloadPolicy.h"
#include <cassert>
#include <cmath>
#include <iostream>

static void equal(ReloadTiming a,ReloadTiming b){
    assert(a.length==b.length&&a.sound==b.sound&&a.attach==b.attach);
}
int main(){
    unsigned checks=0;
    // Active, retired and positional save-table entries all share one action
    // clock per posture. A view change must not select a faster reload clock.
    for(unsigned i=0;i<variants.size();++i)for(bool sneak:{false,true}){
        equal(reloadTiming(i,true,sneak),reloadTiming(i,false,sneak));
        equal(cycleTiming(true,sneak,i),cycleTiming(false,sneak,i));checks+=2;
    }
    assert(reloadTiming(0,true,false).length==2.5);
    assert(reloadTiming(0,true,true).length==2.5);
    // Editable runtime TP values are the single source, not a copied FP value.
    const auto previous=variants[0].thirdLength;
    variants[0].thirdLength=3.75;
    assert(reloadTiming(0,true,false).length==3.75&&reloadTiming(0,false,false).length==3.75);
    variants[0].thirdLength=previous;
    const auto traits=hazeGun::traits[0];
    hazeGun::traits[0].reloadFirst={99,98,97};
    equal(reloadTiming(0,true,false),reloadTiming(0,false,false));
    hazeGun::traits[0].reloadThird={4,.3,.7};
    hazeGun::traits[0].reloadThirdSneak={5,.4,.8};
    equal(reloadTiming(0,true,false),{4,.3,.7});
    equal(reloadTiming(0,true,true),{5,.4,.8});
    hazeGun::traits[0].cycleThird={2,.2,.4};
    hazeGun::traits[0].cycleThirdSneak={3,.3,.5};
    equal(cycleTiming(true,false,0),{2,.2,.4});
    equal(cycleTiming(true,true,0),{3,.3,.5});
    hazeGun::traits[0]=traits;
    std::cout<<"perspective_reload: "<<checks+8<<" checks passed\n";
}
