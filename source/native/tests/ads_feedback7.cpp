#include "../src/ReticleSettings.h"
#include <sstream>
#include <cassert>
int main(){
    hazeADS::Reticles r;
    assert(r.dynamicSpread&&r.baseGap==0.f&&r.spreadDisplayScale==1.f);
    std::istringstream spreadSettings("[Crosshair]\nbDynamicSpread=0\nfBaseGap=12\nfSpreadDisplayScale=2\n[ADSCrosshair]\nfBaseGap=25\nfSpreadDisplayScale=1\n");
    assert(hazeADS::readReticles(spreadSettings,r)==3&&!r.dynamicSpread&&r.baseGap==12.f&&r.spreadDisplayScale==2.f);
    std::istringstream invalidSpread("[Crosshair]\nbDynamicSpread=2\nfBaseGap=31\nfSpreadDisplayScale=2.01\nfSpreadDisplayScale=0.49\nfSpreadDisplayScale=nan\n");
    assert(hazeADS::readReticles(invalidSpread,r)==0&&!r.dynamicSpread&&r.baseGap==12.f&&r.spreadDisplayScale==2.f);
    std::istringstream resetSpread("[Crosshair]\nfSpreadDisplayScale=1\n");
    assert(hazeADS::readReticles(resetSpread,r)==1&&r.spreadDisplayScale==1.f);
    std::istringstream defaults("[Crosshair]\niStyle=4\nfScale=1.5\niColor=2\n[ADSCrosshair]\niStyle=7\nfScale=3\n[ClassCrosshair]\niHipAssault=0\nfHipScaleAssault=0\n");
    assert(hazeADS::readReticles(defaults,r)==7);
    assert(r.select(false,0).style==4&&r.select(false,0).scale==1.5f);
    constexpr const char* names[]{"Assault","SMG","Pistol","DMR","Sniper","Shotgun"};
    for(unsigned i=0;i<6;++i){
        std::ostringstream text;text<<"[ClassCrosshair]\niHip"<<names[i]<<"="<<i+2<<"\niADS"<<names[i]<<"="<<13-i<<"\nfHipScale"<<names[i]<<"="<<i+2<<"\nfADSScale"<<names[i]<<"="<<10-i<<"\n";
        std::istringstream saved(text.str());assert(hazeADS::readReticles(saved,r)==4);
        assert(r.select(false,i).style==i+1&&r.select(true,i).style==12-i);
        assert(r.select(false,i).scale==float(i+2)&&r.select(true,i).scale==float(10-i));
    }
    std::istringstream bad("[ClassCrosshair]\niHipAssault=-1\niHipSMG=15\nfHipScaleAssault=nan\nfADSScaleSMG=0.1\niADSSMG=4junk\niHipDMR=1.5\n[Crosshair]\nfScale=11\n");
    assert(hazeADS::readReticles(bad,r)==0);
    // N2: style 13 = T crosshair (common 0-13, class 0-14 where 0 = common)
    std::istringstream tee("[Crosshair]\niStyle=13\n[ADSCrosshair]\niStyle=14\n[ClassCrosshair]\niHipPistol=14\n");
    assert(hazeADS::readReticles(tee,r)==2&&r.hip.style==13&&r.hipStyles[2]==13);
    std::istringstream reset("[ClassCrosshair]\niHipAssault=0\nfHipScaleAssault=0\n");
    assert(hazeADS::readReticles(reset,r)==2&&r.select(false,0).style==4&&r.select(false,0).scale==1.5f);
    // No release of someone else's state, reload/pump/bolt or live shot.
    for(unsigned attack=0;attack<16;++attack){
        assert(hazeADS::sprintMayReleasePose(true,true,false,attack)==(attack>=8&&attack<=10));
        assert(!hazeADS::sprintMayReleasePose(false,true,false,attack));
        assert(!hazeADS::sprintMayReleasePose(true,false,false,attack));
        assert(!hazeADS::sprintMayReleasePose(true,true,true,attack));
    }
    // A released hold cannot continue drain eligibility or regain ADS itself.
    hazeADS::State state;state.edge(true,hazeADS::Mode::hold,true,42);
    state.edge(false,hazeADS::Mode::hold,true,42);
    for(int i=0;i<100;++i){state.advance(.016,hazeADS::Mode::hold,5,true,42);assert(!state.active);}
    // Native zoom is isolated only for the exact active TPS control context.
    // Hip-fire/late zoom animation events still cannot start vanilla zoom.
    assert(hazeADS::suppressNativeZoom(true,9,42,42));
    assert(!hazeADS::suppressNativeZoom(false,9,42,42));
    assert(hazeADS::suppressNativeZoom(true,0,42,42));
    assert(!hazeADS::suppressNativeZoom(true,8,42,42));
    assert(!hazeADS::suppressNativeZoom(true,9,0,42));
    assert(!hazeADS::suppressNativeZoom(true,9,42,99));
}
