// (HazeTest 00:36, user: first save load after launch - draw / sheathe and fire do nothing, a second load of the
// same save works): on the first load the drawn gun's graph state was never restored (no draw replayed, all three settled-draw
// attackStop requests refused, R refused). (a) The recovery counts nothing while the loading / fader screen is up and 1 s after.
// (b) Once per load, when every attackStop of that load was refused and the gun still sits stale-attached, the gun is put away
// and drawn again through the engine (what the user did by loading again). Bounded; logs the graph variables.
struct LoadDrawResync{std::uint64_t session=0;unsigned rejected=0;int phase=0;float t=0,age=0;bool used=false;};   // phase 0 idle, 1 sheathing, 2 drawing
LoadDrawResync loadResync;
std::chrono::steady_clock::time_point loadFadeClosedAt{};
bool loadScreenSettling(){
    auto ui=RE::UI::GetSingleton();const auto now=std::chrono::steady_clock::now();
    if(ui&&(ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)||ui->IsMenuOpen(RE::FaderMenu::MENU_NAME))){loadFadeClosedAt=now;return true;}
    return loadFadeClosedAt.time_since_epoch().count()!=0&&now-loadFadeClosedAt<std::chrono::seconds(1);
}
void logGraphState(RE::PlayerCharacter* p,const char* what){
    std::int32_t right=-1,left=-1,st=-1;p->GetGraphVariableInt("iRightHandType",right);p->GetGraphVariableInt("iLeftHandType",left);p->GetGraphVariableInt("iState",st);
    SKSE::log::warn("Haze load draw resync: {} weapon={:08X} weaponState={} attack={} iRightHandType={} iLeftHandType={} iState={} t={:.2f}s",what,gunInputContext.weapon,
        static_cast<unsigned>(p->GetWeaponState()),static_cast<unsigned>(p->GetAttackState()),right,left,st,loadResync.t);
}
// true while the resync owns the draw (the settled-draw recovery waits)
bool advanceLoadResync(RE::PlayerCharacter* p,float dt){
    if(loadResync.phase==0)return false;
    loadResync.t+=std::max(0.f,dt);
    if(loadResync.phase==1){
        if(p->GetWeaponState()==RE::WEAPON_STATE::kSheathed){loadResync.phase=2;loadResync.t=0;p->DrawWeaponMagicHands(true);logGraphState(p,"put away, drawing again");}
        else if(loadResync.t>2.f){loadResync.phase=0;logGraphState(p,"put-away request did not take - stopped");}
        return loadResync.phase!=0;
    }
    if(fullyDrawn()){loadResync.phase=0;logGraphState(p,"drawn again");}
    else if(loadResync.t>3.f){loadResync.phase=0;logGraphState(p,"draw did not finish - stopped");}
    return loadResync.phase!=0;
}
void recoverDrawReady(RE::PlayerCharacter* p,float dt){
    if(loadResync.session!=fireSession){loadResync={};loadResync.session=fireSession;}
    loadResync.age+=std::max(0.f,dt);
    // 1.0 final review: count only the refusals of the current recovery cycle (a new draw resets attempts),
    // so scattered refusals over several draws in the first 180 s cannot trigger the put-away + draw.
    if(drawReadyRecovery.attempts==0)loadResync.rejected=0;
    if(loadScreenSettling()){drawReadyRecovery.pause();return;}   // (a)
    if(advanceLoadResync(p,dt)){drawReadyRecovery.pause();return;}   // (b)
    // The native Fire bridge does not run a normal attack until a shot is
    // requested. Finish a stale attack/block inherited at weapon draw without
    // waiting for the player to fire or dodge. Rejected input attempts only
    // pause this lease; successful owned shots/reloads retire it explicitly.
    // Require 0.5s of continuous idle exact-attached state across at least
    // three updates, then still verify any accepted graph stop on later updates.
    const bool idle=!ads.active&&!releasedAimCleanup.pending&&!held&&!trigger.down&&!nativePrimary.active()&&!nativePrimary.cleanup&&!offhandHeld&&!mag.pending&&!mag.reloading&&!reloadRequested&&!cycleResumeRequested&&!hazeSkill::requestedPower.load()&&!bashPending&&!bashReleasePending&&bashObserve<=0&&
        hazeSkill::powers.kind()==haze::marksmanship::Power::none;
    auto controls=RE::PlayerControls::GetSingleton();auto map=RE::ControlMap::GetSingleton();
    const bool nativeIdle=controls&&controls->attackBlockHandler&&!controls->attackBlockHandler->heldStateActive&&
        !controls->attackBlockHandler->triggerReleaseEvent;
    const bool safe=valid()&&!dodging()&&!p->IsStaggered()&&!p->IsInKillMove()&&!p->IsSprinting()&&
        p->GetLifeState()==RE::ACTOR_LIFE_STATE::kAlive&&p->GetKnockState()==RE::KNOCK_STATE_ENUM::kNormal&&
        p->GetSitSleepState()==RE::SIT_SLEEP_STATE::kNormal&&
        controls&&!controls->blockPlayerInput&&map&&map->IsMovementControlsEnabled()&&map->IsJumpingControlsEnabled()&&
        !combat::foreignCamera();
    const bool attached=p->GetAttackState()==RE::ATTACK_STATE_ENUM::kBowAttached&&!p->IsBlocking();
    if(drawReadyRecovery.verifyPersistent(dt,gunInputContext.epoch,idle&&safe&&nativeIdle,attached)){
        // attackStop acceptance is not proof of a completed transition. If the
        // exact stale attached state survives later updates with NO active
        // gesture, release only this attack-state field once for this draw.
        // The versioned ActorState accessor preserves all other actor bits.
        drawReadyRecovery.action();
        p->AsActorState()->actorState1.meleeAttackState=RE::ATTACK_STATE_ENUM::kNone;
        static std::uint64_t repaired=0;
        SKSE::log::warn("Haze settled-draw attached fallback weapon={:08X} epoch={} before=9 after={} total={}; other actor/control/graph fields unchanged",
            gunInputContext.weapon,gunInputContext.epoch,static_cast<unsigned>(p->GetAttackState()),++repaired);
        return;
    }
    // R01: a DRAWSETTLE draw still playing is not a stale attached state - no attackStop while its
    // completion is owed. After the marker / timeout the limited recovery below is unchanged.
    if(drawSettle.blocks()){drawReadyRecovery.pause();return;}
    // (b): every attackStop of this load refused, budget spent, still stale-attached and idle - one put-away + draw per load
    if(drawReadyRecovery.attempts>=ufg::DrawReadyRecovery::maxAttempts&&loadResync.rejected>=ufg::DrawReadyRecovery::maxAttempts&&
       !loadResync.used&&loadResync.age<180.f&&idle&&nativeIdle&&safe&&attached&&p->GetWeaponState()==RE::WEAPON_STATE::kDrawn){
        loadResync.used=true;loadResync.phase=1;loadResync.t=0;
        logGraphState(p,"settled-draw attackStop refused on every attempt after the load - putting the gun away");
        p->DrawWeaponMagicHands(false);
        return;
    }
    if(!drawReadyRecovery.advance(dt,idle&&nativeIdle,safe,attached))return;
    const auto state=p->GetAttackState();const bool blocking=p->IsBlocking();
    // Live .23.20 evidence: fully drawn, no inputs/control lock, stuck at
    // kBowAttached(9); reloading changes it to kNone(0) and restores running.
    // Do not reset an unrelated melee/bash attack or a legitimate block.
    if(state!=RE::ATTACK_STATE_ENUM::kBowAttached||blocking)return;
    const bool attackStopped=p->NotifyAnimationGraph("attackStop");
    if(attackStopped){drawReadyRecovery.verify(gunInputContext.epoch);loadResync.rejected=0;}
    else ++loadResync.rejected;   // (b)
    HAZE_DIAG_INFO("Haze settled-draw graph recovery weapon={:08X} previousAttack={} attackStop={} verifyPending={} attempt={}/{} idleWindow={}s minUpdates={}; controls unchanged",
        gunInputContext.weapon,static_cast<unsigned>(state),attackStopped,drawReadyRecovery.verification,
        drawReadyRecovery.attempts,ufg::DrawReadyRecovery::maxAttempts,
        ufg::DrawReadyRecovery::settleSeconds,ufg::DrawReadyRecovery::minStableUpdates);
}
// the vanilla crossbow graph ends a Release in IdleHeld
// (CrossBowLowered, ...Slow walk clips) and only a new press left it (crossbowAttackStart -> Aim -> IdleDrawn). 0.3 s after the
// owned Release the graph goes back to the drawn idle the gun had before the shot (BowDraw, else crossbowAttackStart).
void recoverOwnedShot(RE::PlayerCharacter* p,float dt){
    auto& r=ownedShotRecovery;if(r.age<0.f)return;
    r.age+=dt;
    if(!valid()||!gun||gun->GetFormID()!=r.weapon||ads.active||mag.reloading||mag.cycling||akimboWeapon()||heldShotgun()){r.age=-1.f;return;}
    if(r.age<.3f)return;
    // the Release leaves attack state 10 (bowDrawn, MOVT NPCBowDrawn) and BowDraw / crossbowAttackStart are
    // refused there (log). The released-aim lease ends it like an ADS exit: attackStop once the press is over, attack 0 verified.
    const bool armed=releasedAimCleanup.arm(gunInputContext,camera(),p->IsSneaking());r.age=-1.f;
    static unsigned logs=0;if(hazeDiagOn() &&logs++<24)SKSE::log::info("Owned shot motion: released-aim lease armed={} attack={}",armed,static_cast<unsigned>(p->GetAttackState()));
}
void finishReleasedAim(RE::PlayerCharacter* p,float dt){
    if(!releasedAimCleanup.pending)return;
    auto controls=RE::PlayerControls::GetSingleton();auto map=RE::ControlMap::GetSingleton();
    // r20: a held ADS (state or off-hand button) pauses the lease below; it no longer cancels it.
    const bool aiming=ads.active||offhandHeld;
    const bool idle=!nativePrimary.active()&&!nativePrimary.cleanup&&!bashPending&&!bashReleasePending&&bashObserve<=0&&
        !p->IsBlocking()&&p->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash&&!hazeSkill::requestedPower.load()&&
        hazeSkill::powers.kind()==haze::marksmanship::Power::none;
    const bool safe=valid()&&!p->IsStaggered()&&!p->IsInKillMove()&&!p->IsSprinting()&&
        p->GetLifeState()==RE::ACTOR_LIFE_STATE::kAlive&&p->GetKnockState()==RE::KNOCK_STATE_ENUM::kNormal&&p->GetSitSleepState()==RE::SIT_SLEEP_STATE::kNormal&&
        controls&&!controls->blockPlayerInput&&controls->attackBlockHandler&&!controls->attackBlockHandler->heldStateActive&&!controls->attackBlockHandler->triggerReleaseEvent&&
        map&&map->IsMovementControlsEnabled()&&map->IsJumpingControlsEnabled()&&
        !combat::foreignCamera();
    // The restored raw up is delivered to Haze by a queued main-thread task.
    // Old held/trigger.down may persist until that task runs; wait for it,
    // rather than discarding the lease. A real new down cancels it in routing.
    const bool ownedAction=held||trigger.down||mag.pending||mag.reloading||mag.cycling||mag.needsCycle||shellReload.active()||shellExit.active()||postShotWait>0||reloadRequested||cycleResumeRequested||trigger.tap||dodging()||
        (dmrPose.weapon==gunInputContext.weapon&&dmrPose.remaining>0);
    const auto state=static_cast<unsigned>(p->GetAttackState());
    const auto owner=releasedAimCleanup.weapon;const auto epoch=releasedAimCleanup.epoch;
    const bool shotgun=heldShotgun()!=nullptr;
    const auto result=releasedAimCleanup.advance(dt,gunInputContext,camera(),p->IsSneaking(),ownedAction,idle,safe,state,shotgun,aiming);
    using Result=ufg::ReleasedAimCleanup::Result;
    if(result==Result::stopGraph){
        const bool accepted=p->NotifyAnimationGraph("attackStop");
        HAZE_DIAG_INFO("Haze released-aim graph stop weapon={:08X} epoch={} before={} accepted={} attempt={}/{}; verification pending, controls unchanged",owner,epoch,state,accepted,releasedAimCleanup.attempts,ufg::ReleasedAimCleanup::maxAttempts);
    }else if(result==Result::completed){
        HAZE_DIAG_INFO("Haze released-aim graph verified weapon={:08X} epoch={} after={} attempts={}; no actor-state write",owner,epoch,state,releasedAimCleanup.attempts);
    }else if(result==Result::persistent){
        HAZE_DIAG_INFO("Haze released-aim graph still pending weapon={:08X} epoch={} after={} attempt={}/{}; bounded retry",owner,epoch,state,releasedAimCleanup.attempts,ufg::ReleasedAimCleanup::maxAttempts);
    }else if(result==Result::exhausted){
        SKSE::log::warn("Haze released-aim graph budget exhausted weapon={:08X} epoch={} after={} attempts={} age={:.3f}; no actor/control write",owner,epoch,state,releasedAimCleanup.attempts,releasedAimCleanup.age);
    }else if(result==Result::cancelled){
        // r22: a silent cancel hid why a shotgun kept its aim movement; record the reason (bounded).
        static unsigned cancelLogs=0;
        if(++cancelLogs<=24)HAZE_DIAG_INFO("Haze released-aim lease cancelled weapon={:08X} epoch={} attack={} shotgun={} aiming={} idle={} safe={} owned={} camera={} sneak={}",
            owner,epoch,state,shotgun,aiming,idle,safe,ownedAction,camera(),p->IsSneaking());
    }
}
REL::Relocation<void(*)(RE::PlayerCharacter*,float)> originalUpdate;
bool adsPitchWanted(){
    return hazeShotgunFacing::api&&ads.active&&camera()==9&&adsView.ready(9)&&adsEligible()&&
        !hazePose::keepsIdlePose(poseProfile());   // R2
}
struct AdsPitchAfterTick{
    RE::PlayerCharacter* player;
    ~AdsPitchAfterTick(){
        // Run after the Haze guards, including early returns after a cancel.
        if(!hazeAimSpine::onEngineThread()||!hazeAimSpine::ownedGraph)return;
        if(adsPitchWanted())hazeAimSpine::traceAfterUpdate(player);
        else hazeAimSpine::release(player);
    }
};
struct VisualRecoilAfterTick{
    RE::PlayerCharacter* player;
    bool engineThread;
    ~VisualRecoilAfterTick(){
        if(!engineThread||!hazeVisualRecoil::pulse.context.weapon)return;
        hazeVisualRecoil::Context context;
        RE::TESObjectWEAP* weapon=nullptr;
        bool twoHands=false;
        {
            std::scoped_lock guard(lock);
            if(visualRecoilAllowed()){
                context=visualRecoilContext();
                weapon=gun;
                twoHands=postureClass(activeIndex)!=2;   // R1,: the posture class
            }
        }
        // Scene writes only after the engine/gameplay work and outside the Haze lock.
        hazeVisualRecoil::apply(player,weapon,context,twoHands);
    }
};
// the spin phase to the part clips (bridge) and the pack GLOB.
void publishSpin(float up,float down){
    ++spinSerialOwn;
    hazePartMotionBridge::spinPhase.store(static_cast<int>(spin.phase));hazePartMotionBridge::spinTime.store(spin.t);
    hazePartMotionBridge::spinLength.store(hazeSpin::Spin::length(spin.phase,up,down));
    hazePartMotionBridge::spinSerial.store(spinSerialOwn,std::memory_order_release);
    if(spinGlobal)spinGlobal->value=static_cast<float>(spin.phase);
    if(hazeDiagOn()){static unsigned logs=0;if(logs++<64)SKSE::log::info("Spin-up: phase {} t={:.3f} (up {:.2f} s, down {:.2f} s)",static_cast<int>(spin.phase),spin.t,up,down);}
}
void clearSpin(){
    if(spinGlobal)spinGlobal->value=0;
    spinGlobal=nullptr;spin.reset();spinWeapon=0;spinGate=false;publishSpin(0,0);
}
// The held instance's spin-up seconds: a look / part `spinup set` first, else the SPINUP line.
float spinUpSeconds(const hazePack::Spinup& s){
    if(gun)if(const auto o=hazeModRuntime::activeFor(gun).spinup)return *o;
    return s.up;
}
void tickSpin(RE::PlayerCharacter* p,float dt){
    const auto* s=session&&gun?hazePacks::spinupOf(activeIndex):nullptr;
    const std::uint32_t weapon=s?gun->GetFormID():0;
    if(weapon!=spinWeapon){
        const bool was=spinWeapon!=0;if(was)clearSpin();
        spinWeapon=weapon;
        if(s&&s->globLocal)if(auto d=RE::TESDataHandler::GetSingleton()){spinGlobal=d->LookupForm<RE::TESGlobal>(s->globLocal,s->globPlugin);if(spinGlobal)spinGlobal->value=0;}
    }
    if(!s){spinGate=false;return;}
    const float up=spinUpSeconds(*s);spinGate=up>0;
    const bool want=held&&armed&&equipped()&&valid()&&fullyDrawn()&&!mag.reloading&&!mag.fault&&!mag.needsCycle&&mag.loaded>0&&
        !safeSelected()&&!shellExit.active()&&!p->IsSprinting()&&physicalPrimary.holding(gunInputContext);
    if(spin.tick(want,up,s->down,dt))publishSpin(up,s->down);
    else hazePartMotionBridge::spinTime.store(spin.t);
}
struct MinigunAudioAfterTick {
    RE::PlayerCharacter* player;
    ~MinigunAudioAfterTick(){
        if(!hazeVisualRecoil::onEngineThread())return;
        hazeMinigunAudio::Context owner{},receipt{};bool allowed=false,continuing=false;std::uint64_t shots=0;
        {
            std::scoped_lock guard(lock);
            shots=minigunConfirmedShots;
            receipt=minigunConfirmedOwner;
            allowed=ready&&session&&gun&&profileRow(activeIndex).id==0x1030&&!hazePacks::replacedSlot(activeIndex)&&valid();   // R2: not a replaced Minigun
            if(allowed){
                owner={fireSession,activeInstance,gun->GetFormID()};
                continuing=held&&!mag.reloading&&!mag.cycling&&!mag.fault&&(mag.loaded>0||mag.pending!=0);
            }
        }
        hazeMinigunAudio::update(player,owner,shots,allowed,continuing,receipt);
    }
};
bool engineUpdateDone=false;   // this update has called the engine's own one
void update(RE::PlayerCharacter* p,float dt) {
    const auto updateBegin=std::chrono::steady_clock::now();   // P6
    hazeAimLock::measureRendered(p);   // the last frame's rendered first-person sight (diagnostic, moving only)
    observePlayerMainThread(); // this engine hook, never DataLoaded, may establish the temporary fallback
    pumpSessionStartup();
    const MinigunAudioAfterTick minigunAudioAfter{p};
    const VisualRecoilAfterTick visualRecoilAfter{p,hazeVisualRecoil::onEngineThread()};
    if(visualRecoilAfter.engineThread&&hazeVisualRecoil::pulse.context.weapon)
        hazeVisualRecoil::restore();
    hazePerf::EquipFrameSample equipSample(dt);
    const AdsPitchAfterTick pitchAfter{p};
    hazeLocation::observeGameThread();
    requireMain("update");
    if(hazeDiagOn()){   // M6 (test, user 12-22: R during the OAR animation-queue bar after a load leaves draw / sheathe dead
        // for every weapon): every weapon-state change, and a state held in a transition over 2 s, with the graph variables
        static int lastState=-1;static float held=0,since=0;static unsigned logs=0;static std::uint64_t lastSession=0;
        if(lastSession!=fireSession){lastSession=fireSession;since=0;lastState=-1;}
        since+=std::max(0.f,dt);
        const int st=static_cast<int>(p->GetWeaponState());
        const bool transit=st==1||st==2||st==4||st==5;   // kWantToDraw, kDrawing, kWantToSheathe, kSheathing
        held=st==lastState?held+std::max(0.f,dt):0.f;
        const bool stuck=transit&&held>2.f&&std::fmod(held,2.f)<std::max(0.f,dt);
        if((st!=lastState||stuck)&&logs<160){++logs;
            std::int32_t right=-1,left=-1,is=-1;bool drawn=false,anim=false;p->GetGraphVariableInt("iRightHandType",right);p->GetGraphVariableInt("iLeftHandType",left);
            p->GetGraphVariableInt("iState",is);p->GetGraphVariableBool("IsEquipping",drawn);p->GetGraphVariableBool("bAnimationDriven",anim);
            auto w=p->GetEquippedObject(false);
            SKSE::log::info("Haze draw diag: weaponState {} -> {}{} held={:.1f}s sinceLoad={:.1f}s attack={} iRightHandType={} iLeftHandType={} iState={} IsEquipping={} right={:08X} hazeGun={:08X} menu={}",
                lastState,st,stuck?" (stuck)":"",held,since,static_cast<unsigned>(p->GetAttackState()),right,left,is,drawn,w?w->GetFormID():0,gun?gun->GetFormID():0,blockingMenuNow());}
        lastState=st;
    }
    if(offMainInputSkipped.load(std::memory_order_relaxed))reportOffMainInput();
    reportOffMainLive();   // (test builds)
    const MenuFrame menuFrame;   // blockingMenu() once per update
    hazePerf::frame.pre[0]=hazePerf::microsSince(updateBegin);   // P7
    hazeModUI::tickPendingWindow();   // the Y wheel mod cell -> mod window
    hazePerf::frame.pre[1]=hazePerf::microsSince(updateBegin);
    {static auto nextStatus=std::chrono::steady_clock::time_point{};const auto now=std::chrono::steady_clock::now();
     if(now>=nextStatus){nextStatus=now+std::chrono::milliseconds(500);std::scoped_lock guard(lock);refreshStatus();}}   // Status text for the VM
    hazePerf::frame.pre[2]=hazePerf::microsSince(updateBegin);
    {std::scoped_lock guard(lock);
        if(equipSample.id){
            equipSample.fromForm=equipSample.toForm=gun?gun->GetFormID():0;
            equipSample.fromOwner=equipSample.toOwner=activeInstance;
        }
        settleArmed();   // B1
        ++poseUpdateSerial; // Begins an update opportunity; fire checks only AFTER originalUpdate.
        if(ready&&session){observeGunInput();cancelNativePrimary();}
    }
    hazePerf::frame.pre[3]=hazePerf::microsSince(updateBegin);
    if(ready&&session)combat::enforcePlayer();
    hazePerf::frame.pre[4]=hazePerf::microsSince(updateBegin);
    const bool mainUpdate=hazeAimSpine::onEngineThread();
    bool pitchWanted=false;
    {
        std::scoped_lock guard(lock);
        const bool action=held||mag.pending||postShotWait>0||ads.active;
        hazeSkill::movement::fireReady.store(ready&&session&&equipped()&&valid()&&!blockingMenu()&&!paused()&&action&&
            !mag.reloading&&!mag.cycling&&(!mag.needsCycle||mag.cycleBlocked)&&!shellExit.active()&&!bashPending&&!dodging()&&!p->IsSprinting()&&   // a waiting cycle moves like a ready gun
            p->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash,std::memory_order_release);
        if(mainUpdate)pitchWanted=adsPitchWanted();
    }
    hazePerf::frame.pre[5]=hazePerf::microsSince(updateBegin);
    // The graph lock is acquired outside the Haze state lock.
    if(mainUpdate)hazeAimSpine::prepare(p,pitchWanted);
    hazePerf::frame.pre[6]=hazePerf::microsSince(updateBegin);
    auto equipAt=hazePerf::equipTraceNow(equipSample.id);
    hazePartMotionBridge::restoreLayers();   // body layers wrote after the aim lock - put back first
    hazeAimLock::restore();   // the animated local back before the engine writes this frame
    hazePerf::frame.pre[7]=hazePerf::microsSince(updateBegin);
    hazePerf::frame.preEngineUs=hazePerf::microsSince(updateBegin);   // P6
    {const auto engineBegin=std::chrono::steady_clock::now();engineUpdateDone=true;originalUpdate(p,dt);hazePerf::engineUs=hazePerf::microsSince(engineBegin);}
    equipSample.engineMs=hazePerf::equipTraceMs(equipAt);
    
    {std::scoped_lock guard(lock);syncAkimboAbility();}
    hazeAmmoDisplay::hide(p);
    if(mainUpdate){   // a foreign motion turning the Haze gun over - its rest pose back (player view, then NPCs)
        const RE::TESObjectWEAP* restGun=nullptr;bool own=true,hard=false;
        {std::scoped_lock guard(lock);
         restGun=ready&&session&&equipped()&&!akimboWeapon()?gun:nullptr;hard=ads.active;
         own=held||trigger.down||trigger.tap||mag.pending||mag.reloading||mag.cycling||postShotWait>0||!fullyDrawn()||shellExit.active()||bashPending||paused();}
        hazeWeaponRest::updatePlayer(p,restGun,camera()==0,own,hard,paused()?0.f:dt);
    }
    equipAt=hazePerf::equipTraceNow(equipSample.id);
    hazeWeaponVisuals::loadMs=hazeWeaponVisuals::finishMs=0;hazeWeaponVisuals::loads=0;   // equip trace split
    const auto visualBegin=std::chrono::steady_clock::now();
    hazeIEDVisuals::update(p,ready&&session);hazePerf::frame.iedUs=hazePerf::microsSince(visualBegin);
    hazeWeaponVisuals::update(p);hazeFavoriteLooks::update(p,ready&&session);hazePerf::frame.looksUs=hazePerf::microsSince(visualBegin);hazeAimLock::request(p,ready&&session&&!paused()&&ads.active&&(camera()==0||camera()==9)&&adsView.ready(camera())&&!mag.reloading&&!mag.cycling&&!packAimLockOff(camera())?camera():-1,gun,packSightAxis(),camera()==0&&!mcm::adsEyeRelief.load()?packSightShift():nullptr,
        camera()==0&&mcm::adsEyeRelief.load()?packSightRear():nullptr,packSightEyeDistance(),paused()?0.f:dt);   /* eye relief; 1P after the camera update */sightMeasureTick(p,paused()?0.f:dt);   /* mode on only */hazeAimDiag::update(p,paused()?0.f:dt,ready&&session&&!paused()&&ads.active&&(camera()==0||camera()==9)&&adsView.ready(camera())?camera():-1,gun,hazeAimSpine::ownedGraph?hazeAimSpine::written:0.f);hazePartMotionBridge::boltHeld=packBoltHeld();hazePartMotionBridge::lookMagazine1P.store(gun&&hazeModRuntime::activeFor(gun).fo4MagazineMotion);hazePartMotionBridge::lookMagazineOut.store(gun&&!mag.reloading&&magazineOut.out(magazineOwner(),magazineHand()));hazePartMotionBridge::update(p,paused()?0.f:dt);   /* P5d: after the look clones */hazePerf::frame.partUs=hazePerf::microsSince(visualBegin);
        std::vector<std::string> lookHideNames;
        {   /* (R): look hides (MODANCHOR hide) and the tracks magazine drop (MAGDROP). before
               BELT, so the copy keeps the rounds the magazine had (the out already set them to 0); the hides are applied after BELT */
            auto& hides=lookHideNames;std::uint64_t drops=0,dropSession=0;bool dropNow=false,dropFirst=false;int shotView=-1;
            const hazePack::Gun* pg=gun&&!akimboWeapon()?hazeRegistry::packModel(gun):nullptr;
            if(pg){
                std::scoped_lock guard(lock);
                const auto a=std::atomic_load(&hazeModRuntime::published);
                if(pg->ext&&a&&a->weapon==gun->GetFormID())hazePack::lookHides(*pg->ext,a->visual,hides);
                if(!pg->magDrops.empty()&&hazePartMotionBridge::ownsMagazine(gun)){
                    // the magazine the hand brings is the new one - shown from this reload's HazeMagVisualHand[N].
                    if(magazineOut.out(magazineOwner(),magazineHand())&&!(mag.reloading&&magDropHandGeneration==generation))for(const auto& d:pg->magDrops)if(!d.thrown||!mag.reloading)hides.push_back(d.node);   /* a MAGTHROW node is the clip's during the reload; culled after it (cancel) */
                    drops=magazineVisualSequence.drops;dropSession=fireSession;dropFirst=reloadCamera==0;
                    dropNow=ready&&session&&mag.reloading&&!mag.cycling&&hazeMagazineVisual::viewSupported(reloadCamera)&&camera()==reloadCamera&&!paused();
                    if(ready&&session&&!paused()&&!akimboWeapon())shotView=camera()==0?1:camera()==9?0:-1;   // SHOTDROP
                }else drops=magazineVisualSequence.drops;
            }else drops=magazineVisualSequence.drops;
            hazePartMotionBridge::dropTracksMagazine(p,gun,pg?&pg->magDrops:nullptr,dropFirst,drops,dropNow,dropSession,hazeCasing::settings);
            if(pg&&shotView>=0&&!pg->magDrops.empty())for(const auto& sd:pg->shotDrop[static_cast<std::size_t>(shotView)])   // each clip
                if(hazePartMotionBridge::clipPassed(static_cast<std::size_t>(shotView),sd.clip,sd.at)){
                    hazePartMotionBridge::spawnMagDrop(p,gun,pg->magDrops,shotView==1,dropSession,hazeCasing::settings,"SHOTDROP");break;}
            if(pg&&!pg->magDrops.empty())   // MAGTHROW, the shown view
                hazePartMotionBridge::throws(p,gun,pg->magDrops,ready&&session&&!paused()&&!akimboWeapon()?(camera()==0?1:camera()==9?0:-1):-1,paused()?0.f:dt,fireSession,hazeCasing::settings);
        }
        {   /* BELT - rounds left of the held pack gun, the rule on for its installed looks */
            const hazePack::Belt* belt=nullptr;bool beltOn=false;int left=0;std::string beltLook="-";
            if(gun&&!akimboWeapon())if(const auto* pg=hazeRegistry::packModel(gun);pg&&pg->belt){
                belt=&*pg->belt;const auto a=std::atomic_load(&hazeModRuntime::published);
                beltOn=hazePack::beltApplies(*belt,pg->ext?&*pg->ext:nullptr,a&&a->weapon==gun->GetFormID()?&a->looks:nullptr,beltLook);
                left=std::max(0,mag.loaded-(mag.chamber()>0&&mag.loaded>0&&!mag.needsCycle?1:0));
                // the new box is in the hand (this reload's HazeMagVisualHand) - its rounds, as complete() will load them.
                if(mag.reloading&&!mag.cycling&&magDropHandGeneration==generation){
                    const int extra=mag.chamber()>0&&mag.loaded>0&&!mag.needsCycle?1:0;
                    left=std::max(0,std::min(mag.capacity+extra,std::max(0,stock()))-extra);
                }
            }
            hazePartMotionBridge::updateBelt(p,gun,belt,beltOn,left,beltLook);
        }
        hazePartMotionBridge::updateHides(p,gun,lookHideNames);   // the look hides stay last, after BELT
        hazeLaserAim::update(p,gun,ready&&session&&gun&&fullyDrawn()&&!akimboWeapon(),paused());
        {   /* DRAWCYCLE - a draw that works the action does the owed cycle once fully drawn */
            bool& wasDrawn=drawCycleWasDrawn;const bool drawnNow=gun&&fullyDrawn();   // cleared by revert()
            if(drawnNow&&!wasDrawn&&!akimboWeapon()&&hazePacks::drawCycle(activeIndex,camera())&&mag.needsCycle&&mag.loaded>0&&
               !mag.reloading&&!mag.cycling&&!mag.pending&&!mag.fault){
                mag.needsCycle=mag.cycleBlocked=false;shellChargePending=false;mag.afterLoadOwed=false;adsCycleHold=false;hudStockDirty=true;
                if(pumpWeapon())shotgunPumps[activeIndex].restore(hazeShotgun::ActionType::Pump,false,shotgunContext());
                static unsigned logs=0;if(logs++<16)HAZE_DIAG_INFO("Draw cycle: {} drawn in {} - the owed action is done by the draw clip (loaded={})",profileRow(activeIndex).name,camera()==0?"1p":"3p",mag.loaded);
            }
            wasDrawn=drawnNow;
        } hazeAkimboFirstVisual::update(p,ready&&session,fireSession,akimboAbilityEquipRevision);
    {   // S2: the laser's red centre dot and the flashlight (drawn gun, no menu)
        const bool drawn=ready&&session&&!paused()&&!blockingMenu()&&equipped()&&!p->IsDead()&&p->IsWeaponDrawn();
        const auto a=std::atomic_load(&hazeModRuntime::published);
        const bool dot=drawn&&a&&gun&&a->laser&&a->weapon==gun->GetFormID();
        std::uint32_t rgb=0xFF2A2A;   // the shown laser's colour (MODANCHOR laser r,g,b)
        if(dot)if(const auto* e=hazeModRuntime::extOf(gun)){
            const auto c=hazePack::laserDotColour(*e,a->visual);
            auto byte=[](float x){return static_cast<std::uint32_t>(std::clamp(x,0.f,1.f)*255.f+.5f);};
            rgb=byte(c[0])<<16|byte(c[1])<<8|byte(c[2]);
        }
        hazeModUI::setDot(dot,rgb);
        hazeFlashlight::update(p,drawn);
        {   // bipod crouch_still effects - drawn, crouched, not moving, after 1 s still (was 0.2 s)
            using clock=std::chrono::steady_clock;static clock::time_point since{},lost{};static bool counting=false,releasing=false;
            const bool able=drawn&&a&&a->bracable;const bool cond=able&&p->IsSneaking()&&!p->IsMoving();const auto now=clock::now();bool want=hazeModRuntime::braced.load();
            if(cond){releasing=false;if(!counting){counting=true;since=now;}if(now-since>=std::chrono::milliseconds(1000))want=true;}
            else{counting=false;   // standing up / a step ends the effects after 0.2 s too; no gun / sheathed at once
             if(!able){want=false;releasing=false;}else if(want){if(!releasing){releasing=true;lost=now;}if(now-lost>=std::chrono::milliseconds(200)){want=false;releasing=false;}}}
            if(want!=hazeModRuntime::braced.load()){hazeModRuntime::braced.store(want);hazeModRuntime::refresh();
             // the perk notice path shows it (hazeSkill::update); without the marksmanship module one engine message
             if(want&&!hazeSkill::enabled())hazeModUI::notify(HZT(haze::marksmanship::procLabels[haze::marksmanship::bipodNotice].data()));}
            hazeSkill::bipodActive.store(want,std::memory_order_relaxed);
        }
    } // part-driven weapon model (player, main thread)
    // engine-thread test that does not depend on the TDM pitch build option (mainUpdate does).
    const bool visualUpdate=hazeVisualRecoil::onEngineThread();
    if(visualUpdate&&(magazineVisualSequence.out||hazeMagazineVisual::display.active()||magazineOut.any())){
        RE::TESObjectWEAP* visualWeapon=nullptr;
        std::uint64_t visualGeneration=0;
        hazeMagazineVisual::Request visualRequest{};
        {
            std::scoped_lock guard(lock);
            visualGeneration=generation;
            const bool sameReload=ready&&session&&mag.reloading&&!mag.cycling&&!startPending&&
                hazeMagazineVisual::viewSupported(reloadCamera)&&camera()==reloadCamera&&p->IsSneaking()==reloadSneak&&p->IsWeaponDrawn()&&
                hazeMagazineVisual::supported(gun)&&!(reloadCamera==0&&hazePartMotionBridge::lookMagazine1P.load())&&equipped()&&   /* 1P look clips own it */!paused();
            magazineOut.sync(magazineOwner(),ready&&session&&equipped()&&p->IsWeaponDrawn()&&!p->IsDead());
            if(magazineVisualSequence.detached(visualGeneration,sameReload)){
                visualWeapon=gun;
                visualRequest={reloadCamera==0,magazineVisualSequence.inHand(visualGeneration,sameReload),magazineVisualSequence.drops,
                    hazeCasing::settings.magazines,fireSession,magazineVisualSequence.handPose,
                    akimboWeapon()&&activeHand==hazeAkimbo::Hand::left};
            }else{
                magazineVisualSequence.out=magazineVisualSequence.hand=false;
                // Step 4: no magazine in the drawn gun outside a reload (or before this reload's "out"): keep it hidden.
                // The token differs from every reload generation and changes with the view and the hand.
                const int view=camera();const unsigned outHand=magazineOut.out(magazineOwner(),0)?0u:1u;
                if(magazineOut.out(magazineOwner(),outHand)&&hazeMagazineVisual::viewSupported(view)&&!paused()&&hazeMagazineVisual::supported(gun)&&
                   !(view==0&&hazePartMotionBridge::lookMagazine1P.load())){
                    visualWeapon=gun;
                    visualGeneration=(std::uint64_t{1}<<63)|(fireSession<<3)|(view==0?4u:0u)|outHand;
                    visualRequest={view==0,false,magazineVisualSequence.drops,false,fireSession,0,outHand==1&&akimboWeapon()};
                }
            }
        }
        hazeMagazineVisual::display.update(p,visualWeapon,visualGeneration,visualRequest);
    }
    hazePerf::frame.magazineUs=hazePerf::microsSince(visualBegin);
    hazeWeaponVisuals::updateAkimboLeft(p,hazeAkimboFirstVisual::model(),ready&&session,fireSession,akimboAbilityEquipRevision);
    {hazeSlide::State slides;const RE::TESForm* held=nullptr;std::uint64_t era=0;{std::scoped_lock guard(lock);slides=slideState();held=gun;era=fireSession;}hazeSlide::update(p,held,era,slides);}   // V5
    if(visualUpdate&&(hazeCasing::settings.enabled||hazeCasing::display.active())){
        std::array<hazeCasing::Request,hazeCasing::queueLimit> batch{};unsigned count=0;
        hazeCasing::Settings config;hazeCasing::Owner owner;
        bool running=false,stopped=true;
        {
            std::scoped_lock guard(lock);
            running=ready&&session;
            owner=running?casingOwner():hazeCasing::Owner{};config=hazeCasing::settings;
            hazeCasing::pending.sync(owner);
            count=hazeCasing::pending.count;hazeCasing::pending.count=0;
            // casings stop only while the game itself is paused (as the MCM text says). A
            // non-pausing state such as dialogue no longer freezes them in mid-air or drops that frame's
            // requests, and the 18-name menu scan is no longer run here every frame.
            stopped=paused();
            if(count)batch=hazeCasing::pending.requests;
        }
        hazeCasing::display.update(p,dt,running,stopped,owner,config,batch,count,hazeScopeHide::on);
    }
    hazePerf::frame.casingUs=hazePerf::microsSince(visualBegin);   //
    // dropped magazines. Nothing to do unless one is shown.
    if(visualUpdate&&hazeMagazineDrop::display.active()){
        bool running=false,stopped=true;std::uint64_t dropSession=0;hazeCasing::Settings config;
        {
            std::scoped_lock guard(lock);
            running=ready&&session;stopped=paused();dropSession=fireSession;config=hazeCasing::settings;
        }
        hazeMagazineDrop::display.update(p,dt,running,stopped,dropSession,config);
    }
    // NPC casings / magazines / part motion (MCM [NpcGun], default off); nothing runs while all are off and nothing shows
    if(visualUpdate)hazeNpcVisual::update(p,paused()?0.f:dt,paused());
    equipSample.visualMs=hazePerf::equipTraceMs(equipAt);hazePerf::frame.visualUs=hazePerf::microsSince(visualBegin);hazePerf::visualShare.add(hazePerf::frame.visualUs);
    equipSample.loadMs=hazeWeaponVisuals::loadMs;equipSample.loads=hazeWeaponVisuals::loads;equipSample.finishMs=hazeWeaponVisuals::finishMs;
    hazeGripCapture::update(p,dmrPoseGlobal?dmrPoseGlobal->value:0.f); // debug grip capture (off without HazeGripCapture.ini)
 auto begin=std::chrono::steady_clock::now();std::scoped_lock guard(lock);hazePerf::frame.lockWaitUs=hazePerf::microsSince(begin);   // P6
    equipSample.lockMs=equipSample.id?hazePerf::equipTraceMs(begin):0.0;
 {auto held=p->GetEquippedObject(false);auto gun=held?held->As<RE::TESObjectWEAP>():nullptr;const auto row=gun?hazeRegistry::profileOf(gun):std::nullopt;
  hazeSuppressor::update(row?gun:nullptr,row&&hazeModRuntime::activeFor(gun).silent,row&&hazeRegistry::defaults(variants[*row]).boltAudio,mag.pending!=0,row?hazeRegistry::packModel(gun):nullptr);}   /* pack fire / silent sounds */ // suppressor part; -06 bolt sound for bolt-audio rifles; -07 H5 per-shot
    if(akimboPreparation.active&&camera()!=akimboPreparation.owner.view){clearAkimboPreparation();akimboPresses.clear();}
    if(shotPosePreparation.weapon&&!shotPosePreparation.acceptsView(camera()))invalidatePrimaryInput();
    hazePerf::UpdateSample updateSample;
    hazePerf::flushOccasionally();
    const auto adsTimer=RE::BSTimer::GetSingleton();
    const float realDt=adsTimer?adsTimer->realTimeDelta:dt;
    hazeMerchant::tickRefresh(realDt);
    updateAds(realDt);publishAimPrediction(realDt);   // dt for the recoil-type view kick
    HudAfterTick hudAfter{dt,realDt};
    drainFireCompletion();
    // Poll snapshots only retire existing leases. Neither a snapshot nor a
    // reconnect can create a fresh primary or hold-ADS press.
    if(physicalPrimary.down&&ready&&session&&equipped()){
        const auto sample=hazeHardware::read(physicalPrimary.key);
        if(physicalPrimary.reconcile(true,!sample.release()&&hazeHardware::samePrimary(sample))){
            held=armed=false;trigger={};gunInputContext.invalidate();
            nativePrimary.cancel();cancelNativePrimary();
            static unsigned reports=0;
            if(reports++<24)HAZE_DIAG_INFO("Haze input hold retired device={} code={} snapshotKnown={} shots={} loaded={} pending={} ads={} attack={} offhandHold={} nativeCleanup={} nativeDelivered={} akimbo={}; no new shot synthesized",
                physicalPrimary.key>>32,static_cast<unsigned>(physicalPrimary.key),sample.known,mag.shots,mag.loaded,mag.pending,ads.active,static_cast<unsigned>(p->GetAttackState()),offhandHeld,nativePrimary.cleanup,nativePrimary.delivered,akimboWeapon());
        }
    }
    bool releasedAdsGesture=false;
    for(auto it=adsGestures.begin();it!=adsGestures.end();){
        const auto sample=hazeHardware::read(*it);
        if(sample.release()||!hazeHardware::sameAds(*it,sample)){it=adsGestures.erase(it);releasedAdsGesture=true;}
        else ++it;
    }
    if(releasedAdsGesture&&adsGestures.empty()){
        adsMix.release();
        ads.edge(false,adsMode(),false,0);
        if(adsMode()==hazeADS::Mode::hold)adsSprintEntry.clear();
        publishAds();
    }
    if(adsBashHeld){
        const auto sample=hazeHardware::read((std::uint64_t(bashDevice)<<32)|bashKey);
        if(sample.release()||!hazeHardware::sameBash(sample)){
            adsBashHeld=false;offhandHeld=false;
            if(!bashPending)dispatchBashInput(false);
        }
    }
    if(!held){mag.stopCadence();hazePerf::fireTiming.breakSeries();}
    auto eq=p->GetEquippedObject(false);auto weapon=eq?eq->As<RE::TESObjectWEAP>():nullptr;
    hazeSkill::movement::observeFiringMovement(dt,ready&&session&&weapon==gun&&valid()&&!blockingMenu()&&!paused()?gun:nullptr,held,mag.reloading,mag.shots);
    bool otherGun=weapon&&combat::firearms.contains(weapon)&&weapon!=gun&&p->IsWeaponDrawn()&&!p->IsDead();
    combat::updateRecoil(dt,camera(),ready&&session&&(valid()||otherGun)&&!blockingMenu()&&!mag.reloading);
    combat::updateRecovery(paused()?0.f:dt,ready&&session&&(valid()||otherGun)&&!blockingMenu()&&!mag.reloading);   // recoil recovery
    if(!ready||!session)return;
    hazeLocation::debug::tick(hazeLocation::state.load()==hazeLocation::State::active&&!paused()&&!blockingMenu());
    hazeSupply::tick();
    observeGunInput();
    const bool skillBlocked=paused()||blockingMenu();
    pumpMagazineRecovery(skillBlocked);
    auto skillTimer=RE::BSTimer::GetSingleton();
    hazeSkill::pumpRegistration(skillBlocked,skillTimer?skillTimer->realTimeDelta:dt);
    // Integration lock has been released; actor cleanup runs on the main thread.
    if(!skillBlocked)if(auto transition=hazeSkill::effectsTransition.exchange(-1);transition>=0){
        if(!transition){
            refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;
            if(hazeSkill::isolationApplied)SKSE::log::info("Marksmanship effects off until the skill is confirmed again (a save load re-checks it); the Archery separation of this session stays applied");
        }
        hazeSkill::recoverEffects(transition!=0);
    }
    hazeSkill::pumpMenu(skillBlocked);
    if(paused()||blockingMenu()) {
        // F2: no owed round stays while a menu is open; F2b: not under an open item list
        if(owedCount){auto ui=RE::UI::GetSingleton();
            const bool itemMenu=!ui||ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME)||ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME)||ui->IsMenuOpen(RE::BarterMenu::MENU_NAME)||
                ui->IsMenuOpen(RE::GiftMenu::MENU_NAME)||ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME);
            if(!itemMenu){std::scoped_lock owedGuard(lock);if(owedCount)flushOwedAmmo();}}
        
        if((dedicatedShotgunReload()&&mag.reloading)||shellExit.active())cancel("shotgun reload blocked by menu");
        mag.stopCadence();hazePerf::fireTiming.breakSeries();
        hazeSkill::interrupt();
        akimboPresses.clear();
        deferredPosture.cancel();invalidatePrimaryInput();drawReadyRecovery.pause();offhandHeld=false;
        if(bashReleasePending||adsBashHeld)dispatchBashInput(false);adsBashHeld=false;
        bashPending=bashReleasePending=false;bashObserve=0;return;
    }
    if(equipped()&&std::isfinite(dt)&&dt>0)hazePerf::frameIntervals.add(dt*1000.0);
    if(overheatAudioTestRequested){
        overheatAudioTestRequested=false;
        hazeSkill::audio::play(haze::marksmanship::Power::overheat,true);
        HAZE_DIAG_INFO("Wootest 15: Overheat audio-only test accepted={}",hazeSkill::audio::lastAccepted);
    }
    {   // the owed rounds of repaired shots - at most every 0.25 s, or 0.1 s after the last one
        std::scoped_lock owedGuard(lock);const auto now=std::chrono::steady_clock::now();
        if(owedCount&&(now-owedFirst>=std::chrono::milliseconds(250)||now-owedLast>=std::chrono::milliseconds(100)))flushOwedAmmo();
    }
    hazeMerchant::tickActors(dt);hazeNpc::tick(dt);hazeAmmoDisplay::sweepNpcs(dt);   // NPC ammo clone sweep (main thread)
    equipAt=hazePerf::equipTraceNow(equipSample.id);
    hazeCarry::update(p);
    equipSample.iedMs=hazePerf::equipTraceMs(equipAt);
    // A worker callback can finish during NPC/carry processing. Consume it here,
    // BEFORE weapon/overflow/refill/power-end handling, not just before Fire:
    // otherwise a power that empties the magazine could permit an extra shot.
    if(drainFireCompletion())++hazePerf::lateCompletions;
    // Casket's overflow belongs to this continuous equip session. Holstering
    // still counts as equipped; fists, other guns and melee weapons do not.
    if(!equipped()&&!mag.pending&&mag.loaded>mag.capacity){mag.unequip();magazineHome()=mag;hudStockDirty=true;}
    equipAt=hazePerf::equipTraceNow(equipSample.id);
    hazeModRuntime::updateSpeed(ads.active);
    equipSample.speedMs=hazePerf::equipTraceMs(equipAt);
    equipAt=hazePerf::equipTraceNow(equipSample.id);
    const bool synced=syncWeapon();
    equipSample.syncMs=hazePerf::equipTraceMs(equipAt);
    if(equipSample.id){
        equipSample.toForm=gun?gun->GetFormID():0;
        equipSample.toOwner=activeInstance;
    }
    equipAt=hazePerf::equipTraceNow(equipSample.id);
    if(synced)applyAutoAmmo();
    else if(!eq||eq->GetFormID()!=autoAmmoRequest)autoAmmoRequest=0;
    repairCaliberAmmo(dt);
    equipSample.ammoMs=hazePerf::equipTraceMs(equipAt);
    // r22 (shotgun still slow after ADS ends): a shotgun ADS shot is released while ADS is still held,
    // so discarding the lease here threw away the only cleanup of its released-aim state (1/8/10) before ADS ended.
    // Shotguns keep the lease; ReleasedAimCleanup::advance pauses it while aiming (r20) and settles it once ADS ends.
    if(ads.active){if(!heldShotgun())discardReleasedAim();drawReadyRecovery.pause();}
    recoverDrawReady(p,dt);
    finishReleasedAim(p,dt);
    recoverOwnedShot(p,dt);
    if(refillBonus){
        if(!equipped()||!haze::marksmanship::sameGunOwner(refillBonusWeapon,refillBonusInstance,gun->GetFormID(),activeInstance)){refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;}
        // Resolve the physical instance only when the receipt is ready to be
        // consumed, not every frame while an authorized Fire is still pending.
        else if(!mag.pending&&hazeModRuntime::idOf(hazeModRuntime::wornList(gun))!=refillBonusInstance){refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;}
        else if(!mag.pending&&magazineOut.out(magazineOwner(),magazineHand())){
            HAZE_DIAG_INFO("Endless refill skipped: no magazine in the gun (requested {})",refillBonus);
            refillBonus=0;refillBonusWeapon=0;refillBonusInstance=0;
        }
        else if(!mag.pending){
            const int before=mag.loaded,available=hazeAkimbo::available(stock(),akimboOtherLoaded()),requested=refillBonus;
            const bool added=bindWorkingAmmo()&&mag.refillUpToCapacity(available,requested);
            if(added)magazineHome()=mag;
            refillBonus=0;hudStockDirty=true;
            HAZE_DIAG_INFO("Endless refill weapon={:08X} before={} after={} requested={} stock={} capacity={}",gun->GetFormID(),before,mag.loaded,requested,available,mag.capacity);
            if(added)hazeSkill::notifyProc(51);
        }
    }
    hazeSkill::isolateArchery();
    bool sniperAim=false;
    if(hazeSkill::type(weapon)==haze::marksmanship::WeaponClass::sniper){
        sniperAim=haze::marksmanship::sniperAimEligible(mcm::adsEnabled?ads.active:(camera()==9?ads.active:held),p->IsWeaponDrawn(),
            mag.reloading||mag.pending||mag.needsCycle||bashPending||p->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash,
            p->IsDead()||p->IsSprinting()||p->IsSwimming()||dodging());
    }
    hazeSkill::update(dt,weapon,p->IsWeaponDrawn(),sniperAim,weapon==gun?activeInstance:0);
    hazeSkill::updateArcheryGraph(weapon);
    hazeSkill::effectTick(weapon,mag.reloading,mag.cycling,dodging()||(p->IsSneaking()&&p->IsSprinting()),held,mag.loaded,mag.capacity);
    hazeSkill::movement::update(weapon,mag.reloading,mag.cycling);
    if(hazeSkill::pendingEnd&&!mag.pending){
        auto ended=hazeSkill::pendingEnd;hazeSkill::pendingEnd={};
        // (G21-F04): clear only the owner's magazine. A modified instance keeps its own stored magazine;
        // the working magazine is cleared only while that same owner is held.
        if(ended.emptyMagazine&&ended.instance){
            if(auto owner=hazeModRuntime::find(ended.instance);owner&&owner->weapon==ended.weapon){
                owner->mag.loaded=0;owner->mag.needsCycle=owner->mag.cycleBlocked=false;
                if(ended.instance==activeInstance&&gun&&gun->GetFormID()==ended.weapon){mag.loaded=0;mag.needsCycle=mag.cycleBlocked=false;hudStockDirty=true;}
            }
        }else if(ended.emptyMagazine)for(std::size_t i=0;i<guns.size();++i)if(guns[i]&&guns[i]->GetFormID()==ended.weapon){
            ledger[i].loaded=0;ledger[i].needsCycle=ledger[i].cycleBlocked=false;
            if(i==activeIndex&&!activeInstance){mag.loaded=0;mag.needsCycle=mag.cycleBlocked=false;hudStockDirty=true;}
        }
    }
    // A Fire transaction briefly owns the magazine. Keep the request queued
    // until its receipt completes instead of rejecting a power during auto fire.
    if(int request=mag.pending?0:hazeSkill::requestedPower.exchange(0);request&&hazeSkill::enabled()){
        using namespace haze::marksmanship;
        auto cls=hazeSkill::type(weapon);
        Power kind=request==1?(cls==WeaponClass::assault?Power::overheat:cls==WeaponClass::dmr?Power::curtainCall:cls==WeaponClass::sniper?Power::deadEye:Power::none):static_cast<Power>(request-1);
        unsigned rank=hazeSkill::rank(kind==Power::overheat?49:kind==Power::curtainCall?131:160);
        float mana=p->GetActorValue(RE::ActorValue::kMagicka),before=mana;
        PowerContext ctx{weapon?weapon->GetFormID():0,cls,p->IsWeaponDrawn(),mag.reloading||mag.pending||!valid()||!bindWorkingAmmo(),mag.cycling,p->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash||bashPending,stock(),mag.capacity,weapon==gun?activeInstance:0u};
        auto failure=hazeSkill::powers.activate(kind,rank,ctx,hazeSkill::clock,mana,mag.loaded,kind==Power::deadEye&&(mcm::adsEnabled||camera()==9)?ads.active:held);
        hazeSkill::audio::play(kind,failure==PowerFailure::none);
        HAZE_DIAG_INFO("Power request={} kind={} rank={} result={} class={} weapon={:08X} drawn={} reload={} cycle={} bash={} stock={} manaBefore={:.1f} cooldown={:.2f}",request,static_cast<unsigned>(kind),rank,static_cast<unsigned>(failure),static_cast<unsigned>(cls),ctx.weapon,ctx.drawn,ctx.reloading,ctx.cycling,ctx.bashing,ctx.inventoryAmmo,before,hazeSkill::powers.cooldown(kind,hazeSkill::clock));
        if(failure==PowerFailure::none){
            p->RestoreActorValue(RE::ActorValue::kMagicka,mana-before);mag.needsCycle=mag.cycleBlocked=false;shotPosePreparation.clear();trigger.clear();hudStockDirty=true;
            magazineHome()=mag;
            hazeSkill::visualTail.clear();
            hazeSkill::notify(kind==Power::overheat?HZT("과열이 발동되었습니다."):kind==Power::curtainCall?HZT("커튼콜이 발동되었습니다."):HZT("데드 아이가 발동되었습니다."),171+static_cast<unsigned>(kind));
        }else{
            const char* reason=HZT("특수능력 발동 조건을 충족하지 않습니다.");
            switch(failure){
                case PowerFailure::invalidRank:reason=HZT("해당 특수능력 퍽이 필요합니다.");break;
                case PowerFailure::wrongWeapon:reason=HZT("특수능력에 맞는 총기를 장착해야 합니다.");break;
                case PowerFailure::notDrawn:reason=HZT("총기를 꺼낸 상태에서 사용하세요.");break;
                case PowerFailure::busy:reason=HZT("장전·볼트 조작·강타를 끝내고 탄약 장착을 확인하세요.");break;
                case PowerFailure::cooldown:reason=HZT("특수능력 재사용 대기시간이 남아 있습니다.");break;
                case PowerFailure::magicka:reason=HZT("특수능력에 매지카 150이 필요합니다.");break;
                case PowerFailure::ammunition:reason=HZT("특수능력에 필요한 탄약이 부족합니다.");break;
                case PowerFailure::alreadyActive:reason=HZT("특수능력이 이미 활성화되어 있습니다.");break;
                default:break;
            }
            hazeSkill::notify(reason);
        }
    }
    if(dodging()){
        drawReadyRecovery.action();
        hazeSkill::interrupt();
        interruptReload("TK dodge graph state");cycleResumeRequested=false;
        if(bashReleasePending||adsBashHeld)dispatchBashInput(false);adsBashHeld=false;
        bashPending=bashReleasePending=false;bashObserve=0;clearAkimboPreparation();akimboPresses.clear();shotPosePreparation.clear();trigger.clear();held=false;return;
    }
    if(bashObserve>0){
        bashObserve=std::max(0.0,bashObserve-std::clamp(static_cast<double>(dt),0.0,.1));
        if(p->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash&&!bashStateObserved){
            bashStateObserved=true;HAZE_DIAG_INFO("Reload interrupt: native bash state observed");
        }
        if(bashObserve<=0&&!bashStateObserved)SKSE::log::warn("Reload interrupt: no native bash state observed; inspect animation/action compatibility");
    }
    if(bashPending){
        bashWait+=std::clamp(static_cast<double>(dt),0.0,.1);
        if(!valid()||bashEpoch!=generation){
            if(bashReleasePending||adsBashHeld)dispatchBashInput(false);adsBashHeld=false;
            bashPending=bashReleasePending=false;return;
        }
        {
            if(!bashReleasePending){
                // No timer-based blind click while the reload graph is still active.
                if(!bashGraphReady&&p->GetAttackState()!=RE::ATTACK_STATE_ENUM::kNone){
                    if(bashWait>=.35){
                        bashPending=false;
                        SKSE::log::warn("Reload interrupt: graph did not become ready within 350ms attackState={}",static_cast<unsigned>(p->GetAttackState()));
                    }
                    return;
                }
                // originalUpdate / the Ready notification processed the reload exit.
                // Native handler owns attack data, stamina and the bash gesture.
                bool accepted=dispatchBashInput(true);
                if(accepted)drawReadyRecovery.action();
                bashReleasePending=accepted;bashPending=accepted;bashWait=0;
                bashObserve=.75;bashStateObserved=false;
                HAZE_DIAG_INFO("Reload interrupt native input down accepted={} loaded={} needsCycle={} attackState={} graphReady={}",accepted,mag.loaded,mag.needsCycle,static_cast<unsigned>(p->GetAttackState()),bashGraphReady);
            }else{
                bool accepted=dispatchBashInput(false);
                bashPending=bashReleasePending=false;postShotWait=.2;
                HAZE_DIAG_INFO("Reload interrupt native input release accepted={} attackState={}",accepted,static_cast<unsigned>(p->GetAttackState()));
            }
        }
        return;
    }
    if(p->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash){clearAkimboPreparation();akimboPresses.clear();interruptReload("native bash state");shotPosePreparation.clear();trigger.clear();held=false;return;}
    {   // F03: a melee attack state never belongs to a Haze gun (a crossbow). Stop it once on entry.
        static bool meleeFenced=false;static unsigned meleeReports=0;
        const auto attack=static_cast<unsigned>(p->GetAttackState());
        const bool foreign=ufg::foreignMeleeAttack(attack,heldShotgun()!=nullptr)&&equipped()&&fullyDrawn()&&!p->IsInKillMove()&&   // R01: shotgun aim residue kept
            !hazeSkill::requestedPower.load()&&hazeSkill::powers.kind()==haze::marksmanship::Power::none;
        if(foreign&&!meleeFenced){
            meleeFenced=true;
            auto controls=RE::PlayerControls::GetSingleton();
            const bool heldBits=controls&&controls->attackBlockHandler&&controls->attackBlockHandler->heldStateActive;
            const bool stopped=p->NotifyAnimationGraph("attackStop");
            if(meleeReports++<400)SKSE::log::warn("Haze gun melee attack fence weapon={:08X} attack={} attackStop={} heldBits={} nativeDown={} nativeDelivered={} physicalDown={} ads={} camera={} sneak={} loaded={} graphBound={} graph=[{}]; controls unchanged",
                gun?gun->GetFormID():0,attack,stopped,heldBits,nativePrimary.down,nativePrimary.delivered,physicalPrimary.down,ads.active,camera(),p->IsSneaking(),mag.loaded,graphBound,hazeTestDiag?hazeGraphTrail::dump():std::string("-"));   // the trail in test builds only
        }else if(!foreign)meleeFenced=false;
    }
    applyDeferredPosture();
    updateAmmoMaterial(p->GetCurrentAmmo());
    const double actionDt=std::clamp(static_cast<double>(dt),0.0,0.25);
    if(akimboWeapon()){
        otherMagazine().advance(actionDt);akimboPresses.advance(actionDt);
        akimboPlayback.advance(actionDt);
        if(!akimboPreparation.active&&!akimboBurst.active&&!mag.reloading)publishAkimboMask(akimboPlayback.mask());
        if(!mag.pending){
            int right=loadedRight(),left=loadedLeft();hazeAkimbo::clampReservations(right,left,stock());
            mag.loaded=activeHand==hazeAkimbo::Hand::right?right:left;
            otherMagazine().loaded=activeHand==hazeAkimbo::Hand::right?left:right;
        }
    }
    mag.advance(actionDt);
    if((mag.reloading||shellExit.active()||akimboReloadChain)&&ufg::interruptsReload({
        p->IsInMidair(),p->IsInJumpState(),p->IsSwimming(),p->IsOnMount(),
        p->IsInRagdollState(),p->IsInKillMove(),p->GetSitSleepState()!=RE::SIT_SLEEP_STATE::kNormal,p->IsSprinting()})){
        mag.cycleBlocked=mag.needsCycle;cancel("reload actor motion interrupted");hudStockDirty=true;return;
    }
    trigger.advance(dt);
    if(!trigger.tap)shotPosePreparation.clear(); // Expired/rejected taps cannot approve a later gesture.
    dryFire.advance(dt);
    postShotWait=std::max(0.0,postShotWait-std::clamp(static_cast<double>(dt),0.0,0.25));
    if(boltWaitArmed){   // no state-exit notification in time - the upper bound released it
        boltWaitElapsed+=std::clamp(static_cast<double>(dt),0.0,0.25);
        if(!mag.needsCycle||mag.reloading)boltWaitArmed=false;
        else if(postShotWait<=0){if(hazeDiagOn())SKSE::log::info("{} is worked after {:.2f} s (timeout {:.2f}) graph [{}]",boltWaitKind,boltWaitElapsed,boltAfterReloadWait,hazeGraphTrail::dump(.8));boltWaitArmed=false;}
    }
    if(akimboSlideIn>=0){akimboSlideIn-=std::clamp(static_cast<double>(dt),0.0,0.25);if(akimboSlideIn<0){playActionSound(slideSound);akimboSlideClosed=true;}}   // 5g
    tickSpin(p,static_cast<float>(actionDt));   // before the early returns (unequip / invalid spin down)
    if(mag.pending&&mag.shotAge>3&&!mag.fault){fail("pending Fire exceeded 3 seconds; no retry");return;}
    if(!equipped()) {clearAkimboPreparation();akimboPresses.clear();shotPosePreparation.clear();trigger.clear();held=false;if(mag.reloading||mag.pending||shellExit.active())cancel("unequipped");armed=false;return;}
    if(!graphBound){p->RemoveAnimationGraphEventSink(&events);graphBound=p->AddAnimationGraphEventSink(&events);}
    if(!valid()) {clearAkimboPreparation();akimboPresses.clear();mag.stopCadence();hazePerf::fireTiming.breakSeries();shotPosePreparation.clear();trigger.clear();held=false;if(mag.reloading||shellExit.active())cancel("actor state changed");armed=false;return;}
    // A reload press during cycling changes the requested action immediately.
    // First leave the graph's ReloadState; re-entering it in the same update
    // can retain the outgoing pump clip and never emit shell insertion proof.
    if(reloadRequested&&mag.reloading&&mag.cycling&&pumpWeapon()&&shellWeapon()){
        reloadRequested=false;
        if(hazeShotgun::canFeedAfterPump(heldShotgun(),
            mag.reloading,mag.cycling,mag.pending!=0,mag.fault,mag.loaded,mag.capacity,stock())){
            cancel("pump interrupted for shell insertion");
            mag.needsCycle=true;mag.cycleBlocked=false;
            shotgunPumps[activeIndex].restore(hazeShotgun::ActionType::Pump,true,shotgunContext());
            shellAfterPump=true;shellExit.begin(shotgunContext());hudStockDirty=true;
            HAZE_DIAG_INFO("Pump -> shell requested loaded={} capacity={}; pump obligation retained",mag.loaded,mag.capacity);
        } // Full/no spare ammo: let the existing pump finish normally.
    }
    if(shellExit.active()){
        if(!validAmmo()||camera()!=reloadCamera||p->IsSneaking()!=reloadSneak||!shellExit.matches(shotgunContext())){
            cancel("shell exit context changed");return;
        }
        if(!shellExit.advance(shotgunContext(),dt))return;
        shellExit.clear();
        const bool feedNext=shellAfterPump;shellAfterPump=false;
        cycleResumeRequested=!feedNext&&mag.needsCycle;
        if(feedNext)reloadRequested=true;
        HAZE_DIAG_INFO("Shotgun graph blend settled loaded={} needsPump={} feedNext={}",mag.loaded,mag.needsCycle,feedNext);
    }
    // Consume the ADS user-exit serial every tick, so an exit seen while another
    // branch owns the magazine can never release a later Dead Eye charge.
    const bool userAdsExit=ads.userExits!=deadEyeAdsExits;deadEyeAdsExits=ads.userExits;
    if(akimboWeapon()&&akimboReloadNext&&!mag.pending&&!mag.reloading){
        akimboReloadNext=false;
        if(selectAkimboHand(hazeAkimbo::Hand::left)){startReload();if(!mag.reloading)akimboReloadChain=false;}
    }
    if(mag.reloading) {
        if((camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)||!validAmmo())cancel("reload context changed");
        else if(const auto recovery=reloadRecovery.evaluate(true,startPending,mag.elapsed,
                    dedicatedShotgunReload()?mag.cycling&&pumpEndPending:mag.attached&&mag.ended);
                recovery!=ufg::ReloadRecovery::Result::keep){
            const auto reason=recovery==ufg::ReloadRecovery::Result::graphExitedWithoutProof?
                "reload graph exited without completion proof":"reload proof deadline exceeded";
            SKSE::log::warn("Reload recovery cancel reason={} elapsed={:.3f} deadline={:.3f} attach={} end={} cycling={} individual={}",
                reason,mag.elapsed,reloadRecovery.deadline(),mag.attached,mag.ended,mag.cycling,shellReload.active());
            mag.cycleBlocked=mag.needsCycle;cancel(reason);hudStockDirty=true;
        }
        else if(startPending&&mag.elapsed>=0.10) {
            startPending=false;mag.elapsed=0;
            bool accepted=p->NotifyAnimationGraph("reloadStart");
            HAZE_DIAG_INFO("reload dispatch accepted={} camera={} sneak={}",accepted,reloadCamera,reloadSneak);
            if(!accepted)cancel("reloadStart rejected");
        } else if(!dedicatedShotgunReload()&&needsSneakRetry(profileIndex(),startPending,reloadSneak,startRetried,mag.attached,mag.elapsed,reloadAttachAt)) {
            // F01: a rejected retry means the graph is still busy (normally the first reload). Keep that
            // reload and its proof; the deadline / graph-exit recovery above still cancels a stuck one. Rounds are unchanged.
            startRetried=true;bindGraph();const bool accepted=p->NotifyAnimationGraph("reloadStart");
            if(accepted){
                stopSound();soundPending=true;mag.elapsed=0;reloadRecovery.restart();bumpGeneration();
                if(akimboWeapon()&&hazeAkimbo::ordinaryView(reloadCamera)){mag.attached=mag.ended=false;akimboReloadProof.begin(akimboReloadContext(),activeHand,true);}
            }
            SKSE::log::warn("reload missing attachment: one retry accepted={} camera={} sneak={} elapsed={:.3f} attachAt={:.3f}{}",accepted,reloadCamera,reloadSneak,
                mag.elapsed,reloadAttachAt,accepted?"":"; graph busy, the first reload continues");
        } else if(mag.elapsed>(shellReload.active()?8+shellProgressAt:std::max(8.0,reloadRecovery.deadline()+.5))) {   // a shell reload = 8 s after the last shell
            // (M249 box 9.88 s): a magazine / cycle clip longer than 8 s gets its own length (the recovery deadline).
            SKSE::log::warn("reload timeout attach={} end={} elapsed={:.3f} minimum={:.3f} limit={:.3f} graphBound={}",mag.attached,mag.ended,mag.elapsed,mag.minimum,
                shellReload.active()?8+shellProgressAt:std::max(8.0,reloadRecovery.deadline()+.5),graphBound);
            cancel("reload completion missing; no rounds granted");
        } else if(!startPending) {if(soundPending&&mag.elapsed>=soundAt)playReloadSound();tryCompleteReload();}
    } else if(akimboWeapon()) {
        if(reloadRequested&&!mag.pending&&postShotWait<=0){clearAkimboPreparation();reloadRequested=false;startReload();}
        else if(akimboPreparation.active){
            const auto progress=akimboPreparation.advance(static_cast<double>(dt),akimboPreparationContext(),valid()&&validAmmo()&&!p->IsSprinting()&&!dodging()&&!bashPending&&!mag.pending&&!mag.fault);
            if(progress==hazeAkimbo::FirePreparation::Progress::acknowledged){
                const auto proof=akimboPreparation;
                akimboPreparation.clear(); // one real view-specific ready proof admits this bounded group
                akimboBurst.begin(proof.owner,proof.requested,proof.visual);pumpAkimboBurst();
            }else if(progress!=hazeAkimbo::FirePreparation::Progress::waiting){
                static unsigned preparationWarnings=0;
                if(progress==hazeAkimbo::FirePreparation::Progress::expired&&preparationWarnings++<12)
                    SKSE::log::warn("Akimbo preparation expired without real hand-ready annotation hand={} weapon={:08X}; no cartridge requested",static_cast<unsigned>(activeHand),gun?gun->GetFormID():0);
                clearAkimboPreparation();
            }else if(akimboPreparation.takeRetry()){
                // Retry only on an actual graph window/Ready notification.
                p->NotifyAnimationGraph("crossbowAttackStart");
            }
        }
        else if(akimboBurst.active)pumpAkimboBurst();
        else if(!mag.pending&&!akimboReloadChain&&!p->IsSprinting()&&!dodging()&&!bashPending){
            const auto& other=otherMagazine();
            const bool readyCurrent=!mag.fault&&mag.cooldown<=0;
            const bool readyOther=!other.fault&&other.cooldown<=0;
            auto mask=hazeAkimbo::takePresses(akimboPresses,activeHand==hazeAkimbo::Hand::right?readyCurrent:readyOther,
                activeHand==hazeAkimbo::Hand::left?readyCurrent:readyOther);
            // Empty hands click once but do not prevent the other live hand.
            for(unsigned i=0;i<2;++i)if(mask&(1u<<i)){
                const auto hand=static_cast<hazeAkimbo::Hand>(i);
                const int loaded=hand==activeHand?mag.loaded:otherMagazine().loaded;
                if(loaded<=0&&selectAkimboHand(hand)){playDryFire();mask&=~(1u<<i);}
            }
            if(mask&&safeSelected()){playSafetyClick();mask=0;}
            if(mask&&selectAkimboHand(hazeAkimbo::firstHand(mask)))beginAkimboPreparation(mask);
        }
    } else if(!mag.fault) {
        if(!held)armed=true;
        const bool automatic=automaticWeapon();
        if(reloadRequested&&(!held||!automatic)&&!mag.pending&&postShotWait<=0){reloadRequested=false;cycleResumeRequested=false;shotPosePreparation.clear();trigger.clear();startReload();}
        else if(!mag.pending&&mag.needsCycle&&validAmmo()) {if(adsCycleHold&&!ads.active)releaseAdsCycleHold("ADS ended");shotPosePreparation.clear();trigger.clear();if(postShotWait<=0&&(!mag.cycleBlocked||cycleResumeRequested)){bool manual=cycleResumeRequested;cycleResumeRequested=false;startReload(true,manual);}}
        else {
            bool deadEye=hazeSkill::enabled()&&hazeSkill::powers.kind()==haze::marksmanship::Power::deadEye;
            const bool physicalHold=held&&armed&&physicalPrimary.holding(gunInputContext);
            bool poseDeferred=false;
            if(!deadEye&&trigger.tap&&!mag.pending&&mag.cooldown<=0&&mag.loaded>0&&!safeSelected()&&hazePose::hipView(camera(),poseProfile())&&dmrPoseGlobal&&
                !packOwnIdle()){   // POSE ready (in its views) - no hip-shot pose wait
                const auto id=profileRow(activeIndex).id;const auto pose=poseProfile();   // follow-up 2
                const bool poseReady=ads.active||(dmrPose.weapon==id&&dmrPose.remaining>0);
                poseDeferred=shotPosePreparation.defer(id,pose,gunInputContext.epoch,poseUpdateSerial,poseReady,camera());
                if(poseDeferred)prepareShotPosture();
            }
            // Retain the bounded tap for one actor update only; do not consume
            // it here then synthesize a replacement shot or change RPM.
            // Dead Eye: third person charges by holding ADS for 2 s
            // and fires only on the player's own ADS exit; any automatic ADS
            // cancel (stamina, timeout, sprint, dodge, menu, camera, equip)
            // cancels the charge. Haze-enabled first person shares this ADS input;
            // the legacy primary hold remains only when Haze ADS is disabled.
            bool fire=false;
            if(deadEye){
                const auto hold=(mcm::adsEnabled||camera()==9)?haze::marksmanship::deadEyeAdsHold(ads.active,userAdsExit):haze::marksmanship::DeadEyeHold{physicalHold,false};
                if(hold.cancel)hazeSkill::cancelCharge();
                fire=hazeSkill::chargeInput(hold.pressed,!mag.pending&&validAmmo(),mcm::adsEnabled?9:camera());
            }else fire=trigger.wants(fireMode(),physicalHold,!mag.pending&&mag.cooldown<=0&&!poseDeferred&&
                (!spinGate||spin.ready()||mag.loaded<=0||safeSelected()));   // a SPINUP gun fires once spun up (empty / safe still click)
            if(fire&&!mag.pending&&mag.cooldown<=0) {
                if(safeSelected())playSafetyClick();   // no shot, ammo, recoil or reload
                else if(mag.loaded>0)requestShot();
                else playDryFire(); // Sound only: no projectile, ammo consumption, recoil or reload.
            }
        }
    }
    tickTotalUs+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();++tickCount;
}
// (1.0): the vtable entry. A C++ exception must not cross into the engine: it is logged (bounded), the engine update runs.
void updateHook(RE::PlayerCharacter* p,float dt) {
    const auto begin=std::chrono::steady_clock::now();engineUpdateDone=false;hazePerf::engineUs=0;hazePerf::frame={};
    if(hazeDiagOn()){playerUpdateRunning.store(true,std::memory_order_release);if(offMainInputActive.load(std::memory_order_acquire)>0)offMainInputOverlap.fetch_add(1,std::memory_order_relaxed);}   // S1
    const auto failed=[&](const char* what){
        static unsigned logs=0;if(logs++<8)SKSE::log::error("Haze update: exception stopped at the hook (engine update done={}): {}",engineUpdateDone,what);
        if(!engineUpdateDone){engineUpdateDone=true;originalUpdate(p,dt);}
    };
    try{update(p,dt);}catch(const std::exception& e){failed(e.what());}catch(...){failed("unknown");}
    if(hazeDiagOn())playerUpdateRunning.store(false,std::memory_order_release);   // S1
    const double ownUs=std::max(0.0,hazePerf::microsSince(begin)-hazePerf::engineUs);hazePerf::hookShare.add(ownUs);
    hazePerf::slowFrame(ownUs,hazeWeaponVisuals::loads,hazeWeaponVisuals::loadMs,hazeWeaponVisuals::finishMs);
}
