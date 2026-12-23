#include "../src/AdsPolicy.h"
#include "../src/AdsProfile.h"
#include "../src/SettingsPolicy.h"
#include "../src/BallisticPolicy.h"
#include "../../marksmanship/src/MovementPolicy.h"
#include "../../marksmanship/src/PowerTimePolicy.h"
#include <cassert>
#include <sstream>
#include <vector>
#include <limits>
using namespace hazeADS;
using namespace haze::marksmanship;
bool near(float a,float b){return std::abs(a-b)<.00005f;}
int main(){
    for(unsigned cls=0;cls<6;++cls){
        assert(supported(cls));
        for(Mode mode:{Mode::hold,Mode::toggle}){
            State s;CycleReturn resume;
            s.edge(true,mode,true,0xCC001011);assert(s.active);
            resume.weapon=s.weapon;s.cancel(); // automatic cycle suspends the pose
            for(int i=0;i<50;++i)assert(!resume.advance(mode,s.down,true,0xCC001011,true));
            assert(resume.advance(mode,s.down,true,0xCC001011,false));
            assert(!resume.advance(mode,s.down,true,0xCC001011,false)); // no duplicate restore
            resume.weapon=0xCC001011;
            assert(!resume.advance(mode,true,true,0xCC00101A,false)&&!resume.weapon); // equip
            resume.weapon=0xCC001011;
            assert(!resume.advance(mode,true,false,0xCC001011,false)&&!resume.weapon); // exhausted/blocked
            resume.weapon=0xCC001011;
            assert(resume.advance(mode,false,true,0xCC001011,false)==(mode==Mode::toggle));
        }
    }
    // only the player's own ADS exit counts.
    {
        State h;h.edge(true,Mode::hold,true,1);h.edge(false,Mode::hold,false,0);assert(!h.active&&h.userExits==1); // hold release
        h.edge(false,Mode::hold,false,0);assert(h.userExits==1); // repeated up while inactive
        h.edge(true,Mode::hold,true,1);h.cancel();assert(h.userExits==1); // stamina/sprint/menu/equip cancel
        h.edge(false,Mode::hold,false,0);assert(h.userExits==1); // release after an automatic cancel is not an exit
        h.edge(true,Mode::hold,true,1);h.advance(.1,Mode::hold,5,false,1);assert(!h.active&&h.userExits==1); // eligibility lost
        h.edge(false,Mode::hold,false,0);
        h.edge(true,Mode::hold,true,1);h.advance(.1,Mode::hold,5,true,2);assert(!h.active&&h.userExits==1); // weapon changed
        State t;t.edge(true,Mode::toggle,true,1);t.edge(false,Mode::toggle,true,1);assert(t.active&&t.userExits==0);
        t.edge(true,Mode::toggle,true,1);assert(!t.active&&t.userExits==1); // toggle press off
        t.edge(false,Mode::toggle,true,1);t.edge(true,Mode::toggle,true,1);t.advance(6,Mode::toggle,5,true,1);assert(!t.active&&t.userExits==1); // timeout
        t.edge(false,Mode::toggle,true,1);t.edge(true,Mode::toggle,false,1);assert(!t.active&&t.userExits==1); // ineligible press
        t.edge(false,Mode::toggle,true,1);t.edge(true,Mode::toggle,true,1);t.reset();assert(!t.active&&t.userExits==1); // reset (load/menu)
    }
    // the ADS profile alone zooms; Eagle Eye / Argos Eye only slow time.
    for(unsigned rank:{1u,2u,3u})assert(near(totalZoom(1.4f,zoomPerkBonus(3,rank)),1.4f)&&near(totalZoom(1.6f,zoomPerkBonus(4,rank)),1.6f));
    for(unsigned cls:{0u,1u,2u,5u})assert(zoomPerkBonus(cls,3)==0&&aimTimeScale(cls,3)==1);
    assert(aimTimeScale(3,0)==1&&aimTimeScale(3,1)==.8f&&aimTimeScale(3,2)==.6f);
    assert(aimTimeScale(4,1)==.75f&&aimTimeScale(4,2)==.5f&&aimTimeScale(4,3)==.25f);
    ZoomLease camera;float fov=90;camera.update(true,fov,1.6f);
    camera.update(true,fov,2.5607843f);assert(near(fov,zoomFov(90,2.5607843f)));
    for(int i=0;i<10000;++i)camera.update(true,fov,2.5607843f);
    camera.update(false,fov);assert(fov==90); // changing perks never compounds FOV
    camera.update(true,fov,1.6f);fov=80;camera.update(true,fov,2.56f);camera.update(false,fov);assert(fov==80);
    PowerTimePolicy time;
    assert(time.external(.8f)==.8f);
    assert(near(time.aim(.75f,.8f),.6f)); // external slow + ADS
    assert(time.change(Power::deadEye,1,.6f)==.2f); // rank 1, absolute power priority
    assert(time.external(1)==.2f); // native bow ending cannot clear active power
    assert(time.change(Power::deadEye,2,.2f)==.1f); // rank 2: user-approved 90% slow
    assert(time.external(1)==.1f); // rank 2 also overrides the external request
    assert(time.change(Power::none,0,.1f)==.75f); // return to ADS
    assert(time.aim(1,.75f)==1); // exit restores latest external request
    time.aim(.5f,1);assert(time.external(0)==0); // pause is not overwritten
    assert(time.aim(1,0)==1); // don't save paused zero as baseline
    for(int fps:{15,30,60,144}){
        float stamina=100;
        for(int frame=0;frame<fps*5;++frame)stamina-=staminaUse(1.f/fps,10,stamina);
        assert(std::abs(stamina-50)<.002f); // real delta, not slowed game delta
        for(int frame=0;frame<fps*10;++frame)stamina-=staminaUse(1.f/fps,10,stamina);
        assert(stamina==0); // no underflow or refund
    }
    assert(staminaUse(0,10,100)==0&&staminaUse(-1,10,100)==0&&staminaUse(10,10,3)==3);
    assert(staminaUse(std::numeric_limits<float>::quiet_NaN(),10,100)==0);
    for(float reduction:{0.f,.3f,.6f,.95f})for(float foreign:{50.f,100.f,120.f}){
        float slow[5][2]={{80,115},{80,115},{80,135},{80,115},{45,45}};
        float normal[5][2]={{80,370},{80,370},{80,370},{80,370},{60,60}};
        restoreMovementSpeeds(slow,normal,1); // only fresh firing query data
        assert(slow[4][0]==45&&slow[2][1]==370);
        assert(near(slow[2][1]*adsSpeedValue(foreign,true,reduction)/100,370*foreign/100*(1-reduction)));
        assert(near(adsSpeedValue(foreign,false,reduction),foreign));
    }
    // The original recovery-perk contracts remain limited to loading actions.
    for(auto cls:{WeaponClass::assault,WeaponClass::smg,WeaponClass::pistol,WeaponClass::dmr,WeaponClass::sniper,WeaponClass::shotgun})
        assert(movementRecovery(cls,false,false,1)==0);
    assert(movementRecovery(WeaponClass::sniper,true,true,1)==.5f);
    ZoomProfiles profiles;std::istringstream ini("[Zoom]\nDefault=1.25\n0x1011=1.6\n[SniperHipSpread]\n0x1011=1.5\n0x1012=nan\n0x1013=-1\n");
    assert(profiles.load(ini,[](unsigned){return true;})==2);
    assert(profiles.hipSpread(0x1011)==1.5f&&profiles.get(0x1011)==1.6f);
    std::vector<float> v(36,0);v[4]=1;v[5]=1;v[10]=47;v[18]=v[21]=v[30]=1;v[27]=5;v[34]=60;v[35]=10;
    assert(ufg::settingsReady(v));v[34]=96;assert(!ufg::settingsReady(v));v[34]=60;v[35]=0;assert(!ufg::settingsReady(v));
    v[35]=10;v[34]=std::numeric_limits<float>::quiet_NaN();assert(!ufg::settingsReady(v));
}
