#include "../src/AdsPolicy.h"
#include "../src/AdsProfile.h"
#include "../src/BallisticPolicy.h"
#include "../src/GiftCatalog.h"
#include "../src/StoryPolicy.h"
#include "../src/Magazine.h"
#include "../src/SettingsPolicy.h"
#include <cassert>
#include <set>
#include <iostream>
#include <sstream>
#include <vector>
using namespace hazeADS;
int main(){
    State s;
    s.edge(true,Mode::hold,true,1);assert(s.active&&s.weapon==1);
    s.advance(20,Mode::hold,5,true,1);assert(s.active); // hold ignores timeout
    s.edge(false,Mode::hold,true,1);assert(!s.active);
    s.edge(true,Mode::hold,false,1);assert(!s.active); // ineligible gameplay gate
    s.edge(false,Mode::hold,false,1);
    s.edge(true,Mode::toggle,true,1);s.edge(false,Mode::toggle,true,1);
    s.advance(4.9,Mode::toggle,5,true,1);assert(s.active);
    s.shot(2);s.advance(.2,Mode::toggle,5,true,1);assert(!s.active); // other gun cannot reset
    s.edge(true,Mode::toggle,true,1);s.edge(false,Mode::toggle,true,1);
    s.advance(4.9,Mode::toggle,5,true,1);s.shot(1);s.advance(4.9,Mode::toggle,5,true,1);assert(s.active);
    s.edge(true,Mode::toggle,true,1);assert(!s.active); // second click off
    s.reset();s.edge(true,Mode::hold,true,1);s.cancel();
    s.edge(true,Mode::hold,true,1);assert(!s.active); // cannot resume while same hold
    s.edge(false,Mode::hold,true,1);s.edge(true,Mode::hold,true,1);assert(s.active);
    s.advance(.1,Mode::hold,5,true,2);assert(!s.active); // weapon switch
    for(Mode mode:{Mode::hold,Mode::toggle}){
        s.reset();s.edge(true,mode,true,1);s.advance(.01,mode,5,false,1);assert(!s.active);
    }
    ufg::GunTuning t{.5f,.4f,.2f,2.f,.3f,.7f,1.5f};
    auto hip=tune(t,false),aim=tune(t,true);
    assert(hip.spread==t.spread&&hip.maximum==t.maximum);
    assert(std::abs(aim.spread-.28f)<1e-6&&std::abs(aim.maximum-1.4f)<1e-6);
    assert(aim.recoil==t.recoil&&aim.bloom==t.bloom&&aim.recovery==t.recovery&&aim.crouch==t.crouch&&aim.movement==t.movement);
    ufg::Bloom bh,ba;assert(std::abs(ba.fire(aim,1,true,true)/bh.fire(t,1,true,true)-.7f)<1e-6);
    for(bool crouch:{false,true})for(bool moving:{false,true}){
        ufg::Bloom hipBloom,aimBloom;
        const float expected=t.spread*.7f*(crouch?t.crouch:1.f)*(moving?t.movement:1.f);
        assert(std::abs(aimBloom.fire(aim,1,crouch,moving)-expected)<1e-6);
        assert(std::abs(aimBloom.fire(aim,2,crouch,moving)/hipBloom.fire(t,2,crouch,moving)-.7f)<1e-6);
    }
    for(int i=0;i<100;++i){bh.fire(t,1,true,true);ba.fire(aim,1,true,true);}
    assert(std::abs(ba.fire(aim,1,true,true)/bh.fire(t,1,true,true)-.7f)<1e-6);
    for(float start:{60.f,75.f,90.f,110.f}){
        float fov=start;ZoomLease lease;lease.update(true,fov);float once=fov;
        for(int i=0;i<1000;++i)lease.update(true,fov);
        assert(fov==once&&fov<start);
        const float rad=.0174532925199433f;
        assert(std::abs(std::tan(start*rad/2)/std::tan(fov*rad/2)-1.25f)<1e-5);
        lease.update(false,fov);assert(fov==start);
        lease.update(true,fov);fov=80;lease.update(true,fov);assert(fov==80&&!lease.owned);
        lease.update(false,fov);assert(fov==80); // external mod's FOV preserved
        fov=start;lease.update(true,fov,4.f);const float four=fov;   // the base FOV written again: the same zoom, no compounding
        for(int i=0;i<100;++i){fov=start;if(i&1)assert(lease.hold(fov));else lease.update(true,fov,4.f);assert(fov==four&&lease.owned);}
        assert(lease.held==100&&!lease.hold(fov));fov=start-3;assert(!lease.hold(fov));lease.update(true,fov,4.f);assert(!lease.owned&&fov==start-3);
        lease.update(false,fov);assert(fov==start-3&&lease.held==0&&!lease.hold(fov));
    }
    ZoomProfiles profiles;
    std::istringstream ini("[Other]\nDefault=2\n[Zoom]\nDefault=1.25\n0x000801=1.5 ; HK416\n4096=1.25\n0x1014=2\n0x1001=nan\n0x1004=21\n0x100D=1.4junk\nBAD=2\n");
    assert(profiles.load(ini,[](unsigned id){return id==0x801||id==0x1000||id==0x1001||id==0x1004||id==0x100D;})==5);
    assert(profiles.get(0x801)==1.5f&&profiles.get(0x1000)==1.25f&&profiles.get(0x1004)==1.25f&&profiles.weapons.size()==2);
    float invalidFov=90;ZoomLease invalidLease;invalidLease.update(true,invalidFov,0);assert(invalidFov==90&&!invalidLease.owned);
    SprintEntry pending;
    pending.request(1);assert(!pending.advance(.1,Mode::hold,true,true,1,true));
    assert(pending.advance(.1,Mode::hold,true,true,1,false)&&!pending.weapon);
    pending.request(1);assert(!pending.advance(.1,Mode::hold,false,true,1,false)&&!pending.weapon);
    pending.request(1);assert(pending.advance(.1,Mode::toggle,false,true,1,false));
    for(bool context:{false,true}){pending.request(1);assert(!pending.advance(.1,Mode::hold,true,context,2,false)&&!pending.weapon);}
    pending.request(1);assert(!pending.advance(.5,Mode::hold,true,true,1,true)&&!pending.weapon);
    Reticles reticles{{2,1.3f},{5,.8f}};
    assert(reticles.select(false)==reticles.hip&&reticles.select(true)==reticles.aim);
    // Each class selects hip/ADS shape and size independently; common defaults
    // and state-specific colors survive a legacy MCM packet or class fallback.
    reticles.hip.color=1;reticles.aim.color=4;
    for(unsigned i=0;i<6;++i){
        assert(reticles.select(false,i)==reticles.hip&&reticles.select(true,i)==reticles.aim);
        reticles.hipStyles[i]=int(i);reticles.aimStyles[i]=int(12-i);
        reticles.hipScales[i]=.5f+.5f*i;reticles.aimScales[i]=10.f-.5f*i;
    }
    for(unsigned i=0;i<6;++i){
        const auto hipChoice=reticles.select(false,i),adsChoice=reticles.select(true,i);
        assert(hipChoice.style==i&&hipChoice.scale==.5f+.5f*i&&hipChoice.color==1);
        assert(adsChoice.style==12-i&&adsChoice.scale==10.f-.5f*i&&adsChoice.color==4);
    }
    reticles.hipStyles[0]=-1;assert(reticles.select(false,0).style==2&&reticles.select(false,0).scale==.5f);
    reticles.aimScales[0]=0;assert(reticles.select(true,0).style==12&&reticles.select(true,0).scale==.8f);
    assert(reticles.select(false,6)==reticles.hip&&reticles.select(true,999)==reticles.aim);
    reticles.clearClasses();for(unsigned i=0;i<6;++i)assert(reticles.select(false,i)==reticles.hip&&reticles.select(true,i)==reticles.aim);
    for(unsigned i=0;i<6;++i)assert(supported(i));assert(!supported(6));
    const auto gifts=hazeStory::giftCatalog([](unsigned id){for(auto row:merchantGuns)if(row.local==id)return row.level==1;return false;});std::set<unsigned> seen;
    unsigned eligible=0;for(const auto& row:merchantGuns)if(row.available&&row.level==1)++eligible;
    assert(gifts.size()==eligible&&gifts.size()==11);   // Beryl is T3 (not a starting gift)
    for(auto g:gifts){assert(seen.insert(g.weapon).second);bool matched=false;
        for(auto v:variants)if(v.id==g.weapon){assert(g.ammo==hazeAmmo::standard(v.cal));assert(g.rounds==hazeStory::giftRounds[v.cal]);matched=true;}
        assert(matched);
    }
    hazeStory::State story{1,1,0,0,20,0,0};assert(hazeStory::reserveGift(story,true));assert(!hazeStory::reserveGift(story,true));
    assert(hazeStory::giftCommitted(0,1,0,120,120));assert(!hazeStory::giftCommitted(0,1,0,119,120));
    assert(!hazeStory::giftEligible(hazeStory::upgrade({1,1,1,0,100,0})));
    assert(!hazeStory::inventoryRoom(0,2147483640,120));
    // The common ADS interruption must keep each shell already inserted and
    // must never make an interrupted bolt/pump ready to fire.
    for(bool cycle:{false,true})for(int loaded:{0,1,4,7}){
        ufg::Magazine m;m.capacity=7;m.loaded=loaded;m.reloading=true;m.cycling=cycle;m.needsCycle=cycle;m.attached=true;m.ended=true;
        m.cancel();assert(m.loaded==loaded&&!m.reloading&&!m.cycling&&!m.attached&&!m.ended);
        assert(m.needsCycle==cycle&&m.cycleBlocked==cycle);
        if(cycle)assert(m.request(100,.1)==0);
    }
    std::array<float,29> packet{1,1,4,12,1,.92f,1,1,1,0,47,0,1,1,1,1,0,0,1,1,1,1,1,1,1,1,0,5,0};
    assert(ufg::settingsReady(packet));packet[27]=0;assert(ufg::settingsReady(packet));packet[27]=500;assert(ufg::settingsReady(packet));packet[27]=5;   // review C-L17: retired toggle timeout is not range-checked
    packet[28]=-1;assert(!ufg::settingsReady(packet));
    std::array<float,31> reticlePacket{};packet[28]=0;
    std::copy(packet.begin(),packet.end(),reticlePacket.begin());reticlePacket[29]=7;reticlePacket[30]=1.5;
    for(int style=0;style<=12;++style){reticlePacket[29]=float(style);assert(ufg::settingsReady(reticlePacket));}
    reticlePacket[29]=14;assert(!ufg::settingsReady(reticlePacket));   // N2: 13 = T crosshair
    reticlePacket[29]=0;reticlePacket[30]=.4f;assert(!ufg::settingsReady(reticlePacket));
    reticlePacket[30]=1;reticlePacket[27]=0;assert(ufg::settingsReady(reticlePacket));
    reticlePacket[27]=5;std::vector<float> classPacket(60,0.f);
    std::copy(reticlePacket.begin(),reticlePacket.end(),classPacket.begin());classPacket[35]=10;
    std::fill(classPacket.begin()+36,classPacket.begin()+48,-1.f);assert(ufg::settingsReady(classPacket));
    for(unsigned i=36;i<48;++i){
        classPacket[i]=12;assert(ufg::settingsReady(classPacket));
        classPacket[i]=14;assert(!ufg::settingsReady(classPacket));
        classPacket[i]=-2;assert(!ufg::settingsReady(classPacket));
        classPacket[i]=.5f;assert(!ufg::settingsReady(classPacket));classPacket[i]=-1;
    }
    for(unsigned i=48;i<60;++i){
        for(float scale:{0.f,.5f,1.f,10.f}){classPacket[i]=scale;assert(ufg::settingsReady(classPacket));}
        classPacket[i]=.1f;assert(!ufg::settingsReady(classPacket));
        classPacket[i]=10.01f;assert(!ufg::settingsReady(classPacket));classPacket[i]=0;
    }
    std::cout<<"ADS transitions, spread, FOV ownership, 11-gun gift pool, interruption and MCM packet: PASS\n";
}
