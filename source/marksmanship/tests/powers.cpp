#include "PowerPolicy.h"
#include <iostream>
#include <cstdlib>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool b,const char* msg){++checks;if(!b){std::cerr<<msg<<'\n';std::exit(1);}}
int main(){
    DeadEyeCharge c;
    check(!c.input(true,true,0),"press cannot shoot");
    check(c.progress(1)==.5f,"half charge at one second");
    check(!c.input(false,true,1.99),"early release cannot fire");
    check(!c.active()&&c.progress(2)==0,"early release clears gauge");
    c.input(true,true,2);check(c.progress(5)==1,"no overcharge");
    check(c.input(false,true,5),"charged release fires");
    check(!c.input(false,true,5.1),"one release cannot fire twice");
    c.input(true,true,6);c.interrupt();
    check(!c.input(false,true,9),"interrupt cannot leave delayed shot");
    c.reset(true);c.input(true,true,10);
    check(!c.input(false,true,13),"activation during a held click needs fresh press");
    c.input(true,true,14);check(!c.input(false,false,17),"invalid release does not fire");
    // F1: third-person ADS charge. Mirrors Plugin: hold=deadEyeAdsHold(ads.active,userExit);
    // cancel -> cancelCharge (interruptCharge while charging); then chargeInput(hold.pressed).
    for(int exitKind=0;exitKind<4;++exitKind){ // 0 user release, 1 stamina, 2 toggle timeout, 3 sprint/dodge/menu/equip
        PowerController e;float m=500;int l=0;PowerContext sniper{42,WeaponClass::sniper,true,false,false,false,30,30};
        check(e.activate(Power::deadEye,1,sniper,0,m,l,false)==PowerFailure::none,"dead eye active");
        auto step=[&](bool ads,bool userExit,double now){
            auto hold=deadEyeAdsHold(ads,userExit);if(hold.cancel&&e.charging(now))e.interruptCharge();
            return e.chargeInput(hold.pressed,true,now);};
        check(!step(true,false,1),"ADS entry starts the charge");
        check(!step(true,false,3.5),"holding ADS past 2 s does not fire");
        const bool fired=step(false,exitKind==0,3.6);
        check(fired==(exitKind==0),exitKind==0?"player's own ADS release fires":"automatic ADS cancel never fires");
        if(exitKind)check(!e.charging(3.6)&&!step(false,false,3.7)&&!step(false,true,3.8),"cancelled charge cannot fire later");
    }
    {   // ADS already held when Dead Eye is activated: a fresh ADS entry is required (no fire on exit).
        PowerController e;float m=500;int l=0;PowerContext sniper{42,WeaponClass::sniper,true,false,false,false,30,30};
        e.activate(Power::deadEye,1,sniper,0,m,l,true);
        check(!e.chargeInput(true,true,1)&&!e.charging(2.5),"held ADS at activation does not charge");
        check(!e.chargeInput(false,true,3),"exiting that held ADS does not fire");
        check(!e.chargeInput(true,true,3.1)&&e.chargeInput(false,true,5.2),"fresh ADS hold then release fires");
    }
    check(!deadEyeAdsHold(false,false).pressed&&deadEyeAdsHold(false,false).cancel&&!deadEyeAdsHold(false,true).cancel&&deadEyeAdsHold(true,false).pressed,"hold mapping");
    PowerController p;float mana=149;int loaded=0;
    PowerContext ctx{42,WeaponClass::dmr,true,false,false,false,100,20};
    check(p.activate(Power::curtainCall,2,ctx,0,mana,loaded)==PowerFailure::magicka,"require mana");
    check(mana==149&&loaded==0&&p.cooldown(Power::curtainCall,0)==0,"failure has no side effects");
    mana=150;ctx.inventoryAmmo=0;
    check(p.activate(Power::curtainCall,2,ctx,0,mana,loaded)==PowerFailure::ammunition,"no magic inventory bullets");
    ctx.inventoryAmmo=3;
    check(p.activate(Power::curtainCall,2,ctx,0,mana,loaded)==PowerFailure::ammunition,"four real bullets required");
    ctx.inventoryAmmo=100;ctx.reloading=true;
    check(p.activate(Power::curtainCall,2,ctx,0,mana,loaded)==PowerFailure::busy,"cannot activate while reloading");
    ctx.reloading=false;
    check(p.activate(Power::curtainCall,2,ctx,0,mana,loaded)==PowerFailure::none,"empty magazine is allowed");
    check(loaded==4&&mana==0&&ctx.inventoryAmmo==100,"refill changes loaded, no inventory creation");
    auto preview=p.previewShot(42,.1);
    check(preview.spreadMultiplier==0&&p.remainingShots()==4,"spread preview before launch does not spend rounds");
    check(!p.confirmedShot(99,.1).enhanced&&p.remainingShots()==4,"another weapon cannot consume power");
    for(int i=0;i<3;++i){auto s=p.confirmedShot(42,i+1);check(s.enhanced&&!s.finale&&s.damageBonus==.10f&&s.slowFraction==.8f&&!s.end,"first three shots");}
    auto last=p.confirmedShot(42,4);
    check(last.finale&&last.damageBonus==.30f&&last.recoilMultiplier==2&&last.spreadMultiplier==0,"finale snapshot");
    check(last.end.weapon==42&&last.end.emptyMagazine&&p.kind()==Power::none,"last shot clears original magazine");
    check(p.cooldown(Power::curtainCall,4)==56,"completion does not erase cooldown");
    mana=150;check(p.activate(Power::curtainCall,2,ctx,5,mana,loaded)==PowerFailure::cooldown,"cooldown cannot be bypassed by early end");
    ctx.weaponClass=WeaponClass::sniper;
    check(p.activate(Power::deadEye,2,ctx,5,mana,loaded)==PowerFailure::none,"separate ability cooldowns");
    p.chargeInput(true,true,5);check(p.chargeProgress(6)==.5f,"HUD charge driven by gameplay state");
    check(p.chargeInput(false,true,7),"dead eye ready release");
    auto eye=p.confirmedShot(42,7);
    check(eye.criticalChancePoints==30&&eye.criticalMaxHealthFraction==.1f&&eye.damageBonus==.4f,"dead eye rank two snapshot (+40%)");
    check(eye.end.emptyMagazine&&eye.end.weapon==42,"dead eye ends empty");
    mana=150;check(p.activate(Power::deadEye,1,ctx,205,mana,loaded)==PowerFailure::none,"ready at cooldown boundary");
    p.chargeInput(true,true,209);
    check(!p.chargeInput(false,true,211),"six second deadline includes charging");
    auto expired=p.update(211,42,true,false);check(expired.emptyMagazine,"timeout clears ammo");
    ctx.weaponClass=WeaponClass::assault;mana=150;ctx.inventoryAmmo=3;ctx.capacity=30;
    check(p.activate(Power::overheat,1,ctx,300,mana,loaded)==PowerFailure::none&&loaded==3,"overheat refill limited by actual stock");
    check(p.rateMultiplier(301)==1.2f,"overheat changes rate not base interval additive");
    auto switched=p.update(301,99,true,false);
    check(switched.weapon==42&&!switched.emptyMagazine,"overheat switch preserves original rounds");
    check(!p.confirmedShot(42,301).enhanced,"buff ends immediately after switch");
    check(p.cooldown(Power::overheat,301)==54,"weapon switch preserves cooldown");
    mana=150;ctx.weaponClass=WeaponClass::dmr;ctx.inventoryAmmo=100;
    p.activate(Power::curtainCall,1,ctx,400,mana,loaded);
    check(p.update(401,42,true,true).emptyMagazine,"combat end clears curtain rounds");
    auto saved=p.remainingCooldowns(401);PowerController restored;
    restored.restoreCooldowns(saved,0);
    check(restored.cooldown(Power::curtainCall,0)==59&&restored.kind()==Power::none,"load preserves cooldown without resuming transient buffs");
    for(unsigned rank:{1u,2u}){
        PowerController window;mana=500;loaded=0;
        check(window.activate(Power::curtainCall,rank,ctx,0,mana,loaded)==PowerFailure::none,"both curtain ranks activate");
        check(window.remainingSeconds(0)==10&&window.remainingFraction(0)==1,"curtain starts with ten real seconds and full HUD");
        check(window.remainingFraction(5)==.5f,"curtain HUD uses ten second denominator");
        check(window.active(7)&&window.active(9.999)&&!window.active(10),"curtain stays active beyond old seven second boundary and expires at ten");
        check(!window.update(7,42,true,false),"old deadline cannot clear curtain magazine");
        auto timeout=window.update(10,42,true,false);
        check(timeout.reason==PowerEndReason::expired&&timeout.emptyMagazine&&timeout.weapon==42,"ten second timeout clears original curtain magazine");
        check(window.remainingFraction(10)==0&&window.cooldown(Power::curtainCall,10)==50,"curtain expiry clears HUD and preserves sixty second cooldown");
        window.resetCooldowns();mana=500;
        window.activate(Power::curtainCall,rank,ctx,10,mana,loaded);
        for(int i=0;i<3;++i)window.confirmedShot(42,10.1+i*.1);
        auto extendedFinale=window.confirmedShot(42,16.5);
        check(extendedFinale.finale&&extendedFinale.end.reason==PowerEndReason::shot&&!window.active(16.5),"fourth shot in extended second still ends curtain immediately");
    }
    PowerController hud;ctx.weaponClass=WeaponClass::assault;mana=1000;loaded=0;
    check(hud.remainingFraction(0)==0,"inactive HUD timer hidden");
    hud.activate(Power::overheat,1,ctx,0,mana,loaded);
    check(hud.remainingSeconds(0)==3&&hud.remainingFraction(0)==1,"rank one duration starts full");
    check(hud.remainingFraction(1.5)==.5f&&hud.remainingFraction(3)==0,"rank one timer reaches exact zero");
    hud.update(3,42,true,false);hud.resetCooldowns();
    hud.activate(Power::overheat,2,ctx,3,mana,loaded);
    check(hud.remainingSeconds(3)==5&&hud.remainingFraction(5.5)==.5f,"rank two uses five second denominator");
    hud.update(8,42,true,false);ctx.weaponClass=WeaponClass::dmr;
    hud.activate(Power::curtainCall,2,ctx,8,mana,loaded);
    check(hud.remainingShots()==4,"curtain HUD begins at four");
    for(int i=0;i<3;++i)hud.confirmedShot(42,8.1+i*.1);
    check(hud.remainingShots()==1&&hud.previewShot(42,8.5).finale,"red HUD phase matches actual finale shot");
    hud.confirmedShot(42,8.6);
    check(hud.remainingShots()==0&&hud.remainingFraction(8.6)==0,"fourth shot hides HUD");
    ctx.weaponClass=WeaponClass::sniper;hud.activate(Power::deadEye,2,ctx,9,mana,loaded);
    hud.chargeInput(true,true,9);int kept=loaded;float keptMana=mana;
    hud.resetCooldowns();
    check(hud.cooldown(Power::overheat,10)==0&&hud.cooldown(Power::curtainCall,10)==0&&hud.cooldown(Power::deadEye,10)==0,"developer reset clears all cooldowns");
    check(hud.kind()==Power::deadEye&&hud.chargeProgress(10)==.5f&&loaded==kept&&mana==keptMana,"reset preserves charging effect, ammunition and resources");
    check(hud.activate(Power::deadEye,2,ctx,10,mana,loaded)==PowerFailure::alreadyActive,"reset cannot stack active power");
    {   // (G21-F04): owner = (WEAP, modified instance). Another copy of the same WEAP is another gun.
        PowerController own;float m=500;int l=0;PowerContext a{42,WeaponClass::dmr,true,false,false,false,30,10,7};
        check(own.activate(Power::curtainCall,1,a,0,m,l)==PowerFailure::none&&own.cancellationState().instance==7,"activation records the instance");
        check(own.previewShot(42,7,.1).enhanced&&!own.previewShot(42,9,.1).enhanced&&!own.previewShot(42,.1).enhanced,"only the owner instance is enhanced");
        check(!own.confirmedShot(42,9,.2).enhanced&&own.remainingShots()==4,"another instance cannot consume the power");
        check(!own.update(.3,42,7,true,false),"same owner keeps the power");
        auto moved=own.update(.4,42,9,true,false);
        check(moved.weapon==42&&moved.instance==7&&moved.emptyMagazine&&own.kind()==Power::none,"switching to another instance ends it for the original owner");
        own.resetCooldowns();m=500;
        own.activate(Power::curtainCall,1,a,1,m,l);
        auto unmodified=own.update(1.1,42,0,true,false);
        check(unmodified.instance==7&&unmodified.emptyMagazine,"switching to the unmodified copy also ends it");
        PowerController legacy;m=500;PowerContext plain{42,WeaponClass::dmr,true,false,false,false,30,10};
        legacy.activate(Power::curtainCall,1,plain,0,m,l);
        check(legacy.previewShot(42,.1).enhanced&&!legacy.update(.2,42,true,false)&&legacy.update(.3,42,7,true,false).instance==0,"unmodified owner keeps the legacy behaviour");
    }
    for(auto cameras:{std::pair{9,0},std::pair{0,9}}){
        DeadEyeCharge view;
        view.input(true,true,0,cameras.first);
        check(!view.input(false,true,2.1,cameras.second)&&!view.active(),"camera switch cancels a charged release");
        view.input(true,true,3,cameras.second);
        check(view.input(false,true,5.1,cameras.second),"a fresh hold in the new camera still fires normally");
    }
    std::cout<<"PASS: "<<checks<<" power policy checks; not engine integration.\n";
}
