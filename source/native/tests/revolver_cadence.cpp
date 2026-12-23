#include "../src/ReloadMechanism.h"
#include "../src/ShotgunFeedPolicy.h"
#include "../src/FirePolicy.h"
#include "../src/Magazine.h"
#include "../src/Variants.h"
#include "../src/ActionHudPolicy.h"
#include <cassert>
#include <iostream>
using namespace hazeShotgun;
int main() {
    using ufg::FireMode;
    assert(ufg::revolver(0x1019)&&ufg::individualRounds(0x1019));
    assert(!specification(0x1019)&&!isPump(0x1019));
    const int circle[]{0,166,333,500,666,833,1000};
    for(int n=0;n<=6;++n)assert(ufg::shellReloadProgress(n,6)==circle[n]);
    for(const auto& v:variants) {
        if(v.cal==2)assert(ufg::individualRounds(v.id)==(v.id==0x1019||v.id==0x1021));
        if(v.id==0x1019||v.id==0x1021)assert(v.cal==2&&v.capacity==6&&v.mode==FireMode::semi);
        if(v.id==0x100E)assert(std::abs(shotInterval(v)-.25)<1e-9);   // (v17 06): HK G28 RPM 240 (G16: 200)
        if(v.id==0x101A)assert(std::abs(shotInterval(v)-.4)<1e-9);
    }
    // Every cylinder state, stock shortage, both views, duplicate and stale
    // notifications. Insertion changes loaded only; firing consumes inventory.
    unsigned cases=0;
    for(auto view:{View::FirstPerson,View::ThirdPerson})for(int initial=0;initial<=6;++initial)
    for(int stock=initial;stock<=10;++stock) {
        Context ctx{1,0x1019,view,true};ReloadState reload;FeedProof proof;
        int loaded=initial;const bool expected=initial<6&&stock>initial;
        assert(reload.start(ctx,ReloadType::ShellByShell,loaded,6,stock)==expected);
        if(!expected)continue;
        auto shell=reload.beginInsertion(ctx,loaded,6,stock);const auto stale=shell;
        unsigned n=0;
        while(shell.cycle) {
            n=unsigned(shell.cycle);assert(n<=6);
            const auto wrong=view==View::FirstPerson?View::ThirdPerson:View::FirstPerson;
            assert(!proof.record({wrong,n,true},view));
            assert(proof.record({view,n,true},view));assert(!proof.record({view,n,true},view));
            assert(reload.insert(shell,ctx,loaded,6,stock));assert(!reload.insert(shell,ctx,loaded,6,stock));
            assert(loaded==initial+int(n));
            // End arriving late does not lose its insert or add another round.
            assert(proof.record({view,n,false},view));assert(reload.finishInsertion(shell,ctx));
            if(feedLimitReached(loaded,6,stock))break;
            shell=reload.beginInsertion(ctx,loaded,6,stock);
        }
        assert(loaded==std::min(6,stock));reload.cancel();
        assert(!reload.insert(stale,ctx,loaded,6,stock));++cases;
    }
    for(int interrupt=0;interrupt<=6;++interrupt) {
        Context ctx{2,0x1019,View::FirstPerson,true};ReloadState r;int loaded=0;
        assert(r.start(ctx,ReloadType::ShellByShell,loaded,6,60));ShellToken old{};
        for(int i=0;i<interrupt;++i){old=r.beginInsertion(ctx,loaded,6,60);assert(r.insert(old,ctx,loaded,6,60));assert(r.finishInsertion(old,ctx));}
        r.cancel();assert(loaded==interrupt);assert(!r.insert(old,ctx,loaded,6,60));
        ufg::Magazine m;m.capacity=6;m.loaded=loaded;m.reloading=true;m.cancel();
        assert(m.loaded==interrupt&&!m.needsCycle); // right-click also keeps committed rounds
        if(loaded) {auto token=m.request(60,.133333);assert(token&&m.authorize(token)&&m.finish(token,1));assert(m.loaded==loaded-1);}
    }
    // A 50ms early release waits, never advances the actual firing deadline.
    ufg::Magazine m;m.loaded=20;auto token=m.request(20,.4);assert(token&&m.authorize(token)&&m.finish(token,1));m.advance(.25);m.advance(.10);
    ufg::Trigger t;t.input(true,true);
    assert(ufg::releaseCadenceAllowed(FireMode::semi,false,m.cooldown));
    t.input(false,true);assert(!t.wants(FireMode::semi,false,false));
    m.advance(.025);t.advance(.025);assert(!t.wants(FireMode::semi,false,m.cooldown==0));
    m.advance(.025);t.advance(.025);assert(t.wants(FireMode::semi,false,m.cooldown==0));
    token=m.request(19,.4);assert(token&&m.authorize(token)&&m.finish(token,1));assert(!t.wants(FireMode::semi,false));
    assert(!ufg::releaseCadenceAllowed(FireMode::semi,false,.076));
    assert(!ufg::releaseCadenceAllowed(FireMode::semi,true,.01));
    assert(!ufg::releaseCadenceAllowed(FireMode::bolt,false,.01));
    for(bool released:{false,true}) {
        t={};t.input(true,true);if(released)t.input(false,true);t.clear();
        t.input(false,true);assert(!t.wants(FireMode::semi,false)); // holster/reload/menu/dodge
    }
    t={};t.input(true,true);t.input(false,true);t.advance(.126);assert(!t.wants(FireMode::semi,false));
    t={};t.input(true,false);t.input(false,true);assert(!t.wants(FireMode::semi,false));
    t={};t.input(true,true);for(int i=0;i<120;++i){t.advance(1./60);assert(!t.wants(FireMode::semi,true));}
    // Actual magazine + trigger simulation: no earlier-than-target shot at
    // 30/60/144 fps, including input events arriving before the player's update.
    for(int fps:{30,60,144}) {
        ufg::Magazine gun;gun.loaded=gun.capacity=100;ufg::Trigger input;
        double time=0,last=-1;int shots=0;
        for(int f=0;f<fps*8;++f) {
            if(f%std::max(1,int(.4*fps))==0){input.input(true,true);input.input(false,ufg::releaseCadenceAllowed(FireMode::semi,false,gun.cooldown));}
            const double dt=1./fps;gun.advance(dt);input.advance(dt);time+=dt;
            if(input.wants(FireMode::semi,false,gun.cooldown<=0)) {
                const auto id=gun.request(100,.4);assert(id);assert(gun.authorize(id)&&gun.finish(id,1));
                if(last>=0)assert(time-last>=.4-1e-8);last=time;++shots;
            }
        }
        assert(shots>=16&&shots<=21);std::cout<<"semi fps="<<fps<<" shots/8s="<<shots<<'\n';
    }
    std::cout<<"PASS revolver states="<<cases<<"; class/stock/cancel/stale proof and bounded semi cadence\n";
}
