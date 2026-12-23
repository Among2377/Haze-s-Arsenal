#include "ShotgunPolicy.h"
#include "ShotgunCatalog.h"
#include "ShotgunFeedPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace hazeShotgun;
void require(bool condition,const char* expression,int line) {
    if(!condition){std::cerr<<"FAILED line "<<line<<": "<<expression<<'\n';std::exit(1);}
}
#define REQUIRE(expression) require(bool(expression),#expression,__LINE__)
bool near(double a,double b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<1e-10;}
Context context{7,0x1020,View::FirstPerson,true};
int main() {
    // Feet authored thresholds match the 0.99.6 spec sheet: AA12 30-80 ft to 0.4, Rem870 40-80 ft to 0.5.
    REQUIRE(near(feet(6).value,128));
    REQUIRE(near(aa12.falloff.start.value,30*128./6));
    REQUIRE(near(aa12.falloff.end.value,80*128./6));
    REQUIRE(near(rem870.falloff.end.value,80*128./6));
    REQUIRE(near(*damageFalloff(aa12.falloff,feet(30)),1));
    REQUIRE(near(*damageFalloff(aa12.falloff,feet(55)),.7));
    REQUIRE(near(*damageFalloff(aa12.falloff,feet(80)),.4));
    REQUIRE(near(*damageFalloff(rem870.falloff,feet(60)),.75));
    REQUIRE(near(*damageFalloff(rem870.falloff,feet(80)),.5));
    // Action/reload scenarios use synthetic balance below.
    for(auto action:{ActionType::Pump,ActionType::Automatic})
    for(auto type:{ReloadType::ShellByShell,ReloadType::DetachableMagazine}) {
        ReloadState reload;PumpState pump;int loaded=1;const int stock=5,capacity=4;
        REQUIRE(reload.start(context,type,loaded,capacity,stock));
        REQUIRE(!fireAllowed(context,reload,pump));
        const auto reloadToken=reload.token();
        if(type==ReloadType::ShellByShell) {
            auto shell=reload.beginInsertion(context,loaded,capacity,stock);
            REQUIRE(shell.cycle!=0);REQUIRE(reload.insert(shell,context,loaded,capacity,stock));
            REQUIRE(!reload.insert(shell,context,loaded,capacity,stock));
            REQUIRE(loaded==2&&stock==5);REQUIRE(reload.finishInsertion(shell,context));
            REQUIRE(reload.finish(reloadToken,context));
        }else{
            REQUIRE(reload.beginInsertion(context,loaded,capacity,stock).cycle==0);
            REQUIRE(reload.completeMagazine(reloadToken,context,loaded,capacity,stock));
            REQUIRE(loaded==4&&stock==5);
            REQUIRE(!reload.completeMagazine(reloadToken,context,loaded,capacity,stock));
        }
        REQUIRE(fireAllowed(context,reload,pump));
        REQUIRE(pump.committedShot(action,context));
        if(action==ActionType::Pump){
            REQUIRE(!fireAllowed(context,reload,pump));
            const auto first=pump.begin(context);REQUIRE(first.generation!=0);
            REQUIRE(!pump.canFire(context));REQUIRE(!pump.committedShot(action,context));
            pump.cancel();REQUIRE(pump.required()&&!pump.active()&&!pump.canFire(context));
            const auto next=pump.begin(context);REQUIRE(next.generation!=first.generation);
            REQUIRE(!pump.complete(first,context));REQUIRE(pump.complete(next,context));
            REQUIRE(!pump.complete(next,context));REQUIRE(pump.canFire(context));
        }else REQUIRE(pump.canFire(context)&&pump.begin(context).generation==0);
    }
    // Conservation and capacity boundaries across partial reloads. Inventory
    // already contains loaded rounds, so reserve = stock - loaded always holds.
    for(int capacity=1;capacity<=12;++capacity)for(int stock=0;stock<=18;++stock)
    for(int initial=0;initial<=std::min(capacity,stock);++initial){
        ReloadState reload;int loaded=initial;
        const bool needed=initial<capacity&&initial<stock;
        REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,capacity,stock)==needed);
        if(!needed)continue;
        while(loaded<std::min(stock,capacity)){
            const auto shell=reload.beginInsertion(context,loaded,capacity,stock);
            REQUIRE(shell.cycle!=0);const int reserveBefore=stock-loaded;
            REQUIRE(reload.insert(shell,context,loaded,capacity,stock));
            REQUIRE(stock-loaded==reserveBefore-1&&stock-loaded>=0&&loaded<=capacity);
            REQUIRE(!reload.insert(shell,context,loaded,capacity,stock));
            REQUIRE(reload.finishInsertion(shell,context));
        }
        REQUIRE(loaded==std::min(stock,capacity));
        REQUIRE(reload.beginInsertion(context,loaded,capacity,stock).cycle==0);
        reload.cancel();REQUIRE(loaded==std::min(stock,capacity));
    }
    {
        ReloadState reload;int loaded=0,stock=3;
        REQUIRE(!reload.start(context,ReloadType::ShellByShell,-1,3,stock));
        REQUIRE(!reload.start(context,ReloadType::ShellByShell,1,0,stock));
        REQUIRE(!reload.start(context,ReloadType::ShellByShell,2,3,1));
        REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,3,stock));
        auto first=reload.beginInsertion(context,loaded,3,stock);
        REQUIRE(!reload.finishInsertion(first,context)); // No unattached shell.
        REQUIRE(reload.insert(first,context,loaded,3,stock));
        REQUIRE(!reload.finish(reload.token(),context)); // Pending insertion.
        REQUIRE(reload.finishInsertion(first,context));
        auto next=reload.beginInsertion(context,loaded,3,stock);
        REQUIRE(next.cycle!=first.cycle);
        REQUIRE(!reload.insert(first,context,loaded,3,stock)); // Late callback.
        stock=loaded; // External inventory reduction before attachment.
        REQUIRE(!reload.insert(next,context,loaded,3,stock));REQUIRE(loaded==1);
        reload.cancel();REQUIRE(loaded==1&&stock==1); // Never refund inserted shell.
        stock=3;REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,3,stock));
        auto fresh=reload.beginInsertion(context,loaded,3,stock);
        REQUIRE(fresh.reload.generation!=first.reload.generation);
        REQUIRE(!reload.insert(next,context,loaded,3,stock));
        REQUIRE(reload.insert(fresh,context,loaded,3,stock));REQUIRE(loaded==2);
    }
    {
        // Interrupted immediately after attachment: the accepted shell stays
        // loaded even when the corresponding animation never finishes.
        ReloadState reload;int loaded=0;const int stock=3;
        REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,3,stock));
        auto inserted=reload.beginInsertion(context,loaded,3,stock);
        REQUIRE(reload.insert(inserted,context,loaded,3,stock));
        reload.cancel();REQUIRE(loaded==1&&!reload.active());
        REQUIRE(!reload.insert(inserted,context,loaded,3,stock));
        REQUIRE(!reload.finishInsertion(inserted,context));
        REQUIRE(stock-loaded==2);
    }
    {
        // The engine has consumed the last loaded round. Pump ownership does
        // not require a remaining round, and loading one shell cannot bypass it.
        int loaded=0;const int stock=3;ReloadState reload;PumpState pump;
        REQUIRE(pump.committedShot(ActionType::Pump,context));
        const auto emptyPump=pump.begin(context);REQUIRE(emptyPump.generation!=0);
        pump.cancel();REQUIRE(pump.required()&&!pump.canFire(context));
        REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,3,stock));
        const auto shell=reload.beginInsertion(context,loaded,3,stock);
        REQUIRE(reload.insert(shell,context,loaded,3,stock));
        reload.cancel();REQUIRE(loaded==1&&!fireAllowed(context,reload,pump));
        const auto nextPump=pump.begin(context);
        REQUIRE(!pump.complete(emptyPump,context));REQUIRE(pump.complete(nextPump,context));
        REQUIRE(fireAllowed(context,reload,pump));
        // A separate last-shot case completes the pump with loaded still zero.
        REQUIRE(pump.committedShot(ActionType::Pump,context));loaded=0;
        const auto zeroRoundPump=pump.begin(context);REQUIRE(zeroRoundPump.generation!=0);
        REQUIRE(pump.complete(zeroRoundPump,context)&&loaded==0);
        pump.restore(ActionType::Pump,true,context);REQUIRE(!pump.canFire(context));
        REQUIRE(pump.complete(pump.begin(context),context));
    }
    // Session, weapon, camera, and unequip changes reject stale completions
    // even before the caller explicitly invalidates the active policy.
    for(auto changed:{Context{8,context.weapon,context.view,true},
                      Context{7,0x1021,context.view,true},
                      Context{7,context.weapon,View::ThirdPerson,true},
                      Context{7,context.weapon,context.view,false}}){
        ReloadState reload;int loaded=1;REQUIRE(reload.start(context,ReloadType::ShellByShell,loaded,5,5));
        const auto token=reload.beginInsertion(context,loaded,5,5);
        REQUIRE(!reload.insert(token,changed,loaded,5,5));
        reload.invalidate(changed);REQUIRE(!reload.active()&&loaded==1);
        REQUIRE(!reload.insert(token,context,loaded,5,5));
        PumpState pump;REQUIRE(pump.committedShot(ActionType::Pump,context));
        auto old=pump.begin(context);REQUIRE(!pump.complete(old,changed));
        pump.invalidate(changed);REQUIRE(!pump.active()&&pump.required()&&!pump.canFire(context));
        pump.restore(ActionType::Pump,true,context);
        auto current=pump.begin(context);REQUIRE(current.generation!=old.generation);
        REQUIRE(!pump.complete(old,context));REQUIRE(pump.complete(current,context));
    }
    {
        PumpState pump;REQUIRE(pump.committedShot(ActionType::Pump,context));
        const auto old=pump.begin(context);Context camera=context;camera.view=View::ThirdPerson;
        pump.invalidate(camera);const auto current=pump.begin(camera);
        REQUIRE(current.generation!=0&&current.generation!=old.generation);
        REQUIRE(!pump.complete(old,context));REQUIRE(pump.complete(current,camera));
        pump.restore(ActionType::Automatic,true,camera);REQUIRE(pump.canFire(camera));
        REQUIRE(!pump.canFire({0,camera.weapon,camera.view,true}));
        REQUIRE(pump.begin({7,0x1022,camera.view,true}).generation==0);
    }
    {
        const double nan=std::numeric_limits<double>::quiet_NaN();
        const double inf=std::numeric_limits<double>::infinity();
        ShotgunSpec spec;REQUIRE(!valid(spec));
        spec.pellets={1};spec.falloff={{100},{300},{.25}};spec.xp={1};
        REQUIRE(valid(spec));spec.pellets={MaxPellets};REQUIRE(valid(spec));
        spec.pellets={std::uint16_t(MaxPellets+1)};REQUIRE(!valid(spec));spec.pellets={1};
        for(double bad:{-1.,nan,inf}){auto copy=spec;copy.xp={bad};REQUIRE(!valid(copy));}
        spec.xp={0};REQUIRE(valid(spec));
        auto f=spec.falloff;
        REQUIRE(near(*damageFalloff(f,{0}),1));REQUIRE(near(*damageFalloff(f,{100}),1));
        REQUIRE(near(*damageFalloff(f,{200}),.625));REQUIRE(near(*damageFalloff(f,{300}),.25));
        REQUIRE(near(*damageFalloff(f,{1000000}),.25));
        double previous=1;
        for(int distance=0;distance<=400;++distance){auto rate=damageFalloff(f,{double(distance)});REQUIRE(rate&&*rate<=previous+1e-10&&*rate>=.25);previous=*rate;}
        REQUIRE(!damageFalloff(f,{-1}));REQUIRE(!damageFalloff(f,{nan}));REQUIRE(!damageFalloff(f,{inf}));
        REQUIRE(!damageFalloff({{100},{100},{.25}},{100}));
        REQUIRE(!damageFalloff({{100},{99},{.25}},{100}));
        REQUIRE(!damageFalloff({{100},{300},{1.01}},{100}));
        REQUIRE(!damageFalloff({{100},{300},{-.01}},{100}));
        REQUIRE(near(*damageFalloff({{0},{1},{0}},{1}),0));
        REQUIRE(near(*damageFalloff({{0},{1},{1}},{.5}),1));
        auto center=spreadOffset({4},{2},0,.5);REQUIRE(center&&near(center->horizontalRadians,0)&&near(center->verticalRadians,0));
        auto edge=spreadOffset({4},{2},1,0);REQUIRE(edge&&near(edge->horizontalRadians,4*Pi/180.)&&near(edge->verticalRadians,0));
        auto vertical=spreadOffset({4},{2},1,.25);REQUIRE(vertical&&near(vertical->horizontalRadians,0)&&near(vertical->verticalRadians,2*Pi/180.));
        for(double a:{0.,.125,.25,.5,.75,1.})for(double r:{0.,.25,1.}){
            auto offset=spreadOffset({4},{2},r,a);REQUIRE(offset);
            auto x=offset->horizontalRadians/(4*Pi/180.),y=offset->verticalRadians/(2*Pi/180.);
            REQUIRE(near(x*x+y*y,r));
        }
        REQUIRE(!spreadOffset({nan},{1},.5,.5));REQUIRE(!spreadOffset({1},{1},inf,.5));
        REQUIRE(!spreadOffset({1},{1},-.1,.5));REQUIRE(!spreadOffset({1},{1},.5,1.1));
        REQUIRE(!spreadOffset({181},{1},.5,.5));
    }
    // partial shell reload keeps the pre-reload chamber state.
    REQUIRE(!pumpAfterShellLoad(&rem870,false)); // pumped before reloading 3/5 -> ready, no pump
    REQUIRE(pumpAfterShellLoad(&rem870,true));   // not pumped (or empty tube) -> insert then pump
    REQUIRE(!pumpAfterShellLoad(&aa12,true)&&!pumpAfterShellLoad(nullptr,true)); // automatic / revolver never pump
    std::cout<<"Shotgun independent action/reload, conservation, stale epochs, pump lock, falloff and angle units passed\n";
}
