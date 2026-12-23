#include "../src/AdsProfile.h"
#include "../src/BallisticPolicy.h"
#include "../src/SettingsPolicy.h"
#include <cassert>
#include <array>
#include <fstream>
#include <sstream>
#include <cmath>

using hazeADS::ZoomProfiles;
bool near(float a,float b){return std::abs(a-b)<.000001f;}
bool allowed(unsigned id){return id==0x801||(id>=0x1000&&id<=0x102D&&id!=0x1002&&id!=0x1014&&id!=0x1018);}
int main(int argc,char** argv){
    ZoomProfiles p;
    std::istringstream entries("[Zoom]\nDefault=1.25\n0x1011=1.6\n[SpreadMultiplier]\nDefault=0.7\n0x801=0.5\n0x1011=0\n0x1000=1\n0x1001=0.3 ; last valid entry survives rejection\n0x1001=-0.1\n0x1004=1.01\n0x100D=nan\n0x100E=inf\n0x100F=0.5junk\n0x1014=0.2\ninvalid=0.2\n[SniperHipSpread]\n0x1011=1.5\n");
    assert(p.load(entries,allowed)==7);
    assert(near(p.get(0x1011),1.6f)&&p.hipSpread(0x1011)==1.5f);
    assert(near(p.spreadMultiplier(0x801),.5f));
    assert(p.spreadMultiplier(0x1011)==0&&p.spreadMultiplier(0x1000)==1);
    assert(near(p.spreadMultiplier(0x1001),.3f)&&near(p.spreadMultiplier(0x1004),.7f));
    assert(p.aimedSpread.size()==4&&near(p.spreadMultiplier(0x102D),.7f));
    // Values that affect spread must not overwrite zoom/hip configuration.
    std::istringstream defaults("[SpreadMultiplier]\nDefault=0.4\nDefault=2\n[Ignored]\nDefault=0\n0x801=0\n");
    assert(p.load(defaults,allowed)==1&&near(p.spreadMultiplier(0x801),.4f));
    assert(p.weapons.empty()&&p.sniperHip.empty()&&p.aimedSpread.empty()&&p.fallback==1.25f);
    // Earlier installations lacking the new section retain their zoom settings.
    std::istringstream old("[Zoom]\n0x1000=1.5\n[SniperHipSpread]\n0x1011=1.5\n");
    assert(p.load(old,allowed)==0&&p.get(0x1000)==1.5f&&near(p.spreadMultiplier(0x1000),.7f));
    // Explicit split factors override legacy weapon values regardless of INI
    // section order; a missing split side inherits the previous multiplier.
    std::istringstream split("[BaseSpreadMultiplier]\nDefault=0.6\n0x801=0.25\n0x1011=0\n[MaxSpreadMultiplier]\nDefault=0.8\n0x801=0.9\n0x1011=0\n0x1000=0.4\n[SpreadMultiplier]\nDefault=0.5\n0x801=0.7\n0x1001=0.3\n");
    assert(p.load(split,allowed)==0);
    assert(near(p.baseSpreadMultiplier(0x801),.25f)&&near(p.maxSpreadMultiplier(0x801),.9f));
    assert(p.baseSpreadMultiplier(0x1011)==0&&p.maxSpreadMultiplier(0x1011)==0);
    assert(near(p.baseSpreadMultiplier(0x1001),.3f)&&near(p.maxSpreadMultiplier(0x1001),.3f));
    assert(near(p.baseSpreadMultiplier(0x1000),.6f)&&near(p.maxSpreadMultiplier(0x1000),.4f));
    assert(near(p.baseSpreadMultiplier(0x102D),.6f)&&near(p.maxSpreadMultiplier(0x102D),.8f));
    std::istringstream reverse("[SpreadMultiplier]\n0x801=0.7\n[MaxSpreadMultiplier]\n0x801=0.9\n[BaseSpreadMultiplier]\n0x801=0.25\n0x801=2\n0x1000=-1\n0x1001=nan\n");
    assert(p.load(reverse,allowed)==3&&near(p.baseSpreadMultiplier(0x801),.25f)&&near(p.maxSpreadMultiplier(0x801),.9f));
    // With no new sections, previous per-weapon/default behavior is retained.
    std::istringstream legacy("[SpreadMultiplier]\nDefault=0.4\n0x801=0.2\n");
    assert(p.load(legacy,allowed)==0&&near(p.baseSpreadMultiplier(0x801),.2f)&&near(p.maxSpreadMultiplier(0x801),.2f));
    assert(near(p.baseSpreadMultiplier(0x1000),.4f)&&near(p.maxSpreadMultiplier(0x1000),.4f));
    // [FirstPersonSpreadMultiplier] - per gun, Default, range 0-1, .5 without the section.
    std::istringstream fp("[FirstPersonSpreadMultiplier]\nDefault=0.5\n0x1003=0.6\n0x1011=0\n0x1000=1.5\n[BaseSpreadMultiplier]\n0x1003=0.2\n");
    assert(p.load(fp,allowed)==1&&near(p.firstPersonSpread(0x1003),.6f)&&p.firstPersonSpread(0x1011)==0&&near(p.firstPersonSpread(0x1000),.5f));
    assert(near(p.baseSpreadMultiplier(0x1003),.2f)&&p.aimedFirstPerson.size()==2);
    std::istringstream fpDefault("[FirstPersonSpreadMultiplier]\nDefault=0.4\n");
    assert(p.load(fpDefault,allowed)==0&&near(p.firstPersonSpread(0x801),.4f));
    std::istringstream fpNone("[Zoom]\n0x1000=1.5\n");
    assert(p.load(fpNone,allowed)==0&&near(p.firstPersonSpread(0x801),.5f)&&p.aimedFirstPerson.empty());
    const ufg::GunTuning g{.45f,.4f,.12f,2.f,.4f,.7f,1.3f};
    // Fixed .12 increment: the user's equal/unequal ADS examples no longer
    // interpolate bloom. First-shot base stays unchanged by this-shot bloom.
    ufg::Bloom equal, splitBloom, hip;
    assert(near(equal.fire(g,10,false,false,.1f,.1f),.04f));
    assert(near(equal.amount,.12f));
    assert(near(equal.fire(g,10,false,false,.1f,.1f),.16f));
    assert(near(equal.amount,.16f));
    assert(near(equal.fire(g,10,false,false,.1f,.1f),.2f));
    assert(near(splitBloom.fire(g,10,false,false,.1f,.5f),.04f));
    assert(near(splitBloom.fire(g,10,false,false,.1f,.5f),.16f));
    assert(near(splitBloom.amount,.24f));
    assert(near(splitBloom.fire(g,10,false,false,.1f,.5f),.28f));
    assert(near(hip.fire(g,10,false,false),.4f));
    assert(near(hip.fire(g,10,false,false),.52f));
    // Saturation discards overflow, including sustained fire at the cap.
    for(int i=0;i<100;++i){
        assert(near(equal.fire(g,10,false,false,.1f,.1f),.2f));
        assert(near(equal.amount,.16f));
        assert(splitBloom.fire(g,10,false,false,.1f,.5f)<=1.f);
    }
    assert(near(splitBloom.amount,.96f));
    // Leaving ADS uses only retained bloom, not discarded shots. Re-entering
    // ADS trims an existing hip reserve to the reduced room before this shot.
    assert(near(equal.fire(g,10,false,false),.56f));
    assert(near(equal.amount,.28f));
    assert(near(equal.fire(g,10,false,false,.1f,.1f),.2f));
    assert(near(equal.amount,.16f));
    // Recovery is the same .4 per second, with no excess reserve delaying it.
    assert(near(equal.fire(g,10.2,false,false,.1f,.1f),.12f));
    assert(near(equal.amount,.16f));
    assert(near(equal.fire(g,11,false,false,.1f,.1f),.04f));
    // Matching retained amounts recover by the same real-time delta for hip,
    // equal ADS factors and unequal ADS factors (no saturation in this case).
    auto recovering=g;recovering.bloom=0;
    for(const auto factors:{std::pair{1.f,1.f},std::pair{.1f,.1f},std::pair{.1f,.5f}}){
        ufg::Bloom b;b.time=10;b.amount=.12f;
        const float base=std::min(recovering.maximum*factors.second,recovering.spread*factors.first);
        assert(near(b.fire(recovering,10.1,false,false,factors.first,factors.second),base+.08f));
        assert(near(b.amount,.08f));
        assert(near(b.fire(recovering,10.3,false,false,factors.first,factors.second),base));
        assert(near(b.amount,0.f));
    }
    // A zero cap clears retained bloom; high base vs low cap still saturates.
    ufg::Bloom zero, inverted;zero.amount=1.f;zero.time=10;
    for(int i=0;i<30;++i){assert(zero.fire(g,10,true,true,0.f,0.f)==0.f);assert(zero.amount==0.f);}
    assert(near(zero.fire(g,10,false,false),.4f));
    assert(near(inverted.fire(g,10,false,false,1.f,.1f),.2f)&&inverted.amount==0.f);
    // Stance/movement apply after the fixed increment, independently of ADS.
    for(bool crouch:{false,true})for(bool moving:{false,true}){
        ufg::Bloom b;const float stance=(crouch?g.crouch:1.f)*(moving?g.movement:1.f);
        assert(near(b.fire(g,10,crouch,moving,.1f,.5f),.04f*stance));
        assert(near(b.fire(g,10,crouch,moving,.1f,.5f),.16f*stance));
        assert(near(b.amount,.24f));
    }
    // Many state changes, frame intervals and saturated shots remain bounded.
    ufg::Bloom changing;double clock=10;
    for(int i=0;i<10000;++i){
        clock+=(i%5)*.01;
        const float baseScale=(i%3)*.1f,maxScale=(i%7)*.1f;
        const float cap=g.maximum*maxScale,base=std::min(cap,g.spread*baseScale);
        const bool crouch=i%2,moving=i%3;
        const float stance=(crouch?g.crouch:1.f)*(moving?g.movement:1.f);
        const auto timeBefore=changing.time;
        const auto amountBefore=changing.amount;
        const float preview=changing.sample(g,clock,crouch,moving,baseScale,maxScale).cone;
        assert(changing.time==timeBefore&&changing.amount==amountBefore);
        const float cone=changing.fire(g,clock,crouch,moving,baseScale,maxScale);
        assert(preview==cone);
        assert(cone>=base*stance-.000001f&&cone<=cap*stance+.000001f);
        assert(changing.amount>=0.f&&changing.amount<=cap-base+.000001f);
    }
    assert(ufg::reticleGap(0,0)==0&&ufg::reticleGap(12,0)==12);
    assert(ufg::reticleGap(4,1)==12&&ufg::reticleGap(4,2)==20);
    assert(ufg::reticleGap(30,99)==150);
    assert(ufg::reticleGap(4,0,2)==4&&ufg::reticleGap(4,2,2)==36);
    assert(ufg::reticleGap(0,1.06f,2)==2*ufg::reticleGap(0,1.06f,1));
    assert(ufg::reticleGap(0,99,2)==300&&ufg::reticleGap(30,99,2)==270);
    assert(ufg::reticleGap(4,2,.5f)==12);
    std::array<float,36> mcm{1,1,4,12,1,.92f,1,1,1,0,47,0,1,1,1,1,0,12,1,1,1,1,1,1,1,1,0,5,0,12,1,0,0,0,60,10};
    assert(ufg::settingsReady(mcm));
    mcm[17]=14;assert(!ufg::settingsReady(mcm));mcm[17]=13;assert(ufg::settingsReady(mcm));mcm[17]=12;   // N2: 13 = T crosshair
    mcm[29]=14;assert(!ufg::settingsReady(mcm));
    mcm[29]=12;mcm[18]=10.f;mcm[30]=10.f;assert(ufg::settingsReady(mcm));
    mcm[18]=10.01f;assert(!ufg::settingsReady(mcm));mcm[18]=10.f;
    mcm[30]=10.01f;assert(!ufg::settingsReady(mcm));mcm[30]=10.f;
    if(argc==2){
        std::ifstream shipped(argv[1]);assert(shipped);
        assert(p.load(shipped,allowed)==0&&p.aimedBaseSpread.size()==45&&p.aimedMaxSpread.size()==45);
        for(unsigned id:{0x1005u,0x1006u,0x1011u,0x1012u,0x102Cu})assert(p.baseSpreadMultiplier(id)==0&&p.maxSpreadMultiplier(id)==0);
        for(const auto& [id,factor]:p.aimedBaseSpread){
            assert(allowed(id));
            const bool sniper=id==0x1005||id==0x1006||id==0x1011||id==0x1012||id==0x102C;
            assert(std::isfinite(factor)&&factor>=0.f&&factor<=1.f);
            assert(std::isfinite(p.maxSpreadMultiplier(id))&&p.maxSpreadMultiplier(id)>=0.f&&p.maxSpreadMultiplier(id)<=1.f);
            if(sniper)assert(factor==0.f&&p.maxSpreadMultiplier(id)==0.f);
        }
    }
}
