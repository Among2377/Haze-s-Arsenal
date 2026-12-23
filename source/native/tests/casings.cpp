#include "../src/CasingPolicy.h"
#include <cassert>
#include <sstream>
#include <iostream>
#include <limits>
int main(){
    using namespace hazeCasing;
    Settings s;assert(s.enabled&&s.limit==12&&s.lifetime==10);
    std::istringstream good("[Casings]\nbEnabled=0\niMaxCount=64\nfLifetime=30\n");readSettings(good,s);
    assert(!s.enabled&&s.limit==64&&s.lifetime==30);
    std::istringstream bad("[Casings]\nbEnabled=2\niMaxCount=100000\nfLifetime=nan\niMaxCount=1.5\nfLifetime=-3\nfLifetime=4junk\n[Other]\niMaxCount=1\n");readSettings(bad,s);
    assert(!s.enabled&&s.limit==64&&s.lifetime==30);
    for(unsigned c=0;c<6;++c)assert(static_cast<unsigned>(model(c))==(c==5?3:c==3||c==4?2:c==1||c==2?0:1));
    assert(timing(false,false,false,false)==Timing::shot);
    assert(timing(true,false,false,false)==Timing::cycle);
    assert(timing(false,true,false,false)==Timing::cycle);
    assert(timing(false,false,true,false)==Timing::reload);
    assert(timing(false,false,false,true)==Timing::reload);
    assert(earlyUnload(timing(false,false,false,true))&&earlyUnload(timing(false,false,true,false))&&
           !earlyUnload(Timing::cycle)&&!earlyUnload(Timing::shot));   // break-actions take the unload event
    Owner a{1,0x801,4},b{2,0x801,4},other{1,0x801,5};Pending p;
    p.shot(a,Kind::rifle,Timing::shot,false,false);assert(p.count==0);
    p.shot(a,Kind::pistol,Timing::shot,false,true);p.shot(a,Kind::pistol,Timing::shot,true,true);
    assert(p.count==2&&!p.requests[0].left&&p.requests[1].left);
    for(unsigned i=0;i<10000;++i)p.shot(a,Kind::rifle,Timing::shot,false,true);
    assert(p.count==queueLimit);p.sync(other);assert(!p.count&&!p.retained);p.clear();
    p.shot(a,Kind::shell,Timing::cycle,false,true);assert(p.retained==1&&!p.count);
    p.release(a,Kind::shell,Timing::cycle,true);assert(!p.retained&&p.count==1);
    p.release(a,Kind::shell,Timing::cycle,true);assert(p.count==1);p.clear();
    for(int i=0;i<6;++i)p.shot(a,Kind::pistol,Timing::reload,false,true);
    assert(p.retained==6&&!p.count);p.release(a,Kind::pistol,Timing::reload,true);assert(!p.count);
    p.release(a,Kind::pistol,Timing::reload,false);assert(p.count==6&&!p.retained);
    p.release(a,Kind::pistol,Timing::reload,false);assert(p.count==6);
    p.sync(b);assert(!p.retained&&!p.count);p.clear();
    p.shot(a,Kind::longRifle,Timing::cycle,false,true);p.release(a,Kind::longRifle,Timing::cycle,false);
    assert(p.count==1);p.clear();p.release(a,Kind::shell,Timing::reload,false);assert(p.count==0);
    Motion m;m.z=80;m.vz=80;m.vx=50;m.floor=1;m.ground=true;
    for(int i=0;i<100;++i)assert(!m.advance(1.f/30.f,10));
    assert(m.resting&&m.z==1);const float x=m.x;
    assert(!m.advance(1.f,10));assert(m.x==x);assert(m.advance(8.f,10));
    Motion noFloor;noFloor.z=100;assert(!noFloor.advance(.1f,1));assert(!noFloor.resting);assert(noFloor.advance(1,1));
    Motion malformed;assert(!malformed.advance(std::numeric_limits<float>::quiet_NaN(),10));assert(malformed.age==0);
    Budget budget;for(int i=0;i<8;++i)assert(budget.take());assert(!budget.take());
    budget.advance(.025f);assert(!budget.take());budget.advance(.025f);assert(budget.take());assert(!budget.take());
    budget.advance(100.f);for(int i=0;i<8;++i)assert(budget.take());assert(!budget.take());
    p.clear();p.shot(a,Kind::shell,Timing::cycle,false,true);p.shot(a,Kind::shell,Timing::cycle,false,true);
    assert(p.retained==1); // a skipped Quick Draw pump cannot accumulate ghost cases
    p.clear();
    for(int i=0;i<2;++i)p.shot(a,Kind::pistol,Timing::reload,false,true);
    p.sync(other);assert(p.retained==0); // another copy cannot inherit two empties
    p.shot(other,Kind::pistol,Timing::reload,false,true);
    p.sync(a);assert(p.retained==2&&!p.count);
    p.release(a,Kind::pistol,Timing::reload,false);assert(p.count==2&&p.requests[0].unloading);
    p.count=0;p.release(a,Kind::pistol,Timing::reload,false);assert(!p.count); // cancel and replay is not double ejection
    p.sync(other);assert(p.retained==1);p.sync(a);assert(!p.retained);
    p.sync(b);assert(!p.retained&&!p.count);p.sync({2,a.weapon,other.instance});assert(!p.retained); // no save/load inheritance
    assert(unloadEvent("hazecasingunload_fp",0)&&unloadEvent("hazecasingunload_tp",9));
    assert(!unloadEvent("hazecasingunload_fp",9)&&!unloadEvent("hazecasingunload_tp",0));
    assert(!unloadEvent("arrowattach",9)&&!unloadEvent("hazecasingunload_fp",8));
    p.clear();
    for(unsigned i=1;i<=hardLimit+10;++i)p.shot({3,i,0},Kind::pistol,Timing::reload,false,true);
    p.sync({4,1,0});assert(!p.retained); // bounded owner cache; all old-session state retired
    CycleContext ctx{true,true,true,true,true,true,true,false,true,true,true,9,9,Timing::cycle};
    assert(acceptCycleEvent("hazecasingcycle_tp",ctx));
    assert(!acceptCycleEvent("hazecasingcycle_fp",ctx));
    for(bool CycleContext::* field : {&CycleContext::current,&CycleContext::holderPlayer,&CycleContext::ready,
        &CycleContext::session,&CycleContext::enabled,&CycleContext::reloading,&CycleContext::cycling,
        &CycleContext::ownerValid,&CycleContext::ammoValid,&CycleContext::postureMatches}){
        auto bad=ctx;bad.*field=false;assert(!acceptCycleEvent("hazecasingcycle_tp",bad));
    }
    auto blocked=ctx;blocked.startPending=true;assert(!acceptCycleEvent("hazecasingcycle_tp",blocked));
    blocked=ctx;blocked.view=0;assert(!acceptCycleEvent("hazecasingcycle_tp",blocked));
    for(auto t:{Timing::shot,Timing::reload}){blocked=ctx;blocked.timing=t;assert(!acceptCycleEvent("hazecasingcycle_tp",blocked));}
    ctx.view=ctx.reloadView=0;assert(acceptCycleEvent("hazecasingcycle_fp",ctx));
    assert(!acceptCycleEvent("hazecasingcycle_tp",ctx));
    assert(!acceptCycleEvent("arrowattach",ctx));
    ctx.view=ctx.reloadView=8;assert(!acceptCycleEvent("hazecasingcycle_fp",ctx));
    // Both pump and bolt: one witnessed spent case; early event, cancellation,
    // replay, and normal completion can only release that one case once.
    for(auto kind:{Kind::shell,Kind::longRifle}){
        p.clear();p.shot(a,kind,Timing::cycle,false,true);assert(p.retained==1);
        p.release(a,kind,Timing::cycle,true);assert(p.count==1&&!p.retained);
        p.count=0; // renderer drains the early event
        p.release(a,kind,Timing::cycle,true);assert(p.count==0); // duplicate/replayed early event
        p.release(a,kind,Timing::cycle,true);assert(p.count==0); // completion fallback
        p.shot(a,kind,Timing::cycle,false,true);assert(p.retained==1);
        p.sync(other);assert(!p.retained);p.sync(a);assert(p.retained==1); // cancel before event, equip and resume
        p.release(a,kind,Timing::cycle,true);assert(p.count==1&&!p.retained);
        p.clear();p.shot(a,kind,Timing::cycle,false,true);p.sync(b);
        p.release(b,kind,Timing::cycle,true);assert(!p.count); // a new session has no observed empties
        p.clear();p.release(a,kind,Timing::cycle,true);assert(!p.count); // pumping an unshot empty tube invents nothing
    }
    // Randomized flight, normal-aligned bounce/roll, bounded queries and rest.
    for(bool unload:{false,true}){
        auto lo=scatter(unload,{0,0,0,0,0,0}),hi=scatter(unload,{1,1,1,1,1,1});
        assert(lo.sideways<hi.sideways&&lo.forward<hi.forward);
        assert(lo.spin<0&&hi.spin>0&&lo.restitution>0&&hi.restitution<.4f);
        assert(unload?(lo.up<0&&hi.up<0):(lo.up>0&&hi.up>0));
    }
    for(auto kind:{Kind::pistol,Kind::rifle,Kind::longRifle,Kind::shell})for(float nz:{1.f,.85f,.66f}){
        Motion m;const auto d=dimensions(kind);m.radius=d.radius;m.halfLength=d.halfLength;
        m.z=80;m.vz=75;m.vx=65;m.vy=12;m.spinRate=-15;
        assert(m.setGround(0,{std::sqrt(1-nz*nz),0,nz}));
        bool bounced=false,rolled=false;
        for(unsigned i=0;i<360;++i){
            assert(!m.advance(1.f/120.f,10));bounced|=m.bounces>0;rolled|=m.rolling;
            auto f=m.frame();for(auto v:f)assert(std::abs(dot(v,v)-1)<.001f);
            assert(std::abs(dot(f[0],f[1]))<.001f&&dot(cross(f[0],f[1]),f[2])>.999f);
            if(m.contacted)assert(m.z-m.surface()>=m.clearance()/m.normal.z-.001f);
        }
        assert(bounced&&rolled&&m.resting&&m.bounces<=2);
        auto before=m;assert(!m.advance(.2f,10));assert(m.x==before.x&&m.spin==before.spin);
        assert(!m.needsProbe());
    }
    Motion probe;probe.z=20;
    assert(!probe.setGround(0,{0,0,0}));assert(!probe.setGround(0,{1,0,0}));
    assert(!probe.setGround(30,{0,0,1}));assert(!probe.setGround(NAN,{0,0,1}));
    for(int i=0;i<20;++i){probe.age=0;probe.nextProbe=0;assert(probe.needsProbe());probe.probed();assert(!probe.needsProbe());}
    probe.age=2.99f;assert(!probe.needsProbe());
    // no surface was ever found -> retired when sampling ends, not at the lifetime.
    {
        Motion lost;lost.z=500;lost.vz=60;bool retired=false;float at=0;
        for(unsigned i=0;i<120*30&&!retired;++i){retired=lost.advance(1.f/120.f,30);at=lost.age;}
        assert(retired&&at>=3.f&&at<3.05f);
        Motion early;early.z=500;for(unsigned i=0;i<120*2;++i)assert(!early.advance(1.f/120.f,30)); // still sampling
        Motion falling;falling.z=4000;assert(falling.setGround(0,{0,0,1})); // known surface far below: keeps falling to it
        bool gone=false;for(unsigned i=0;i<120*8&&!falling.resting;++i)gone|=falling.advance(1.f/120.f,30);
        assert(!gone&&falling.resting&&falling.contacted);
        Motion spent;spent.z=500;spent.probes=20;spent.age=1.f;assert(spent.advance(1.f/120.f,30)); // sample budget used up
    }
    ProbeBudget qb;assert(qb.take()&&qb.take()&&!qb.take());qb.advance(1.f/60.f);assert(qb.take()&&!qb.take());
    qb.advance(100);assert(qb.take()&&qb.take()&&!qb.take());

    std::cout<<"Casing settings, confirmed shots, both hands, bounded queue, early cycle ownership/replay/completion, session/instance isolation, lifetime/floor checks passed\n";
}

