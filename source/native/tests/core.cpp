#include "StoryPolicy.h"
#include "ActionHudPolicy.h"
#include <limits>
#include "DmrPosePolicy.h"
#include "ShotgunAudioPolicy.h"
#include "AmmoRacePolicy.h"
#include "AutoAmmoPolicy.h"
#include <fstream>
#include "AimPolicy.h"
#include "CarryPolicy.h"
#include "InterruptPolicy.h"
#include "Magazine.h"
#include "DryFire.h"
#include "SpentBullet.h"
#include "NpcGunPolicy.h"
#include "PricePolicy.h"
#include "PriceCatalog.h"
#include "MerchantPolicy.h"
#include "SettingsPolicy.h"
#include "CombatNoticePolicy.h"
#include "DeferredPosture.h"
#include "BallisticPolicy.h"
#include "ShotAccounting.h"
#include "KeyPolicy.h"
#include "CombatPolicy.h"
#include "MagazineBank.h"
#include "Variants.h"
#include "ReloadPolicy.h"
#include "PreviousTiming.h"
#include "HudModel.h"
#include "HudText.h"
#include "HudVisibility.h"
#include <cstdlib>
#include <iostream>
#include <source_location>
void check(bool v, std::source_location loc=std::source_location::current()) { if(!v) { std::cerr<<"FAILED line "<<loc.line()<<'\n'; std::exit(1); } }
int main(int argc,char** argv) {
    {
        std::array<float,25> packet{1,1,4,12,1,.92f,1,1,1,0,47,0,1,1,1,1,0,0,1,1,1,1,1,1,1};
        for(float enabled:{0.f,1.f}) {packet[24]=enabled;check(ufg::settingsReady(packet));}
        for(float invalid:{-.1f,.5f,2.f,std::numeric_limits<float>::quiet_NaN()}) {
            packet[24]=invalid;check(!ufg::settingsReady(packet));
        }
        for(unsigned mask=0;mask<8;++mask)for(bool head:{false,true})
            for(bool critical:{false,true})for(bool shotgun:{false,true}) {
                const auto result=ufg::combatNoticeFlags(mask,head,critical,shotgun);
                check(bool(result&1)==(head&&bool(mask&1)&&(!shotgun||bool(mask&4))));
                check(bool(result&2)==(critical&&bool(mask&2)));
            }
        check(ufg::combatNoticeFlags(3,true,true,true)==2); // Shotgun head off, critical on.
        check(ufg::combatNoticeFlags(3,true,true,false)==3); // Other guns unchanged.
        check(ufg::combatNoticeFlags(7,true,true,true)==3); // Both rows preserved.
    }
    {
        // Actual UFGN_MCM.Apply packet: retired diagnostic slot is zero.
        std::array<float,24> packet{1,1,4,12,1,.92f,1,1,1,1,47,0,1,1,1,1,0,0,1,1,1,1,1,1};
        for(auto count:{12,14,19,22,24}) {
            for(float swap:{0.f,1.f}) {
                packet[9]=swap;
                check(ufg::settingsReady(std::span(packet.data(),count)));
                auto keys=ufg::keyLayout(swap!=0,19,47,0);
                check(keys.draw==(swap?47u:19u)&&keys.reload==(swap?19u:47u));
            }
        }
        // Both new toggles are independent; reject malformed booleans without
        // changing any existing HUD/key/gameplay settings.
        for(float head:{0.f,1.f})for(float crit:{0.f,1.f}) {
            packet[22]=head;packet[23]=crit;check(ufg::settingsReady(packet));
        }
        for(int index:{22,23})for(float invalid:{-.1f,.5f,2.f,std::numeric_limits<float>::quiet_NaN()}) {
            auto bad=packet;bad[index]=invalid;check(!ufg::settingsReady(bad));
        }
        packet[22]=packet[23]=1;
        check(!ufg::settingsReady(std::span(packet.data(),23)));
        for(float diagnostic:{-1.f,1.f,255.f}) {
            packet[11]=diagnostic;check(!ufg::settingsReady(packet));
        }
        packet[11]=48;check(ufg::settingsReady(packet)); // Legacy valid key.
        packet[11]=0;packet[10]=0;check(!ufg::settingsReady(packet));
        packet[10]=47;packet[4]=0;check(!ufg::settingsReady(packet));
        packet.fill(0);check(!ufg::settingsReady(packet));
    }

    {
        const auto nan=std::numeric_limits<double>::quiet_NaN();
        const auto inf=std::numeric_limits<double>::infinity();
        for(double t:{-1.,0.,.25,1.,4.,nan,inf}){
            check(ufg::actionProgress(false,false,t,1)==0);
            check(ufg::actionProgress(true,true,t,1)==0);
        }
        check(ufg::actionProgress(true,false,.25,1)==250);
        check(ufg::actionProgress(true,false,2,1)==990);
        check(ufg::actionProgress(true,false,1,0)==0);
        check(ufg::actionProgress(true,false,nan,1)==0);
        check(ufg::actionProgress(true,false,1,inf)==0);
        // A VM completion arriving after load, cancellation, or a later shot
        // must not account for or unlock that later shot.
        check(ufg::currentCompletion(7,7,3,3));
        check(!ufg::currentCompletion(7,8,3,3));
        check(!ufg::currentCompletion(7,7,3,0));
        check(!ufg::currentCompletion(7,7,3,4));
        check(!ufg::currentCompletion(7,7,0,0));
        std::array<float,22> config{1,1,4,12,1,.92f,1,1,1,0,47,48,1,1,1,1,0,0,1,1,1,1};
        for(int style=0;style<13;++style)for(int reload=0;reload<4;++reload)for(int cycle=0;cycle<4;++cycle){
            config[17]=float(style);config[19]=float(reload);config[20]=float(cycle);
            check(ufg::settingsReady(config));
        }
        for(int index:{17,19,20,21}){
            auto bad=config;bad[index]=std::numeric_limits<float>::quiet_NaN();check(!ufg::settingsReady(bad));
        }
        config[17]=14;check(!ufg::settingsReady(config));config[17]=0;   // N2: 13 = T crosshair
        config[19]=.5f;check(!ufg::settingsReady(config));config[19]=1;
        config[21]=0;check(!ufg::settingsReady(config));
        config[21]=2.01f;check(!ufg::settingsReady(config));
    }
    {
        for(bool normal:{false,true})for(bool silver:{false,true})for(int n:{0,1,100})for(int s:{0,1,100}){
            check(ufg::chooseAutoAmmo(normal,silver,n,s,false,true)==ufg::AutoAmmo::none);
            auto choice=ufg::chooseAutoAmmo(normal,silver,n,s,true,false);
            if((normal&&n>0)||(silver&&s>0)||n==0)check(choice==ufg::AutoAmmo::none);
            else check(choice==ufg::AutoAmmo::standard);
        }
        // Explicit silver choice is not overridden by turning fallback off.
        check(ufg::chooseAutoAmmo(false,true,100,100,true,false)==ufg::AutoAmmo::none);
        ufg::HudActivity h;
        check(!h.advance(.1f,false));check(h.advance(.1f,true));
        for(int i=0;i<19;++i)check(h.advance(.1f,false));
        check(!h.advance(.2f,false));h.advance(.1f,true);h.clear();check(!h.advance(0,false));
        for(bool drawn:{false,true})for(bool combat:{false,true})for(bool recent:{false,true}){
            check(ufg::showGunHud(0,drawn,combat,recent)==drawn);
            check(ufg::showGunHud(1,drawn,combat,recent));
            check(ufg::showGunHud(2,drawn,combat,recent)==(drawn&&(combat||recent)));
        }
        check(std::string(ufg::ammoMaterialLabel(false)).size()==9);
        check(std::string(ufg::ammoMaterialLabel(true)).size()==6);
        std::array<float,19> v{1,1,4,12,1,.92f,1,1,1,0,47,48,1,1,1,1,0,0,1};
        for(int mode=0;mode<3;++mode)for(int style=0;style<5;++style){v[16]=float(mode);v[17]=float(style);check(ufg::settingsReady(v));}
        v[17]=5;check(!ufg::settingsReady(v));v[17]=0;v[16]=.5f;check(!ufg::settingsReady(v));
        v[16]=0;v[18]=.49f;check(!ufg::settingsReady(v));v[18]=10.f;check(ufg::settingsReady(v));v[18]=10.01f;check(!ufg::settingsReady(v));v[18]=1;v[14]=2;check(!ufg::settingsReady(v));v[14]=1;
        check(ufg::settingsReady(std::span(v.data(),14)));check(ufg::settingsReady(std::span(v.data(),12)));
    }
    {
        hazePose::Hold h;
        for(auto id:{0x101B,0x101C,0x101D,0x101E,0x1024,0x1025}){
            check(hazeShotgunAudio::fireOnly(id));
            check(!hazeShotgunAudio::reloadCue(id,true,false));
            check(!hazeShotgunAudio::reloadCue(id,false,true));
            check(hazeShotgunAudio::reloadCue(id,false,false));
        }
        for(auto id:{0x101A,0x1005,0x1019,0x1021,0x102D}){
            check(!hazeShotgunAudio::fireOnly(id));
            check(hazeShotgunAudio::reloadCue(id,false,true));
            check(!hazeShotgunAudio::reloadCue(id,true,false));
        }
        for(auto id:{0x101B,0x101E})check(hazeShotgunAudio::pumpCue(id));   // V8: pump / lever sound
        for(auto id:{0x101A,0x101C,0x101D,0x1024,0x1025,0x1005,0x1000})check(!hazeShotgunAudio::pumpCue(id));
        check(!h.advance(.01,0x100A,true,true)); // aiming alone cannot create post-shot state
        h.shot(0x100A);check(h.advance(.6,0x100A,true,false));
        h.shot(0x100A);check(h.remaining==1.0);check(h.advance(.99,0x100A,true,false));
        check(!h.advance(.02,0x100A,true,false));
        for(auto id:{0x100A,0x100E,0x100F,0x1010}){
            h.shot(id);check(h.advance(.99,id,true,true));check(!h.advance(.02,id,true,true));
            h.shot(id);check(!h.advance(0,id,false,true)); // reload/bash/dodge cancel even during aim
            h.shot(id);check(!h.advance(0,0x801,true,true)); // change weapon
        }
        h.shot(0x1007);check(h.remaining==1.0&&h.advance(.1,0x1007,true,true)); // pistols hold the ADS pose
    }
    {
        for(const auto& v:variants){
            bool automatic=v.mode==ufg::FireMode::automatic;
            check(hazePose::isAutomatic(v.id)==automatic);
            check(hazePose::isPistol(v.id)==(v.cal==2&&!hazeGun::retired(v.id)));
            check(hazePose::supported(v.id)==(!hazePose::keepsIdlePose(v.id)&&(automatic||isDMR(v.id)||hazePose::isSniper(v.id)||hazePose::isPistol(v.id))));
            hazePose::Hold h;
            if(hazePose::keepsIdlePose(v.id)){
                check(automatic&&hazeGun::machineGun(v.id));
                h.shot(v.id);check(!h.advance(.01,v.id,true,true)&&h.remaining==0);
            }else if(automatic){
                check(!h.advance(2,v.id,true,true)); // empty trigger cannot arm hold
                h.shot(v.id);check(h.advance(.1,v.id,true,true));
                h.shot(v.id);check(h.advance(2,v.id,true,true)); // held burst
                check(h.advance(.1,v.id,true,false)&&h.remaining==1.5);
                check(h.advance(1.49,v.id,true,false));
                check(!h.advance(.02,v.id,true,false));
                h.shot(v.id);check(h.advance(.01,v.id,true,true));
                check(!h.advance(.01,v.id,false,false)); // interruptions beat release tail
                h.shot(v.id);check(!h.advance(0,0x1007,true,false)); // weapon swap
            }else if(!hazePose::hipPose(v.id)){
                h.shot(v.id);check(!h.advance(.01,v.id,true,true)); // manual shotguns excluded
            }else{
                h.shot(v.id);check(h.remaining==1.0);
                check(h.advance(.99,v.id,true,true));
                check(!h.advance(.02,v.id,true,true)); // held trigger cannot extend click-down tail
                h.shot(v.id);check(!h.advance(.01,v.id,false,false)); // reload/cycle cancels
            }
        }
        check(hazePose::bracedFiringFacing(0x1030,true));
        check(!hazePose::bracedFiringFacing(0x1030,false));
        check(!hazePose::bracedFiringFacing(0x102E,true)); // M249 stays on its own pose policy.
    }

    {
        auto row=ufg::parseAmmoRaceRow("Skyrim.esm|08883C|0.9|1|0.8|1|0.9|1.1|0.9|1.2|0.95|1.2");
        check(row&&row->local==0x8883c);
        check(ufg::ammoRaceRate(&row->rates,0,true,1.1f)==1.f); // overrides old vampire rule
        check(ufg::ammoRaceRate(&row->rates,3,true,1.1f)==1.2f);
        check(ufg::ammoRaceRate(nullptr,0,false,.5f)==.5f);
        check(ufg::ammoRaceRate(&row->rates,5,false,.7f)==.7f); // legacy/unregistered ammo
        auto zero=ufg::parseAmmoRaceRow("Skyrim.esm|D53|0|-|0.65|1.05|0.75|1.05|0.8|1.1|0.9|1.2");
        check(zero&&ufg::ammoRaceRate(&zero->rates,0,false,.5f)==0.f);
        check(ufg::ammoRaceRate(&zero->rates,0,true,.75f)==.75f);
        for(auto bad:{"Skyrim.esm|D53|1", "Skyrim.esm|D53x|1|1|1|1|1|1|1|1|1|1", "Skyrim.esm|D53|NaN|1|1|1|1|1|1|1|1|1", "Skyrim.esm|D53|6|1|1|1|1|1|1|1|1|1", "Skyrim.esm|D53|-0.1|1|1|1|1|1|1|1|1|1", "Skyrim.esm|D53|1|1|1|1|1|1|1|1|1|1|1"})check(!ufg::parseAmmoRaceRow(bad));
        auto endBlank=ufg::parseAmmoRaceRow("Skyrim.esm|D53|1|1|1|1|1|1|1|1|1|");check(endBlank&&!endBlank->rates.get(4,true));
        for(bool normal:{false,true})for(bool silver:{false,true})for(int n:{0,1,100})for(int s:{0,1,100}){
            auto choice=ufg::chooseAutoAmmo(normal,silver,n,s);
            if((normal&&n>0)||(silver&&s>0)||n==0&&s==0)check(choice==ufg::AutoAmmo::none);
            else if(n>0)check(choice==ufg::AutoAmmo::standard);
            else check(choice==ufg::AutoAmmo::silver);
        }
        if(argc==2){
            std::ifstream in(argv[1]);check(in.good());std::string line;unsigned count=0;
            while(std::getline(in,line)){
                if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line[0]=='#')continue;
                auto actual=ufg::parseAmmoRaceRow(line);check(actual.has_value());
                for(unsigned c=0;c<6;++c)for(bool silver:{false,true}){
                    auto rate=actual->rates.get(c,silver);check(rate&&*rate>=0&&*rate<=5);
                    check(ufg::ammoRaceRate(&actual->rates,c,silver,-1)==*rate);
                }
                ++count;
            }
            check(count==954);std::cout<<"Ammo-race table: 954 rows / 9540 cells passed\n";
        }
    }

    {
        using namespace ufg::aim;
        for(unsigned state=0;state<14;++state)for(bool player:{false,true})for(bool own:{false,true})for(bool owner:{false,true})
            check(eligible(player,own,state,owner)==(player&&own&&(state==0||state==9)&&!owner));
        auto north=solve({0,-100,20},{0,1,0},{0,0,20},1000);
        check(north&&north->converged&&std::abs(north->pitch)<1e-6&&std::abs(north->yaw)<1e-6);
        auto east=solve({0,-100,20},{1,0,0},{0,0,20},1000);
        check(east&&east->yaw>1.5f); // same firing state, new view for next shot
        auto close=solve({30,-100,20},{0,1,0},{0,0,20},150);
        check(close&&close->yaw>.5f); // near shoulder-camera parallax
        auto behind=solve({30,-100,20},{0,1,0},{0,0,20},50);
        check(behind&&!behind->converged&&behind->yaw==0); // never shoot backward
        for(Vec dir: {Vec{0,0,1},Vec{0,0,-1},Vec{-1,0,0}}){
            auto a=solve({0,0,0},dir,{0,0,0},20000);check(bool(a));
            check(std::isfinite(a->pitch)&&std::isfinite(a->yaw));
            auto dispersed=ufg::spreadAngles(a->pitch,a->yaw,0,.5f,.5f);
            check(std::abs(dispersed.first-a->pitch)<.001);
        }
        check(!solve({},{},{},100));check(!solve({},{0,1,0},{},0));
        check(!solve({},{0,1,0},{},std::numeric_limits<float>::infinity()));
        check(!solve({std::numeric_limits<float>::quiet_NaN(),0,0},{0,1,0},{},100));
        // A complete 360-degree view sweep must follow the camera, not a cached first angle.
        for(int degrees=-180;degrees<=180;++degrees){
            float yaw=degrees*.01745329252f;Vec dir{std::sin(yaw),std::cos(yaw),0};
            auto a=solve({},dir,{},20000);check(bool(a));
            Vec result{std::sin(a->yaw),std::cos(a->yaw),0};check(dot(result,dir)>.9999f);
        }
        ufg::Recoil kick;kick.shot(7.f*.45f);float sum=0;
        for(int i=0;i<100;++i)sum+=kick.step(.016f);
        check(std::abs(sum-3.15f)<.0001f); // no legacy 3-degree truncation
        kick.clear();kick.shot(3.5f*.45f);sum=0;
        for(int i=0;i<100;++i)sum+=kick.step(.016f);
        check(std::abs(sum-1.575f)<.0001f);
        for(const auto& gun:variants){
            double dt=shotInterval(gun,600);
            if(gun.mode==ufg::FireMode::semi){
                check(dt==gun.semiInterval&&shotInterval(gun,900)==dt);
                ufg::Magazine m;m.capacity=30;m.loaded=30;auto token=m.request(100,dt);
                check(m.authorize(token)&&m.finish(token,1));m.advance(dt-.00001);check(!m.request(100,dt));
                m.advance(.00002);check(bool(m.request(100,dt)));
            }
            if(gun.mode==ufg::FireMode::bolt)check(gun.rate==.07&&gun.semiInterval==0);
        }
    }
    {
        using namespace ufg;
        Magazine m;m.capacity=5;m.loaded=4;m.needsCycle=true;
        check(m.startCycle(1));m.cancel();check(m.needsCycle&&m.cycleBlocked&&m.loaded==4);
        check(!m.request(100,.1));
        check(!resumeBoltClick(false,true,true,true,false,true,true));
        check(!resumeBoltClick(true,false,true,true,false,true,true));
        check(!resumeBoltClick(true,true,true,false,false,true,true));
        check(!resumeBoltClick(true,true,true,true,true,true,true));
        check(!resumeBoltClick(true,true,false,true,false,true,true));
        check(resumeBoltClick(true,true,true,true,false,true,true));
        Trigger t;t.input(true,false);check(m.startCycle(1));
        m.attached=m.ended=true;m.advance(1);check(m.complete(100));
        t.input(false,true);check(!t.wants(FireMode::bolt,false)); // resume-click release never shoots
        t.input(true,true);t.input(false,true);check(t.wants(FireMode::bolt,false));
        m.needsCycle=true;m.cycleBlocked=true;
        std::array<Magazine,2> bank{};std::size_t at=0;
        check(selectMagazine(m,bank,at,1));check(selectMagazine(m,bank,at,0));
        check(m.needsCycle&&m.cycleBlocked&&m.loaded==4);
        check(hudStatus(4,100,true,false,false,true)==HudStatus::needCycle);
        check(hudStatus(0,100,true,false,false,true)==HudStatus::empty);
        check(hudStatus(4,100,true,true,false,true)==HudStatus::reloading);
        for(int rounds:{0,1,3}){
            Magazine partial;partial.loaded=rounds;check(partial.startReload(100,2));partial.cancel();
            check(partial.loaded==rounds&&!partial.needsCycle);
            check(hudStatus(rounds,100,true,false,false)==(rounds?HudStatus::ready:HudStatus::empty));
            check(bool(partial.request(100,.1))==bool(rounds));
        }
    }

    for(unsigned i=0;i<variants.size();++i){
        ufg::Magazine m;m.capacity=variants[i].capacity;const int partial=std::min(3,m.capacity-1);m.loaded=partial;
        check(m.startReload(100,2));m.attached=true;m.cycleBlocked=m.needsCycle;m.cancel();
        check(m.loaded==partial&&!m.reloading&&!m.complete(100));check(m.startReload(100,2));m.cancel();
        if(variants[i].mode==ufg::FireMode::bolt){m.needsCycle=true;check(m.startCycle(2));m.cycleBlocked=m.needsCycle;m.cancel();
            check(m.loaded==3&&m.needsCycle&&m.cycleBlocked&&!m.reloading);
            ufg::Magazine restored;restored.capacity=m.capacity;restored.restore(m.loaded,10,10,false,true,true);
            check(restored.cycleBlocked&&restored.needsCycle);check(restored.startCycle(2));check(!restored.cycleBlocked);
        }
    }
    check(ufg::dodgeStart("tkdr_dodgestart")&&!ufg::externalInterrupt("reloadstop"));
    // Every pair: no Haze gun equipped (fists, sword, bow, spell) and sidearm equipped.
    {   // the slot rule over core + pack long guns, and the pack value range
        std::vector<bool> isLong{true,false,true,true},fav{false,true,true,true};
        check(hazeCarry::chooseSlot(3,hazeCarry::noneSlot,isLong,fav)==3);            // the equipped long gun
        check(hazeCarry::chooseSlot(1,3,isLong,fav)==3);                              // a pistol in hand keeps the favourited previous
        check(hazeCarry::chooseSlot(hazeCarry::noneSlot,hazeCarry::noneSlot,isLong,fav)==2);   // else the first favourited long gun
        {   // the back items by place - in the hand: left = another favourite, right = the gun; else left = primary
            const auto a=hazeCarry::chooseBack(3,3,isLong,fav),b=hazeCarry::chooseBack(hazeCarry::noneSlot,3,isLong,fav),c=hazeCarry::chooseBack(1,3,isLong,fav);
            check(a.right==3&&a.left!=3&&a.left!=hazeCarry::noneSlot&&b.left==3&&b.right==a.left&&c.left==3&&c.right==a.left);
        }
        std::vector<bool> none(4,false);check(hazeCarry::chooseSlot(hazeCarry::noneSlot,0,isLong,none)==hazeCarry::noneSlot);
        check(hazeCarry::packPrimaryValue(0x840)==static_cast<float>(0x100840)&&hazeCarry::packPrimaryValue(0x800)>static_cast<float>(0x2000));
    }
    for(unsigned a=0;a<variants.size();++a)for(unsigned b=a+1;b<variants.size();++b)if(hazeCarry::longGun(a)&&hazeCarry::longGun(b)){
        auto mask=(std::uint64_t{1}<<a)|(std::uint64_t{1}<<b);
        for(unsigned eq:{hazeCarry::none,7u,8u,9u}){
            check(hazeCarry::choose(eq,a,mask)==a);
            auto fresh=hazeCarry::choose(eq,hazeCarry::none,mask);check(fresh==a||fresh==b);
        }
        check(hazeCarry::choose(a,b,mask)==a);
        check(hazeCarry::choose(hazeCarry::none,a,std::uint64_t{1}<<b)==b);
    }

    // Both materials are shared within a gun class but never between classes.
    check(hazeAmmo::count==6&&hazePrices::catalog.size()==57); // 45 active guns + 12 current ammo forms
    for(const auto& entry:hazePrices::catalog)check(entry.local!=0x1014&&entry.local!=0x1018);
    for(unsigned c=0;c<hazeAmmo::count;++c){
        check(hazeAmmo::standard(c)==0x2800+2*c&&hazeAmmo::silver(c)==0x2801+2*c);
        check(hazeAmmo::keyword(c)==0x2820+c);
        for(unsigned other=0;other<hazeAmmo::count;++other){
            check((hazeAmmo::standard(c)==hazeAmmo::standard(other))==(c==other));
            check((hazeAmmo::silver(c)==hazeAmmo::silver(other))==(c==other));
            check(hazeAmmo::standard(c)!=hazeAmmo::silver(other));
        }
    }
    const unsigned expected[]={0,0,0,1,0,4,4,2,2,2,3,1,1,0,3,3,3,4,4,1,0,0,0,3,4,2,5,5,5,5,5,0,3,2,3,0,5,5,1,0,2,1,1,1,4,3,0,0,0,2};
    static_assert(std::size(expected)==variants.size());
    for(unsigned i=0;i<variants.size();++i){
        check(variants[i].cal==expected[i]);
        for(unsigned c=0;c<6;++c){
            check((hazeAmmo::standard(c)==hazeAmmo::standard(variants[i].cal))==(c==expected[i]));
            check(hazeAmmo::standard(c)!=hazeAmmo::silver(c));
        }
        ufg::Magazine m;m.capacity=variants[i].capacity;m.restore(3,8,25,false,false);
        check(m.loaded==std::min(3,m.capacity)&&m.shots==25); // classification change itself never refills
    }

    // N1: the NPC magazine rules moved to tests/npc_gun_policy.cpp (per-gun table values).

    {
        using namespace hazePrices;
        check(multiplier(0)==1&&multiplier(-1)==1&&multiplier(11)==1);
        check(multiplier(NAN)==1&&multiplier(INFINITY)==1);
        check(scaled(6000,.5f)==3000&&scaled(180,2)==360);
        for(const auto& e:catalog){
            check(scaled(e.base,1)==e.base);
            auto first=scaled(e.base,2);auto reapplied=scaled(e.base,2);
            check(first==reapplied&&scaled(e.base,1)==e.base);
            check(scaled(e.base,.1f)>=1&&scaled(e.base,10)==10*e.base);
        }
        std::array<float,14> packet{1,1,4,12,1,.92f,1,1,1,0,47,48,.5f,2};
        check(ufg::settingsReady(packet));
        packet[12]=0;packet[13]=0;check(ufg::settingsReady(packet)); // missing added options use default 1
    }
    {
        using namespace hazeMerchant;
        check(eligibleGuns(1)==eligibleGuns(9));
        check(eligibleGuns(10)==eligibleGuns(14));
        std::uint64_t gone=0;unsigned goneCount=0;   // 1001/1006/102A deleted from the ESP, rows kept
        for(unsigned i=0;i<merchantGuns.size();++i)if(merchantGuns[i].local==0x1001||merchantGuns[i].local==0x1006||merchantGuns[i].local==0x102A){gone|=std::uint64_t{1}<<i;++goneCount;check(!merchantGuns[i].available);}
        check(goneCount==3);
        check(eligibleGuns(50)==(merchantMask&~((std::uint64_t{1}<<20)|(std::uint64_t{1}<<24)|gone)));
        for(unsigned i=26;i<48;++i)check(merchantGuns[i].available||merchantGuns[i].local==0x102A); // Approved additions now sold (+ 2).
        check(merchantGuns.back().local==0x1031&&merchantGuns.back().available&&merchantGuns.back().level==10);
        check(merchantMask==((std::uint64_t{1}<<50)-1));
        check((0x7fffffffu&merchantMask)==0x7fffffffu); // Existing serialized ownership retained.
        check(merchantGuns[20].local==0x1014&&!merchantGuns[20].available);
        check(merchantGuns[24].local==0x1018&&!merchantGuns[24].available);
        check(merchantGuns[21].local==0x1015&&merchantGuns[25].local==0x1019);
        check((eligibleGuns(1)&eligibleGuns(25))==eligibleGuns(1));
        State st;auto initial=advance(st,10,1);check(initial.normal&&initial.gold&&!initial.silver&&initial.guns==eligibleGuns(1));
        auto immediate=advance(st,10,1);check(!immediate.normal&&!immediate.gold&&!immediate.guns&&!immediate.silver);
        auto nine=advance(st,10.25f,9);check(!nine.silver&&!nine.guns);
        auto ten=advance(st,10.5f,10);check(ten.silver&&!ten.normal&&!ten.gold&&ten.guns==(eligibleGuns(10)&~eligibleGuns(1)));
        auto beforeDay=advance(st,10.999f,10);check(!beforeDay.normal&&!beforeDay.silver);
        auto day=advance(st,11,10);check(day.normal&&!day.silver&&day.gold&&day.guns==eligibleGuns(10));
        auto silverDay=advance(st,11.5f,10);check(silverDay.silver&&!silverDay.normal);
        auto tier3=advance(st,11.5f,15);check(tier3.guns==(eligibleGuns(15)&~eligibleGuns(10))&&!tier3.normal&&!tier3.gold);
        auto tier3Again=advance(st,11.5f,15);check(!tier3Again.guns);
        auto restock=advance(st,12,15);check(restock.guns==eligibleGuns(15)&&restock.gold&&restock.normal&&!restock.silver);
        State restored=st;auto reloaded=advance(restored,12,15);check(!reloaded.guns&&!reloaded.normal&&!reloaded.gold&&!reloaded.silver);
        check(topup(1999,2000)==1&&topup(2000,2000)==0&&topup(2010,2000)==0&&topup(0,1)==1);
        auto rollback=advance(restored,8,15);check(!rollback.guns&&!rollback.normal&&!rollback.gold&&!rollback.silver);
    }
    check(reloadTiming(17,false,false).length==2.5&&reloadTiming(17,false,false).attach==.1);
    check(reloadTiming(17,false,true).length==2.5);
    std::array<float,12> settings{};check(!ufg::settingsReady(settings));
    settings={1,1,4,12,1,.92f,1,1,1,0,47,48};check(ufg::settingsReady(settings));
    settings[0]=0;settings[6]=0;settings[7]=0;settings[8]=0;check(ufg::settingsReady(settings)); // deliberate off/zero permitted
    settings[4]=0;check(!ufg::settingsReady(settings));settings[4]=1;
    settings[5]=0;check(!ufg::settingsReady(settings));settings[5]=.92f;
    settings[10]=0;check(!ufg::settingsReady(settings));

    // Removing legacy entries preserves the TP timing reference; both views now use it.
    for(unsigned i=0;i<14;++i) {
        unsigned oldIndex=0;while(oldIndex<previousTiming::variants.size()&&previousTiming::variants[oldIndex].id!=variants[i].id)++oldIndex;
        check(oldIndex<previousTiming::variants.size());
        auto old=previousTiming::variants[oldIndex];auto now=variants[i];
        check(old.capacity==now.capacity&&old.mode==now.mode);
        if(now.mode==ufg::FireMode::bolt)check(old.rate==now.rate);
        for(bool fp:{false,true})for(bool sneak:{false,true}) {
            auto a=reloadTiming(i,fp,sneak);auto b=previousTiming::reloadTiming(oldIndex,false,sneak);
            check(a.length==b.length&&a.sound==b.sound&&a.attach==b.attach);
            for(bool pending:{false,true})for(bool retried:{false,true})for(bool attached:{false,true})
                check(needsSneakRetry(i,pending,sneak,retried,attached,1.3,a.attach)==previousTiming::needsSneakRetry(oldIndex,pending,sneak,retried,attached,1.3,b.attach));
        }
    }
    // New DMRs retain EBR timing in all camera/posture combinations;
    // new bolts retain the tested L118 timing and five-round magazines.
    for(unsigned i=14;i<19;++i) {
        const unsigned reference=variants[i].mode==ufg::FireMode::bolt?5:10;
        check(variants[i].cal<caliberCount);
        for(bool fp:{false,true})for(bool sneak:{false,true}) {
            auto a=reloadTiming(i,fp,sneak),b=reloadTiming(reference,fp,sneak);
            if(i==17)check(a.length==2.5&&a.sound==(sneak?.2:.333333)&&a.attach==(sneak?.533333:.1));
            else check(a.length==b.length&&a.sound==b.sound&&a.attach==b.attach);
        }
        ufg::Magazine gun;gun.capacity=variants[i].capacity;gun.loaded=gun.capacity;
        for(int remaining=gun.capacity-1;remaining>=0;--remaining) {
            ufg::Trigger input;input.input(true,true);check(!input.wants(variants[i].mode,true));
            input.input(false,true);check(input.wants(variants[i].mode,false));
            auto shot=gun.request(100,shotInterval(variants[i]));check(shot&&gun.authorize(shot)&&gun.finish(shot,1));
            check(gun.loaded==remaining);gun.advance(10);
            if(variants[i].mode==ufg::FireMode::bolt&&remaining) {
                gun.needsCycle=true;check(!gun.request(100,.1));
                check(gun.startCycle(2));gun.attached=gun.ended=true;gun.advance(2);
                check(gun.complete(100)&&gun.loaded==remaining);
            }
        }
        check(gun.startReload(100,2));gun.attached=gun.ended=true;gun.advance(2);
        check(gun.complete(100)&&gun.loaded==variants[i].capacity);
    }
    check(variants[18].id==0x1012&&variants[18].cal==4&&variants[18].capacity==5);
    // 0.99.3: old save indices retained; seven additions use their specified class/capacity.
    check(variants[23].id==0x1017&&variants[23].cal==3&&variants[23].mode==ufg::FireMode::semi);
    check(!isDMR(0x1018)&&isDMR(0x1017));
    check(!hazeCarry::longGun(25)&&hazeCarry::longGun(24));
    check(reloadTiming(25,true,true).attach==4.666666&&reloadTiming(25,false,false).length==5.5);
    check(cycleTiming(true,false,24).length<shotInterval(variants[24]));
    // Shell-by-shell loading is checked by shotgun_integration, not this full-magazine contract.
    for(unsigned i=19;i<26;++i)for(bool first:{false,true})for(bool sneak:{false,true}) {
        auto t=reloadTiming(i,first,sneak);check(t.attach>0&&t.attach<t.length-.03);
        ufg::Magazine m;m.capacity=variants[i].capacity;m.loaded=0;
        check(m.startReload(500,t.length-.12));m.advance(t.length);check(!m.complete(500));
        m.attached=true;check(!m.complete(500));m.ended=true;check(m.complete(500)&&m.loaded==m.capacity);
        for(int n=m.capacity;n>0;--n){auto token=m.request(500,shotInterval(variants[i]));check(token&&m.authorize(token)&&m.finish(token,1));m.advance(shotInterval(variants[i])+.01);}
        check(m.loaded==0);
    }
    // Upgrading an old merchant mask adds new unlocked stock without resetting existing bits.
    {hazeMerchant::State st;hazeMerchant::advance(st,10,50);st.gunMask=(std::uint64_t{1}<<19)-1;
     auto p=hazeMerchant::advance(st,10,50);check(p.guns==(hazeMerchant::eligibleGuns(50)&~((std::uint64_t{1}<<19)-1)));}
    // Retiring a saved stock bit never shifts the neighboring ACR/AK-74 bits.
    {hazeMerchant::State st;hazeMerchant::advance(st,10,50);st.gunMask|=std::uint64_t{1}<<20;
     auto p=hazeMerchant::advance(st,12,50);check(!(p.guns&(std::uint64_t{1}<<20))&&(p.guns&(std::uint64_t{1}<<21))&&(p.guns&(std::uint64_t{1}<<22)));}

    check(variants[15].cal==3&&variants[16].cal==3&&variants[17].cal==4);
    using ufg::DrawRoute;
    check(ufg::routeDraw(true,true,true,true,47,47,19,false)==DrawRoute::draw); // Missing cached V action.
    check(ufg::routeDraw(true,true,true,true,47,47,19,true)==DrawRoute::draw); // Already remapped: one action.
    check(ufg::routeDraw(true,true,true,true,19,47,19,true)==DrawRoute::suppress);
    check(ufg::routeDraw(true,true,true,true,19,47,19,false)==DrawRoute::unchanged);
    check(ufg::routeDraw(false,true,true,true,47,47,19,false)==DrawRoute::unchanged);
    check(ufg::routeDraw(true,false,true,true,47,47,19,false)==DrawRoute::unchanged); // Menus/focus.
    check(ufg::routeDraw(true,true,false,true,47,47,19,false)==DrawRoute::unchanged); // Gamepad/mouse.
    check(ufg::routeDraw(true,true,true,false,47,47,19,false)==DrawRoute::unchanged); // External remap.
    check(ufg::routeDraw(true,true,true,true,46,46,34,false)==DrawRoute::draw); // User keys, not hardcoded R/V.
    check(ufg::validKeys(19,47,48,false,false));
    auto swapped=ufg::keyLayout(true,19,47,48);
    check(swapped.draw==47&&swapped.reload==19&&swapped.status==48);
    auto restored=ufg::keyLayout(false,19,47,48);
    check(restored.draw==19&&restored.reload==47);
    auto custom=ufg::keyLayout(true,34,46,48);
    check(custom.draw==46&&custom.reload==34);
    check(!ufg::validKeys(19,19,48,false,false));
    check(!ufg::validKeys(19,47,47,false,false));
    check(!ufg::validKeys(19,47,48,true,false));
    check(!ufg::validKeys(255,47,48,false,false));
    check(!ufg::validKeys(19,41,48,false,false));
    check(ufg::validKeys(0,45,0,false,false)); // Standalone reload needs no draw row.
    check(!ufg::validKeys(0,45,0,true,false));
    check(ufg::fallbackReloadKey(false)==45&&ufg::fallbackReloadKey(true)==0);
    // Reproduce the ordinary-ammo first-shot failure: real projectile, unchanged
    // stock. One proven consumption repair must finish and permit the next shot.
    ufg::Magazine accounting;accounting.loaded=30;
    auto normalToken=accounting.request(500,.1);check(accounting.authorize(normalToken));
    ufg::ShotReceipt normalReceipt;normalReceipt.begin(normalToken,100,200);normalReceipt.observe(100,200);
    int inventory=500;
    if(ufg::repairMissingConsumption(true,true,normalReceipt.confirmed(normalToken),500-inventory,0,inventory))--inventory;
    check(accounting.finish(normalToken,500-inventory)&&!accounting.fault&&accounting.loaded==29);
    accounting.advance(.1);check(accounting.request(inventory,.1)!=0);
    check(!ufg::repairMissingConsumption(true,true,true,2,0,498));
    check(!ufg::repairMissingConsumption(true,true,true,-1,0,501));
    ufg::ShotReceipt receipt;receipt.begin(12,100,200);
    check(!receipt.confirmed(12));receipt.observe(999,200);check(!receipt.confirmed(12));
    receipt.observe(100,200);check(receipt.confirmed(12)&&!receipt.confirmed(11));
    check(ufg::repairMissingConsumption(true,true,receipt.confirmed(12),0,0,500));
    check(!ufg::repairMissingConsumption(true,true,true,1,0,499)); // Never double consume.
    check(!ufg::repairMissingConsumption(true,true,true,0,1,500)); // Other ammo changed: stop.
    check(!ufg::repairMissingConsumption(true,true,false,0,0,500)); // No proven projectile.
    check(!ufg::repairMissingConsumption(true,false,true,0,0,500)); // Unsupported ammunition must not be repaired.
    check(!ufg::repairMissingConsumption(false,true,true,0,0,500));
    receipt.observe(100,200);check(!receipt.confirmed(12)); // Multiple projectiles are ambiguous.
    receipt.begin(13,100,200);receipt.observe(100,201);check(!receipt.confirmed(13));
    check(ufg::settledDamage(10000,10000,true,true)==0); // Observed old hook timing.
    check(std::abs(ufg::settledDamage(10000,9949.69f,true,true)-50.31f)<.001f);
    check(ufg::settledDamage(10000,9949.69f,false,true)==0);
    check(ufg::settledDamage(39,0,true,false)==0);
    check(ufg::settledDamage(39,50,true,true)==0);
    check(ufg::damageRate({.5f,1},false,false,true)==.5f);
    check(ufg::damageRate({.5f,1},true,false,true)==1.f);
    check(ufg::damageRate({.5f,1},false,true,true)==.9f);
    check(ufg::damageRate({.9f,1.1f},true,false,true)==1.1f);
    check(ufg::damageRate({.7f,1},false,false,false)==.7f);
    check(ufg::damageRate({1,1},false,false,true)==.5f);
    check(ufg::damageRate({1,1},false,false,false)==1.f);
    ufg::GunTuning tuning;ufg::Bloom bloom;
    check(std::abs(bloom.fire(tuning,10,false,false)-.2f)<.00001f);
    check(bloom.fire(tuning,10,false,false)>.2f);
    check(std::abs(bloom.fire(tuning,12,false,false)-.2f)<.00001f);
    check(std::abs(bloom.fire(tuning,15,true,false)-.14f)<.00001f);
    check(std::abs(bloom.fire(tuning,20,false,true)-.3f)<.00001f);
    // Independent gun/shooter state; full recovery restores first-shot accuracy.
    ufg::Bloom other;check(std::abs(other.fire(tuning,20,false,false)-.2f)<.00001f);
    for(float pitch:{-1.5707f,-1.f,0.f,1.f,1.5707f})for(int i=0;i<1000;++i){
        auto [x,z]=ufg::spreadAngles(pitch,2.f,1.2f,(i+.5f)/1000.f,float(i%137)/137.f);
        check(std::isfinite(x)&&std::isfinite(z));
        float dot=std::cos(pitch)*std::cos(x)*std::cos(z-2.f)+std::sin(pitch)*std::sin(x);
        check(dot>=std::cos(1.201f*.01745329252f)-.000001f);
    }
    for(float pitch:{-1.4f,0.f,1.4f}){auto angles=ufg::spreadAngles(pitch,1.f,0,1,1);check(std::abs(angles.first-pitch)<.00001f&&std::abs(angles.second-1.f)<.00001f);}
    // DMR ADS + crouch + mastery can yield a 0.0168-degree cone. The old
    // float 1-cos sampler collapsed half its samples to the exact center and
    // could exceed that small cone. MCM can produce still smaller cones.
    for(float cone:{.001f,.007f,.0168f,.028f,.07f,.28f}){
        double squaredMean=0;
        constexpr unsigned count=8192;
        for(unsigned i=0;i<count;++i){
            auto [pitch,yaw]=ufg::spreadAngles(0.f,0.f,cone,(i+.5f)/count,float(i%137)/137.f);
            check(pitch!=0.f||yaw!=0.f);
            const double x=std::cos(double(pitch))*std::sin(double(yaw));
            const double y=std::cos(double(pitch))*std::cos(double(yaw));
            const double z=-std::sin(double(pitch));
            const double angle=std::atan2(std::hypot(x,z),y)/.017453292519943295;
            check(angle<=double(cone)*1.00001);
            squaredMean+=angle*angle;
        }
        // For these narrow uniform solid-angle cones, mean radius squared is
        // cone^2/2 to better than 0.01%. This catches distribution distortion.
        const double expected=double(cone)*cone*.5;
        check(std::abs(squaredMean/count-expected)<expected*.0001);
    }
    auto exactZero=ufg::spreadAngles(.31f,-.8f,0.f,.99f,.4f);
    check(exactZero.first==.31f&&exactZero.second==-.8f);
    using RG=ufg::RecoilGate;
    check(ufg::recoilGate(true,true,true,true,true,0)==RG::ready);
    check(ufg::recoilGate(true,true,true,true,true,9)==RG::ready);
    check(ufg::recoilGate(false,true,true,true,true,0)==RG::disabled);
    check(ufg::recoilGate(true,true,false,true,true,0)==RG::missingAPI);
    check(ufg::recoilGate(true,true,true,false,true,0)==RG::smoothDisabled);
    check(ufg::recoilGate(true,true,true,true,false,0)==RG::cameraOwned);
    check(ufg::recoilGate(true,true,true,true,true,3)==RG::unsupportedCamera);
    // SmoothCam ownership release restores eligibility without sticky failure state.
    check(ufg::recoilGate(true,true,true,true,true,9)==RG::ready);
    // without SmoothCam.dll the SmoothCam API/enable state is not consulted.
    check(ufg::recoilGate(true,false,false,false,true,0)==RG::ready);
    check(ufg::recoilGate(true,false,false,false,true,9)==RG::ready);
    check(ufg::recoilGate(false,false,false,false,true,0)==RG::disabled);
    check(ufg::recoilGate(true,false,false,false,false,0)==RG::cameraOwned);   // another CINEMACAM borrower
    check(ufg::recoilGate(true,false,false,false,true,3)==RG::unsupportedCamera);
    for(int fps:{30,60,120}){
        ufg::Recoil r;r.shot(.45f);float applied=0;
        for(int i=0;i<fps;++i)applied+=r.step(1.0f/fps);
        check(std::abs(applied-.45f)<.00001f);
    }
    check(!ufg::blockedBullet(false,true,false)); // Vanilla arrow/bolt passthrough.
    check(ufg::blockedBullet(true,true,false)); // Bullet and ordinary bow/crossbow.
    check(!ufg::blockedBullet(true,true,true)); // Original or UFG gun.
    check(!ufg::blockedBullet(true,false,false)); // Ammo may be selected before weapon.
    ufg::Recoil kick;kick.shot(.45f);float total=0;
    for(int i=0;i<120;++i)total+=kick.step(1.0f/60);
    check(std::abs(total-.45f)<.00001f&&kick.pending==0);
    kick.shot(.45f,.5f);check(kick.pending<.45f);kick.clear();check(kick.step(.016f)==0);
    for(int i=0;i<1000;++i)kick.shot(2);check(kick.pending<=3&&kick.heat<=1);
    check(kick.step(-1)==0);kick.clear();

    check(ufg::jsonString("Ammo \"NATO\"\n\\")=="\"Ammo \\\"NATO\\\"\\u000a\\\\\"");
    ufg::VisibilityLease visibility;
    check(!visibility.release().has_value());
    visibility.capture(true);check(visibility.release()==true);check(!visibility.release().has_value());
    visibility.capture(false);check(visibility.release()==false); // Preserve another UI mod's hidden state.
    using HS=ufg::HudStatus;
    check(ufg::hudStatus(23,426,true,false,false)==HS::ready);
    check(ufg::hudStatus(23,426,false,false,false)==HS::wrongAmmo);
    check(ufg::hudStatus(0,426,true,true,false)==HS::reloading);
    check(ufg::hudStatus(0,426,true,false,false)==HS::empty);
    check(ufg::hudStatus(23,0,true,false,false)==HS::noAmmo);
    check(ufg::hudStatus(23,426,true,true,true)==HS::fault);
    check(ufg::hudRounds(23,8)==8&&ufg::hudRounds(23,426)==23);
    ufg::HudClock clock;check(!clock.advance(.02));check(clock.advance(.04));check(!clock.advance(.01));
    check(reloadTiming(0,true,false).length==2.5);
    check(reloadTiming(0,true,true).length==2.5);
    check(reloadTiming(0,false,true).length==2.5);
    check(reloadTiming(0,true,true).sound==.2);
    check(needsSneakRetry(0,false,true,false,false,.9));
    check(!needsSneakRetry(0,false,true,true,false,9));
    check(!needsSneakRetry(0,false,true,false,true,9));
    check(!needsSneakRetry(0,true,true,false,false,9));
    check(!needsSneakRetry(static_cast<unsigned>(variants.size()),false,true,false,false,9));
    check(ufg::material(true,false,true)==ufg::Material::silver); // Missing keyword regression; identity wins.
    check(ufg::material(false,true,true)==ufg::Material::silver);
    check(ufg::material(false,false,true)==ufg::Material::standard);
    check(ufg::material(false,false,false)==ufg::Material::unknown);
    check(ufg::damageRate({},ufg::material(true,false,true)==ufg::Material::silver,false,true)==1.f);
    using ufg::Magazine;
    {
        // Real MCM sequence: click while Journal is open, close Journal, then
        // run the main update. Menu blocking must retain the captured request.
        ufg::MagazineRecoveryQueue recovery;
        recovery.request({7,0x801,12});
        check(!recovery.take(true));
        check(!recovery.take(true));
        const auto requested=recovery.take(false);
        check(requested&&requested->session==7&&requested->weapon==0x801&&requested->owner==12);
        check(!recovery.take(false)); // One click must never recover twice.
        Magazine healthy;healthy.loaded=11;
        check(!healthy.recoverFault()&&healthy.loaded==11&&!healthy.fault);
        healthy.fault=true;
        recovery.request({7,0x801,12});
        check(!recovery.take(true));
        check(recovery.take(false).has_value()&&healthy.recoverFault());
        check(!healthy.fault&&healthy.loaded==0&&!recovery.take(false));
    }
    Magazine m; m.loaded=30; int stock=100;
    for(int i=0;i<30;i++) { auto t=m.request(stock,.1);check(t);check(m.authorize(t));check(!m.authorize(t));--stock;check(m.finish(t,1));m.advance(.1); }
    check(m.loaded==0&&m.shots==30&&!m.request(stock,.1));
    check(m.startReload(stock,2.4));m.advance(9);check(!m.complete(stock));
    m.attached=true;check(!m.complete(stock));m.ended=true;check(m.complete(stock));check(m.loaded==30&&stock==70);
    m.loaded=15;check(m.startReload(stock,2.4));m.attached=true;m.cancel();check(!m.complete(stock)&&m.loaded==15);
    // No arbitrary 3-second lockout after cancellation.
    auto t=m.request(stock,.1);check(t&&m.authorize(t));check(m.finish(t,1));check(m.loaded==14);
    m.advance(1);t=m.request(stock,.1);m.invalidateUnstarted();check(!m.authorize(t));
    check(m.startReload(stock,2.4));m.attached=true;m.ended=true;check(!m.complete(stock));m.advance(2.4);check(m.complete(stock));
    t=m.request(stock,.1);check(t);auto saved=m.sequence;m.restore(15,saved,31,false);check(m.loaded==15&&!m.authorize(t));
    t=m.request(stock,.1);check(m.authorize(t));check(!m.finish(t,2)&&m.fault);
    auto restoredFault=m;
    restoredFault.restore(m.loaded,m.sequence,m.shots,m.fault);
    check(!restoredFault.startReload(stock,2.4));
    restoredFault.pending=t+1;
    check(!restoredFault.recoverFault()&&restoredFault.fault&&restoredFault.pending==t+1&&restoredFault.loaded==m.loaded);
    restoredFault.invalidateUnstarted();
    const auto stockBeforeRecovery=stock;
    check(restoredFault.recoverFault()&&!restoredFault.fault&&restoredFault.loaded==0&&restoredFault.shots==m.shots&&stock==stockBeforeRecovery);
    check(restoredFault.startReload(stock,2.4));
    check(!restoredFault.recoverFault()&&restoredFault.reloading);
    m.restore(4,m.sequence,32,false);t=m.request(2,.1);check(m.loaded==2&&t);check(!m.request(2,.1));
    m.authorize(t);m.advance(10);check(m.loaded==1&&m.pending==t); // No burst catchup/retry during outstanding call.
    // Exercise the same bank transition used by the native weapon selector.
    std::array<Magazine,5> bank;std::size_t active=0;Magazine current;current.loaded=23;
    auto stale=current.request(100,.1);
    check(ufg::selectMagazine(current,bank,active,1));check(current.loaded==0&&bank[0].loaded==23);
    check(!current.authorize(stale));current.loaded=9;
    check(current.startReload(100,5.38));current.attached=true;
    check(ufg::selectMagazine(current,bank,active,0));check(current.loaded==23&&!current.reloading);
    check(ufg::selectMagazine(current,bank,active,1));check(current.loaded==9&&!current.reloading);
    auto pending=current.request(100,.1);check(current.authorize(pending));
    check(!ufg::selectMagazine(current,bank,active,2));check(active==1&&current.loaded==8);
    check(current.finish(pending,1));check(ufg::selectMagazine(current,bank,active,2));
    check(!current.authorize(pending));check(bank[1].loaded==8&&bank[1].shots==1);
    check(!ufg::selectMagazine(current,bank,active,5));
    for(auto v:variants)for(bool first:{false,true}) {
        double length=first?v.firstLength:v.thirdLength, sound=first?v.firstSound:v.thirdSound;
        check(sound>=0&&sound<length-.12&&length<8);
        Magazine trial;trial.loaded=9;check(trial.startReload(100,length-.12));
        trial.attached=true;trial.ended=true;trial.advance(length-.13);check(!trial.complete(100));
        trial.advance(.02);check(trial.complete(100)&&trial.loaded==30);
        trial.loaded=9;check(trial.startReload(100,length-.12));
        trial.restore(9,trial.sequence,7,false);check(!trial.reloading&&trial.loaded==9&&!trial.complete(100));
    }
    // Selected first-person animation must complete only with both signals.
    check(variants[0].id==0x801&&variants[0].firstLength==1.3);
    Magazine selected;selected.restore(23,1000,7,false);
    check(selected.startReload(500,variants[0].firstLength-.12));
    selected.advance(2);check(!selected.complete(500));
    selected.attached=true;check(!selected.complete(500));
    selected.ended=true;check(selected.complete(500)&&selected.loaded==30);
    selected.loaded=9;check(selected.startReload(500,variants[0].firstLength-.12));
    selected.attached=true;selected.cancel();selected.ended=true;selected.advance(3);
    check(!selected.complete(500)&&selected.loaded==9);
    auto resumed=selected.request(500,.1);check(selected.authorize(resumed)&&selected.finish(resumed,1)&&selected.loaded==8);
    // Every supported capacity survives full consumption and event-gated refill.
    for(int capacity:{2,5,7,10,15,20,30,40,50}) {
        Magazine x;x.capacity=capacity;x.loaded=capacity;int inventory=500;
        check(ufg::hudRounds(capacity,inventory,capacity)==capacity);
        for(int i=0;i<capacity;++i){auto shot=x.request(inventory,.1);check(shot&&x.authorize(shot));--inventory;check(x.finish(shot,1));x.advance(.1);}
        check(x.loaded==0&&x.startReload(inventory,1));x.advance(2);check(!x.complete(inventory));x.attached=x.ended=true;check(x.complete(inventory)&&x.loaded==capacity);
    }
    using FM=ufg::FireMode;
    for(auto mode:{FM::semi,FM::bolt}) {
        ufg::Trigger input;input.input(true,true);check(!input.wants(mode,true));
        for(int i=0;i<120;++i){input.input(true,true);check(!input.wants(mode,true));}
        input.input(false,true);check(input.wants(mode,false));check(!input.wants(mode,false));
        input.input(false,true);check(!input.wants(mode,false)); // No orphan release.
        input.input(true,false);input.input(false,true);check(!input.wants(mode,false)); // Press started while busy.
        input.input(true,true);input.input(false,false);check(!input.wants(mode,false)); // Release invalid/cooldown.
        input.input(true,true);input.clear();input.input(false,true);check(!input.wants(mode,false)); // Menu/reload/equip cancellation.
        input.input(true,true);input.input(false,true);check(input.wants(mode,false)); // Fresh gesture recovers.
    }
    ufg::Trigger automatic;automatic.input(true,true);
    for(int i=0;i<10;++i)check(automatic.wants(FM::automatic,true));
    automatic.input(false,true);check(!automatic.wants(FM::automatic,false));
    Magazine bolt;bolt.capacity=10;bolt.loaded=10;
    for(int i=9;i>=0;--i){
        auto shot=bolt.request(500,.1);check(shot&&bolt.authorize(shot));bolt.needsCycle=bolt.loaded>0;check(bolt.finish(shot,1));bolt.advance(.1);
        check(bolt.loaded==i);
        if(i){
            check(!bolt.request(500,.1));check(bolt.startCycle(2));bolt.attached=true;bolt.advance(3);check(!bolt.complete(500));
            bolt.cancel();check(bolt.needsCycle&&bolt.loaded==i&&!bolt.request(500,.1));
            bolt.restore(i,bolt.sequence,bolt.shots,false,true);check(bolt.needsCycle&&!bolt.reloading&&!bolt.request(500,.1));
            check(bolt.startCycle(2));bolt.attached=bolt.ended=true;bolt.advance(2);check(bolt.complete(500)&&bolt.loaded==i&&!bolt.needsCycle);
        }
    }
    check(!bolt.startCycle(2)&&bolt.startReload(500,1));bolt.attached=bolt.ended=true;bolt.advance(1);check(bolt.complete(500)&&bolt.loaded==10);
    std::array<Magazine,2> classes;classes[0].capacity=10;classes[1].capacity=7;
    active=0;bolt.needsCycle=true;bolt.loaded=9;
    check(ufg::selectMagazine(bolt,classes,active,1)&&bolt.capacity==7);
    check(ufg::selectMagazine(bolt,classes,active,0)&&bolt.capacity==10&&bolt.loaded==9&&bolt.needsCycle);
    check(variants.size()==50&&variants[3].capacity==50&&variants[7].capacity==7&&variants[46].capacity==100);
    check(variants.back().id==0x1031&&hazeGun::akimbo(0x1031)&&variants.back().cal==2);
    for(bool first:{false,true})for(bool sneak:{false,true}){
        const auto minigun=reloadTiming(48,first,sneak),m249=reloadTiming(46,first,sneak);
        check(minigun.length==m249.length&&minigun.sound==m249.sound&&minigun.attach==m249.attach);
    }
    check(reloadTiming(9,true,false).length==2.666667&&reloadTiming(9,true,true).length==2.666667);
    check(reloadTiming(5,false,false).length==2.5&&reloadTiming(5,true,true).attach==.666667);
    check(cycleTiming(false,false).length==2.4&&cycleTiming(false,true).length==2.8&&cycleTiming(true,true).sound==2);
    check(!needsSneakRetry(10,false,true,false,false,1.0,1.1));
    check(needsSneakRetry(10,false,true,false,false,1.31,1.1));
    // F01: no authored attach -> half the clip, never under the default; an authored one is kept.
    check(retryAttachAt(1.1,3.77)==1.1&&std::abs(retryAttachAt(0,3.7666667)-1.88333335)<1e-6&&retryAttachAt(0,1.)==.666667&&retryAttachAt(0,0)==.666667);
    check(!needsSneakRetry(10,false,true,false,false,1.15,retryAttachAt(0,3.7666667))&&needsSneakRetry(10,false,true,false,false,2.09,retryAttachAt(0,3.7666667)));
    ufg::DeferredPosture posture;
    posture.press(false);check(posture.target==true&&!posture.take(false)); // Never before real completion.
    posture.completed();check(posture.take(false)==true&&!posture.take(false)); // Exactly one toggle.
    posture.press(true);posture.completed();check(posture.take(true)==false); // Stand after crouched cycle.
    posture.press(false);posture.press(false);posture.completed();check(!posture.take(false)); // Double press cancels.
    posture.press(false);posture.press(false);posture.press(false);posture.completed();check(posture.take(false)==true);
    posture.press(false);posture.cancel();posture.completed();check(!posture.take(false)); // Interrupted/load/menu does not replay.
    posture.press(false);posture.completed();check(!posture.take(true)); // Already changed externally, no second toggle.
    ufg::DryFire dry;check(!dry.click(1));check(dry.click(0));
    for(int i=0;i<10;++i)check(!dry.click(0));
    dry.advance(.125);check(!dry.click(0));dry.advance(.125);check(dry.click(0));
    dry.clear();check(dry.click(0));
    for(const auto& variant:variants){Magazine empty;empty.capacity=variant.capacity;empty.loaded=0;
        const int stock=std::max(100,variant.capacity); // Enough reserve to exercise a full reload, including the Minigun.
        check(!empty.request(stock,.1)&&!empty.reloading&&empty.loaded==0);
        check(empty.startReload(stock,1));empty.attached=empty.ended=true;empty.advance(1);check(empty.complete(stock)&&empty.loaded==variant.capacity);
        for(bool crouched:{false,true}){
            ufg::DeferredPosture queued;empty.loaded=1;
            check(empty.startReload(stock,1));queued.press(crouched);
            check(!queued.take(crouched));empty.advance(.5);check(!empty.complete(stock));
            empty.attached=empty.ended=true;empty.advance(.5);check(empty.complete(stock));queued.completed();
            check(queued.take(crouched)==!crouched&&!queued.take(crouched));
            check(empty.loaded==variant.capacity&&!empty.reloading);
        }
    }
    // Existing NPC reserve remains intact while repeated hit recovery grants are blocked.
    int npcReserve=100;
    for(int shot=0;shot<300;++shot)if(!ufg::blockRecoveredBullet(true,true,1,false))++npcReserve;
    check(npcReserve==100);
    check(!ufg::blockRecoveredBullet(false,true,1,false)); // ordinary loose-ammo pickup/trade
    check(!ufg::blockRecoveredBullet(true,false,1,false)); // unrelated ammo/loot during a hit
    check(!ufg::blockRecoveredBullet(false,false,1,false)); // vanilla arrows
    check(ufg::blockRecoveredBullet(true,true,2,false)&&ufg::blockRecoveredBullet(true,true,1,true)); // perk / extra adds
    // hit marks - dead corpse any age (30 min), alive within 60 s, never the player, no mark = free
    check(ufg::blockMarkedRecovery(true,false,0,true)&&ufg::blockMarkedRecovery(true,false,1700,true)&&!ufg::blockMarkedRecovery(true,false,1900,true));
    check(ufg::blockMarkedRecovery(true,false,59,false)&&!ufg::blockMarkedRecovery(true,false,61,false));
    check(!ufg::blockMarkedRecovery(true,true,0,true)&&!ufg::blockMarkedRecovery(true,false,-1,true)&&!ufg::blockMarkedRecovery(false,false,0,true));
    // review M2: an add from a real reference (ammo handed to a companion / put in a corpse) always passes
    check(!ufg::blockMarkedRecovery(true,false,0,true,true)&&!ufg::blockMarkedRecovery(true,false,10,false,true)&&ufg::blockMarkedRecovery(true,false,10,false,false));
    {   // legit Haze ammo of a hit actor - held 30 at the first hit; sourceless adds are recoveries; own gives / removals tracked
        ufg::LegitAmmo l{30};
        check(l.added(1,false)==1&&l.legit==30&&l.excess(31)==1);          // a corpse round
        check(l.added(5,true)==0&&l.legit==35);                            // handed over / looted in
        l.expect=2;check(l.added(3,false)==1&&l.legit==37&&l.expect==0);   // own give of 2 + 1 recovery
        l.removed(7);check(l.legit==30);                                   // the NPC fired 7
        l.self=4;l.removed(4);check(l.legit==30&&l.self==0);               // our own removal does not lower it
        l.removed(40);check(l.legit==0&&l.excess(0)==0&&l.added(0,false)==0&&l.added(-3,false)==0);
    }
    {
      hazeStory::State s{};
      hazeStory::evaluate(s,1,20,false,10); check(s.stage==0);
      hazeStory::evaluate(s,1,0,false,10); check(s.stage==0);
      check(!hazeStory::complete(s));
      hazeStory::evaluate(s,2,0,false,10); check(s.stage==10 && s.spawn && !s.intro);
      auto restored=s; hazeStory::evaluate(restored,2,0,true,10);check(restored.stage==20);
      check(!restored.intro); // Interrupted dialogue has not committed.
      check(hazeStory::complete(restored));check(restored.stage==100&&restored.intro);
      hazeStory::evaluate(restored,1,1,false,10);check(restored.stage==100);
      check(!hazeStory::complete(restored));
      hazeStory::State fresh{};hazeStory::evaluate(fresh,10,10,false,10);check(fresh.silver&&fresh.spawn);
      hazeStory::evaluate(fresh,1,1,false,10);check(fresh.silver);
      hazeStory::State external{};hazeStory::evaluate(external,100,100,true,0);check(!external.silver);
      hazeStory::migrate(external,true);check(external.intro&&external.spawn&&external.silver&&external.migrated);
      hazeMerchant::State vendor{};auto plan=hazeMerchant::advance(vendor,1,50,false);check(!plan.silver);
      plan=hazeMerchant::advance(vendor,1,1,true);check(plan.silver);
      plan=hazeMerchant::advance(vendor,1.9f,1,true);check(!plan.silver);
      plan=hazeMerchant::advance(vendor,2,1,true);check(plan.silver);
    }
    // Interrupted bolt may be resolved by a fully completed magazine reload.
    for(int remaining=1;remaining<5;++remaining){
      Magazine m;m.capacity=5;m.loaded=remaining;m.needsCycle=m.cycleBlocked=true;
      check(m.startReload(100,2));check(m.needsCycle&&!m.cycling);
      m.advance(1);m.attached=true;check(!m.complete(100)&&m.needsCycle);
      m.cancel();check(m.loaded==remaining&&m.needsCycle&&m.cycleBlocked);
      Magazine restored;restored.capacity=5;
      restored.restore(m.loaded,m.sequence,m.shots,false,m.needsCycle,m.cycleBlocked);
      check(restored.needsCycle&&restored.cycleBlocked);
      check(restored.startReload(100,2));restored.attached=restored.ended=true;restored.advance(2);
      check(restored.complete(100)&&restored.loaded==5&&!restored.needsCycle&&!restored.cycleBlocked);
      m.loaded=remaining;check(!m.startReload(remaining,2)&&m.needsCycle);
      check(m.startCycle(1));m.attached=m.ended=true;m.advance(1);
      check(m.complete(remaining)&&!m.needsCycle&&m.loaded==remaining);
    }
    // reloadStop used to exit the graph after cancellation must never grant rounds.
    for(bool bolt:{false,true})for(int remaining:{0,3}){
      Magazine m;m.capacity=5;m.loaded=remaining;
      if(bolt&&remaining){m.needsCycle=true;check(m.startCycle(.2));}
      else check(m.startReload(100,.2));
      m.cancel();m.attached=m.ended=true;m.advance(1);
      check(!m.complete(100)&&m.loaded==remaining&&!m.reloading);
      if(bolt&&remaining)check(m.needsCycle&&m.cycleBlocked);
    }
    {   // Spread values cannot affect recoil. Only stationary crouched MGs get half.
        for(bool machineGun:{false,true})for(bool crouched:{false,true})for(bool moving:{false,true}){
            const auto scale=ufg::stanceRecoilScale(machineGun,crouched,moving);
            const auto expected=machineGun&&crouched&&!moving?.5f:1.f;
            check(scale==expected);
            ufg::Recoil stance,standing;
            for(int shot=0;shot<24;++shot){
                stance.shot(4.f,scale);standing.shot(4.f);
                check(std::fabs(stance.pending-standing.pending*expected)<1e-6f);
                check(std::fabs(stance.step(.03f)-standing.step(.03f)*expected)<1e-6f);
            }
        }
    }
    std::cout<<"PASS: canceled graph completion cannot refill; 19 reload posture transitions; dry-fire, bolt, NPC, save, trigger and existing regressions\n";
}

