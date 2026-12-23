// dropped-magazine policy (pure): falls, at most one bounce, lies flat, bounded work, no NaN.
#include "../src/MagazineDropPolicy.h"
#include "../src/MagazineVisualState.h"
#include "../src/CasingPolicy.h"
#include "../src/ChamberPolicy.h"
#include "../src/Magazine.h"
#include "../src/AkimboPolicy.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
using namespace hazeMagazineDrop;
static bool near(float a,float b,float e=.001f){return std::abs(a-b)<e;}
int main(){
    // quaternion helpers
    {
        const auto q=axisAngle({0,0,1},3.14159265f/2);auto v=rotate(q,{1,0,0});
        assert(near(v.x,0)&&near(v.y,1)&&near(v.z,0));
        const auto b=between({1,0,0},{0,0,1});v=rotate(b,{1,0,0});assert(near(v.z,1)&&near(v.x,0));
        const auto flip=between({0,0,1},{0,0,-1});v=rotate(flip,{0,0,1});assert(near(v.z,-1));
        const auto same=between({0,1,0},{0,1,0});assert(near(same.w,1));
        const auto two=axisAngle({1,0,0},.4f)*axisAngle({0,1,0},.7f);v=rotate(two,{0,0,1});
        const auto step=rotate(axisAngle({1,0,0},.4f),rotate(axisAngle({0,1,0},.7f),{0,0,1}));
        assert(near(v.x,step.x)&&near(v.y,step.y)&&near(v.z,step.z));
        const auto mid=blend({},axisAngle({0,0,1},1.f),.5f);v=rotate(mid,{1,0,0});assert(near(std::atan2(v.y,v.x),.5f,.01f));
    }
    // launch stays modest and mostly downward for any random input
    for(float a:{0.f,.5f,.999f})for(float b:{0.f,.999f}){
        const float v[6]{a,b,a,b,a,b};const auto l=launch({1,0,0},{0,1,0},v);
        assert(l.velocity.z<=-25.f&&l.velocity.z>=-50.f&&std::abs(l.velocity.x)<=10.f&&std::abs(l.velocity.y)<=8.f);
        assert(near(length(l.spinAxis),1)&&std::abs(l.spinRate)>=1.5f&&std::abs(l.spinRate)<=4.f);
    }
    // falls onto flat and sloped ground, bounces at most once, ends lying on its thin axis, then never moves again
    for(float nz:{1.f,.9f,.7f})for(float height:{40.f,160.f}){
        Box box;box.center={10,20,height};box.longAxis={0,0,1};box.thinAxis={1,0,0};box.halfLong=7;box.halfMid=3;box.halfThin=1;
        const float v[6]{.9f,.1f,.5f,.2f,.8f,.7f};Body body;body.start(box,launch({1,0,0},{0,1,0},v));
        const V3 n=unit({std::sqrt(1-nz*nz),0,nz});assert(body.setGround(0,n));
        bool removed=false;
        for(unsigned i=0;i<120*6&&!body.resting;++i){
            removed|=body.advance(1.f/120.f,30);
            assert(finite(body.position)&&std::isfinite(body.rotation.w));
            assert(near(length(body.axisLong()),1,.01f)&&near(length(body.axisThin()),1,.01f));
        }
        assert(!removed&&body.resting&&body.bounces<=1);
        assert(std::abs(dot(body.axisThin(),n))>.999f);                       // flat on the surface
        assert(std::abs(dot(body.axisLong(),n))<.02f);
        const float gap=body.position.z-body.surface(body.position.x,body.position.y);
        assert(near(gap,box.halfThin/n.z,.02f));                              // resting on it, not sunk or floating
        const auto before=body;assert(!body.advance(.2f,30));
        assert(body.position.x==before.position.x&&body.rotation.w==before.rotation.w&&!body.needsProbe());
        assert(body.advance(30,30));                                          // lifetime
    }
    // no surface ever found: removed when sampling ends, not at the lifetime
    {
        Body body;Box box;box.center={0,0,500};body.start(box,{});bool removed=false;float at=0;
        for(unsigned i=0;i<120*30&&!removed;++i){removed=body.advance(1.f/120.f,30);at=body.age;}
        assert(removed&&at>=3.f&&at<3.05f);
        Body spent;spent.start(box,{});spent.probes=20;spent.age=1;assert(spent.advance(1.f/120.f,30));
    }
    // ground samples: bounded count and rate, rejected surfaces
    {
        Body body;Box box;box.center={0,0,20};body.start(box,{});
        assert(!body.setGround(0,{0,0,0})&&!body.setGround(0,{1,0,0})&&!body.setGround(30,{0,0,1}));
        assert(!body.setGround(std::numeric_limits<float>::quiet_NaN(),{0,0,1}));
        for(int i=0;i<20;++i){body.age=0;body.nextProbe=0;assert(body.needsProbe());body.probed();assert(!body.needsProbe());}
        body.age=2.99f;assert(!body.needsProbe());
        Body bad;bad.start(box,{});assert(!bad.advance(std::numeric_limits<float>::quiet_NaN(),10)&&!bad.advance(-1,10)&&bad.age==0);
        Body stall;stall.start(box,{});assert(stall.setGround(0,{0,0,1}));stall.advance(100,1000);assert(finite(stall.position)); // one huge frame is capped
    }
    // reload markers: one drop per reload, hand only after out, in ends both
    {
        using hazeMagazineVisual::Mark;hazeMagazineVisual::Sequence s;
        s.mark(1,Mark::hand);assert(!s.detached(1,true)&&!s.inHand(1,true)&&s.drops==0);   // hand without out
        s.mark(2,Mark::out);assert(s.detached(2,true)&&!s.inHand(2,true)&&s.drops==1);
        s.mark(2,Mark::out);assert(s.drops==1);                                            // replayed marker
        s.mark(2,Mark::hand);assert(s.inHand(2,true)&&!s.inHand(2,false)&&!s.inHand(3,true));
        s.mark(2,Mark::in);assert(!s.detached(2,true)&&!s.inHand(2,true));
        s.mark(2,Mark::out);assert(!s.detached(2,true)&&s.drops==1);                       // one sequence per reload
        s.mark(3,Mark::out);s.mark(3,Mark::in);s.mark(3,Mark::hand);assert(!s.inHand(3,true)&&s.drops==2);
        s.mark(4,true);assert(s.detached(4,true)&&s.drops==3);s.mark(4,false);assert(!s.detached(4,true)); // old two-marker form
        s.mark(5,Mark::out);s.mark(5,Mark::hand,2);assert(s.inHand(5,true)&&s.handPose==2);                // first-person table pose
        s.mark(5,Mark::hand,1);assert(s.handPose==2);                                                      // replayed hand marker
        s.mark(6,Mark::out);assert(s.handPose==0&&!s.inHand(6,true));                                      // reset per reload
    }
    // step 4: magazine-out state, per hand, while drawn only; a resumed reload drops nothing
    {
        using hazeMagazineVisual::Mark;using hazeMagazineVisual::OutOwner;
        hazeMagazineVisual::OutState o;const OutOwner a{1,0x1007,0},b{1,0x1007,5},akimbo{1,0x1031,0},next{2,0x1007,0};
        assert(!o.any()&&!o.out(a,0));
        o.set(a,0);assert(o.out(a,0)&&!o.out(a,1)&&!o.out(b,0)&&o.any());
        o.sync(a,true);assert(o.out(a,0));                                        // still drawn, same gun
        o.sync(a,false);assert(!o.any());                                         // holstered: cleared
        o.set(a,0);o.sync(b,true);assert(!o.any());                               // another instance of the gun
        o.set(a,0);o.sync(next,true);assert(!o.any());                            // new session
        o.set(akimbo,0);o.set(akimbo,1);assert(o.out(akimbo,0)&&o.out(akimbo,1));
        o.clear(akimbo,0);assert(!o.out(akimbo,0)&&o.out(akimbo,1));             // per hand
        o.clear(a,1);assert(o.out(akimbo,1));                                     // another owner cannot clear it
        o.set(akimbo,2);assert(!o.out(akimbo,2));                                 // no third hand
        o.set({},0);assert(!o.any());                                             // no gun, no state
        hazeMagazineVisual::Sequence s;
        s.mark(10,Mark::out,0,true);assert(s.drops==1);
        s.mark(11,Mark::out,0,false);assert(s.drops==1&&s.detached(11,true));   // magazine already out: hidden, nothing falls
    }
    // step 4c: one round stays in the chamber (closed bolt), a reload with it ends at capacity + 1
    {
        using namespace hazeChamber;
        assert(rounds(0x001007)==1&&rounds(0x001031)==1&&rounds(0x000801)==1&&rounds(0x00102C)==1);
        for(auto id:openBolt)assert(rounds(id)==0);                                         // Uzi, AA12, PPSh-41, M249
        assert(rounds(0x001019)==0&&rounds(0x00101B)==0&&rounds(0x001011)==0&&rounds(0x001030)==0&&rounds(0)==0);
        assert(afterMagazineOut(5,1,false)==1&&afterMagazineOut(0,1,false)==0&&afterMagazineOut(5,0,false)==0&&afterMagazineOut(5,1,true)==0);
        ufg::Magazine m;m.capacity=7;m.chamberLimit=1;
        m.loaded=3;assert(m.startReload(100,1));m.loaded=afterMagazineOut(m.loaded,m.chamber(),m.needsCycle);assert(m.loaded==1);
        m.attached=m.ended=true;m.elapsed=2;assert(m.complete(100)&&m.loaded==8);                // 7 + 1
        assert(!m.startReload(100,1));                                                          // already 8
        m.loaded=0;assert(m.startReload(100,1));m.attached=m.ended=true;m.elapsed=2;assert(m.complete(100)&&m.loaded==7); // empty reload
        assert(m.startReload(100,1));m.attached=m.ended=true;m.elapsed=2;assert(m.complete(100)&&m.loaded==8);           // full 7 -> 8
        m.loaded=1;assert(m.startReload(5,1));m.attached=m.ended=true;m.elapsed=2;assert(m.complete(5)&&m.loaded==5);    // inventory bound
        m.loaded=1;assert(m.startReload(100,1));m.cancel();assert(m.loaded==1&&m.request(100,.1)!=0);                   // cancelled: 1 shot
        m.pending=0;m.cooldown=0;
        m.loaded=8;m.unequip();assert(m.loaded==8);m.restore(9,0,0,false);assert(m.loaded==8);                          // switch / save keep 8
        ufg::Magazine open;open.capacity=7;open.loaded=7;assert(!open.startReload(100,1));open.loaded=3;assert(open.startReload(100,1));
        open.attached=open.ended=true;open.elapsed=2;assert(open.complete(100)&&open.loaded==7);                          // no chamber: capacity
        ufg::Magazine bolt;bolt.capacity=5;bolt.chamberLimit=1;bolt.loaded=2;bolt.needsCycle=true;
        assert(afterMagazineOut(bolt.loaded,bolt.chamber(),bolt.needsCycle)==0);                                          // spent case chambered
        // Akimbo: a hand below capacity first, then a full hand for its chambered round
        assert(hazeAkimbo::nextReload(7,3,7,100,true,1)==hazeAkimbo::Hand::left);
        assert(hazeAkimbo::nextReload(7,7,7,100,true,1)==hazeAkimbo::Hand::right&&!hazeAkimbo::nextReload(7,7,7,100,true,0));
        assert(hazeAkimbo::nextReload(8,7,7,100,false,1)==hazeAkimbo::Hand::left&&!hazeAkimbo::nextReload(8,8,7,100,true,1));
    }
    // step 5: magazine insert and charging handle are separate (rifles with Charge clips, bolt-action, M1014)
    {
        using namespace hazeChamber;
        assert(hazeChargeClips::rifle(0x001000)&&hazeChargeClips::rifle(0x001004)&&hazeChargeClips::rifle(0x001024));
        assert(!hazeChargeClips::rifle(0x001007)&&!hazeChargeClips::rifle(0x001031)&&!hazeChargeClips::rifle(0x001005)&&!hazeChargeClips::rifle(0x00102E)&&!hazeChargeClips::rifle(0x001001));
        for(auto id:hazeChargeClips::rifles)assert(rounds(id)==1&&split(id)&&chargeAction(id)&&!bolt(id));   // closed bolt only
        assert(bolt(0x001005)&&bolt(0x00102C)&&split(0x001005)&&!chargeAction(0x001005)&&!bolt(0x001011));
        assert(chargeShotgun(0x00101D)&&chargeAction(0x00101D)&&!split(0x00101D)&&!chargeShotgun(0x00101B));
        for(auto& view:hazeChargeClips::tactical)for(auto& l:view)assert(l.shortest>.5&&l.shortest<=l.longest&&l.longest<=2.5);
        for(auto& view:hazeChargeClips::charge)for(auto& l:view)assert(l.shortest>.3&&l.shortest<=l.longest&&l.longest<2.5);
        assert(kind(true,1,5,false)==Reload::tactical&&kind(true,1,0,false)==Reload::empty&&kind(true,1,5,true)==Reload::empty);
        assert(kind(false,1,5,false)==Reload::normal&&kind(true,0,5,false)==Reload::normal);
        auto r=afterSeatedCancel(Reload::tactical,false,30,100);assert(r.loaded==31&&!r.owed);
        r=afterSeatedCancel(Reload::empty,false,30,100);assert(r.loaded==30&&r.owed);                 // 30 rounds, handle owed
        r=afterSeatedCancel(Reload::empty,true,30,100);assert(r.loaded==30&&!r.owed);                  // already pulled
        r=afterSeatedCancel(Reload::empty,false,30,12);assert(r.loaded==12&&r.owed);                   // inventory bound
        r=afterSeatedCancel(Reload::empty,false,30,0);assert(r.loaded==0&&!r.owed);
        assert(reloadKeyRacks(0x001000,30,30)&&reloadKeyRacks(0x001000,12,30)&&!reloadKeyRacks(0x001000,0,30));
        assert(reloadKeyRacks(0x001005,10,10)&&!reloadKeyRacks(0x001005,4,10)&&reloadKeyRacks(0x00101D,7,7)&&!reloadKeyRacks(0x00101D,3,7));
        // step 5c: magazine bolt-actions always insert only (the bolt is its own action); rifles only with a round chambered
        assert(insertOnly(0x001005,Reload::empty)&&insertOnly(0x001005,Reload::tactical)&&insertOnly(0x00102C,Reload::empty)&&!insertOnly(0x001005,Reload::normal));
        assert(insertOnly(0x001000,Reload::tactical)&&!insertOnly(0x001000,Reload::empty)&&insertOnly(0x001007,Reload::tactical)&&!insertOnly(0x001007,Reload::empty));
        assert(!insertOnly(0x001006,Reload::empty)&&!insertOnly(0x00101D,Reload::empty));   // deleted gun / shotgun
        for(std::uint32_t gone:{0x001001u,0x001006u,0x00102Au})assert(rounds(gone)==0&&!split(gone)&&!bolt(gone)&&!chargeAction(gone));   // removed guns
        for(int f=0;f<2;++f)for(int s=0;s<2;++s){const auto l=tacticalLength(0x001005,f,s);assert(l.shortest==hazeChargeClips::boltTactical[f][s].shortest&&l.longest<2.5);}
        // step 5b: pistols split too (slide), not the Akimbo; their lengths match in both views
        for(auto id:hazeChargeClips::pistols)assert(rounds(id)==1&&clipSplit(id)&&split(id)&&chargeAction(id)&&!bolt(id)&&!hazeChargeClips::rifle(id));
        assert(!hazeChargeClips::pistol(0x001031)&&!clipSplit(0x001031)&&!chargeAction(0x001031));
        assert(reloadKeyRacks(0x001007,7,7)&&reloadKeyRacks(0x001028,3,7)&&!reloadKeyRacks(0x001031,7,7));
        for(int s=0;s<2;++s){
            assert(tacticalLength(0x001007,true,s).shortest==tacticalLength(0x001007,false,s).shortest);
            assert(chargeLength(0x001009,true,s).longest==chargeLength(0x001009,false,s).longest);
            assert(tacticalLength(0x001007,false,s).longest<2.667&&chargeLength(0x001007,false,s).longest<1.);
            assert(chargeLength(0x00101D,false,s).longest==hazeChargeClips::charge[0][s].longest);   // M1014: AR charge
        }
        // an owed handle blocks the shot until it is racked; the rack keeps the rounds
        ufg::Magazine m;m.capacity=30;m.chamberLimit=1;m.loaded=30;m.needsCycle=true;m.cycleBlocked=true;
        assert(m.request(100,.1)==0&&m.startCycle(1.2));m.attached=m.ended=true;m.elapsed=2;assert(m.complete(100)&&m.loaded==30&&!m.needsCycle);
        assert(m.request(100,.1)!=0);
    }
    // settings share the [Casings] section
    {
        hazeCasing::Settings s;assert(s.magazines&&s.magazineLimit==4&&s.magazineLifetime==10);
        std::istringstream good("[Casings]\nbMagazineDrop=0\niMagazineMaxCount=16\nfMagazineLifetime=30\nbEnabled=1\n");hazeCasing::readSettings(good,s);
        assert(!s.magazines&&s.magazineLimit==16&&s.magazineLifetime==30&&s.enabled&&s.limit==12);
        std::istringstream bad("[Casings]\nbMagazineDrop=3\niMagazineMaxCount=17\niMagazineMaxCount=0\nfMagazineLifetime=31\nfMagazineLifetime=x\n");hazeCasing::readSettings(bad,s);
        assert(!s.magazines&&s.magazineLimit==16&&s.magazineLifetime==30);
    }
    // the aimed-shot cycle hold and its MCM switch
    {
        using hazeChamber::holdCycleAfterAimedShot;
        assert(holdCycleAfterAimedShot(true,true,true,false));
        assert(!holdCycleAfterAimedShot(true,true,true,true));
        assert(!holdCycleAfterAimedShot(true,false,true,false)&&!holdCycleAfterAimedShot(false,true,true,false));
        assert(!holdCycleAfterAimedShot(true,true,false,false));
        static_assert(holdCycleAfterAimedShot(true,true,true,false));
    }
    std::cout<<"Dropped magazine: rotation math, launch bounds, fall/bounce/lie-flat on slopes, rest, no-ground retirement, sample limits, reload markers, chambered round, charging handle split, settings passed\n";
}
