#include "../../marksmanship/src/MovementPolicy.h"
#include <cassert>
#include <limits>
using namespace haze::marksmanship;
int main(){
    float input[5][2]={{100,200},{110,220},{120,240},{130,260},{14,28}};
    float output[5][2]{};
    auto fresh=[&]{for(unsigned d=0;d<5;++d)for(unsigned g=0;g<2;++g)output[d][g]=input[d][g];};
    fresh();scaleAdsMovementSpeeds(output,false);
    for(unsigned d=0;d<5;++d)for(unsigned g=0;g<2;++g)assert(output[d][g]==input[d][g]);
    for(unsigned query=0;query<1000;++query){
        fresh();scaleAdsMovementSpeeds(output,true);
        for(unsigned d=0;d<4;++d)for(unsigned g=0;g<2;++g)assert(std::abs(output[d][g]-input[d][g]*.4f)<.0001f);
        assert(output[4][0]==input[4][0]&&output[4][1]==input[4][1]);
    }
    // Reload recovery composes first, then ADS reduces its result by 60%.
    fresh();float ready[5][2]={{200,400},{220,440},{240,480},{260,520},{30,60}};
    restoreMovementSpeeds(output,ready,.5f);scaleAdsMovementSpeeds(output,true);
    for(unsigned d=0;d<4;++d)for(unsigned g=0;g<2;++g)assert(std::abs(output[d][g]-input[d][g]*1.5f*.4f)<.0001f);
    assert(output[4][0]==14&&output[4][1]==28);
    // Zero, negative and nonfinite values must retain engine sentinel meaning.
    output[0][0]=0;output[0][1]=-1;output[1][0]=std::numeric_limits<float>::infinity();output[1][1]=std::numeric_limits<float>::quiet_NaN();
    scaleAdsMovementSpeeds(output,true);
    assert(output[0][0]==0&&output[0][1]==-1&&std::isinf(output[1][0])&&std::isnan(output[1][1]));
    // ADS composes with the current engine movement profile. It does not
    // normalize a drawn-bow penalty or accidentally apply its own factor twice.
    assert(std::abs(135.f*adsSpeedValue(100,true)/100.f-54.f)<.0001f);
    assert(135.f*adsSpeedValue(100,false)/100.f==135.f);
    assert(std::abs(370.f*adsSpeedValue(100,true)/100.f-148.f)<.0001f);
    assert(movementRecovery(WeaponClass::assault,false,false,3)==0);
    assert(movementRecovery(WeaponClass::assault,true,false,3)==1);
    MovementProbeGate probe;
    assert(!probe.advance(.1f,0x1234,0));
    assert(!probe.advance(.1f,0x1234,0));
    // A new gesture invalidates the previous idle dwell.
    assert(!probe.advance(.1f,0x1234,2));
    assert(!probe.advance(.1f,0x1234,2));
    assert(!probe.advance(.1f,0x1234,2));
    assert(probe.advance(.1f,0x1234,2));
    for(unsigned n=0;n<500;++n)assert(!probe.advance(.1f,0x1234,2));
    assert(probe.samples==1);
    assert(!probe.advance(10.f,0,0)); // paused/unequipped
    assert(!probe.advance(10.f,0x1234,3)); // no instant catch-up sample
    assert(!probe.advance(-1.f,0x1234,3));
    assert(!probe.advance(std::numeric_limits<float>::quiet_NaN(),0x1234,3));
    for(unsigned n=0;n<1000;++n)probe.advance(.1f,0x1234,((n/5)%2)+2);
    assert(probe.samples==24); // no unbounded fire log or engine queries
}
