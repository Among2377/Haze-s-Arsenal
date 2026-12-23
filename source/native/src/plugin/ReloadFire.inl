void report() {
    auto now=std::chrono::steady_clock::now();
    if(lastReport!=std::chrono::steady_clock::time_point::min()&&now-lastReport<std::chrono::milliseconds(750))return;
    lastReport=now;
    SKSE::log::info("Combat: bulletQueryDenied={} consumeDenied={} SmoothCam={} recoilShots={} recoilSteps={} pendingDegrees={:.4f}",combat::deniedQueries.load(),combat::deniedConsumption.load(),combat::smooth!=nullptr,combat::recoilShots,combat::recoilSteps,combat::recoil.pending);
    SKSE::log::info("ADS movement: effective speed hook={} queries={}",hazeSkill::movement::adsInstalled,hazeSkill::movement::adsQueries.load());
    SKSE::log::info("ADS report: active={} weapon={:08X} mode={} idleSeconds={:.2f} timeout={} camera={} FOVowned={} yielded={} meleeKey={}",ads.active,ads.weapon,mcm::adsToggle?"toggle":"hold",ads.idle,mcm::adsTimeout,camera(),adsZoom.owned,adsZoom.yielded,mcm::meleeKey);
    hazeSkill::reportIntegration();hazeLocation::report();hazePerf::report();combat::report(camera());hazeCameraHold::report();ballistics::report();hazeAim::report();detectionDiagnostics::report(gun,ammo);
    auto s=stock(); auto text=std::format("Haze {}: {}/{} | stock {} | shots {} | fault {}",profileRow(activeIndex).name,mag.loaded,mag.capacity,s,mag.shots,mag.fault);
    if(!hud::available())notify(text);
    SKSE::log::info("{} | pending={} reload={} cycling={} needsCycle={} mode={} targetRPM={:.1f} lastFireMs={:.2f} avgTickUs={:.2f}",text,mag.pending,mag.reloading,mag.cycling,mag.needsCycle,static_cast<int>(profileRow(activeIndex).mode),60.0/shotInterval(profileRow(activeIndex),rpm),fireLatencyMs,tickCount?tickTotalUs/tickCount:0);
    SKSE::log::info("HUD ready={} shown={} cachedStock={}",hud::available(),hud::shown,hudStock);
}
// Validate the worn item when an action is about to change its reservations.
// Form equality alone cannot distinguish two copies of the same gun.
bool workingMagazineEquipped(){
    if(!equipped()||hazeModRuntime::idOf(hazeModRuntime::wornList(gun))!=activeInstance)return false;
    if(!activeInstance)return true;
    const auto owner=hazeModRuntime::find(activeInstance);
    return owner&&owner->weapon==gun->GetFormID()&&!owner->resetPending;
}
bool bindWorkingAmmo(){
    if(!workingMagazineEquipped()||!validAmmo()||(ammo!=normalAmmo&&ammo!=activeSilver))return false;
    if(!activeInstance)return true;
    auto owner=hazeModRuntime::find(activeInstance);
    const auto selected=ammo->GetFormID();
    if(owner->ammo==selected)return true;
    // A newly upgraded/modified owner may select its default standard ammo
    // without an equip event. Bind the verified form before granting rounds.
    if(owner->ammo||mag.loaded>0||akimboOtherLoaded()>0)return false;
    owner->ammo=selected;
    return true;
}
hazeCasing::Owner casingOwner(){return {fireSession,gun?gun->GetFormID():0,activeInstance};}
hazeMagazineVisual::OutOwner magazineOwner(){return {fireSession,gun?gun->GetFormID():0,activeInstance};}
unsigned magazineHand(){return akimboWeapon()&&activeHand==hazeAkimbo::Hand::left?1u:0u;}
hazeCasing::Timing casingTiming(){
    const auto& profile=profileRow(activeIndex);const auto sg=hazeGun::of(profile.id).shotgun;
    return hazeCasing::timing(pumpWeapon(),profile.mode==ufg::FireMode::bolt,ufg::revolver(profile.id),
        sg==hazeGun::Shotgun::sawed||sg==hazeGun::Shotgun::doubleBarrel);
}
void releaseCasings(bool cycling){
    if(pumpWeapon()&&!cycling)return; // Filling a tube does not eject its chamber.
    if(cycling&&reloadCharge&&!pumpWeapon())return;  // racking an empty chamber ejects nothing; a pump ejects its shell
    if(ufg::revolver(profileRow(activeIndex).id))return; // Dedicated early unload annotation only.
    if(hazeCasing::settings.enabled)hazeCasing::pending.release(casingOwner(),hazeCasing::model(effectiveAmmo(activeIndex)),casingTiming(),cycling);
}
void bindGraph();
void startReload(bool cycle=false,bool manualResume=false) {
    const auto restoreADS=cycle&&ads.active?ads.weapon:0;
    if(!valid()||!validAmmo()||shellExit.active()||dodging()||bashPending||player()->IsInMidair()||player()->IsInJumpState()||
       player()->IsInRagdollState()||player()->IsInKillMove()||player()->IsSprinting()||
       player()->GetSitSleepState()!=RE::SIT_SLEEP_STATE::kNormal||
       player()->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash||(held&&automaticWeapon()&&!cycle)) return;   // 5c: a click may rack
    if(!bindWorkingAmmo())return;
    {std::scoped_lock skillGuard(hazeSkill::mutex);hazeSkill::refreshRanks();}
    bindGraph();
    if(!graphBound){SKSE::log::warn("reload graph binding failed");return;}
    // step 5: an owed charging handle / bolt with rounds loaded - the reload key racks it.
    if(!cycle&&mag.needsCycle&&hazeChamber::reloadKeyRacks(chamberTraits(activeIndex),mag.loaded,mag.capacity)){
        cycle=true;manualResume=true;HAZE_DIAG_INFO("Reload key racks the owed action loaded={}/{}",mag.loaded,mag.capacity);
    }
    if(akimboWeapon()&&!cycle){
        if(!akimboReloadChain){
            const auto next=hazeAkimbo::nextReload(loadedRight(),loadedLeft(),mag.capacity,stock(),true,mag.chamber());
            if(!next||!selectAkimboHand(*next))return;
            // The chain becomes active only after startReload accepts.

        }
    }
    auto n=hazeAkimbo::available(stock(),akimboOtherLoaded());mag.loaded=std::min(mag.loaded,n);
    // Match the packaged 1st-person/3rd-person clip lengths. Never refill on time alone.
    int cam=camera();reloadSneak=player()->IsSneaking();
    const auto sg=heldShotgun();
    auto timing=cycle&&pumpWeapon()?ReloadTiming{.7,.1,.65}:
        cycle?cycleTiming(cam==0,reloadSneak,profileIndex()):reloadTiming(profileIndex(),cam==0,reloadSneak);
    if(const auto* pt=hazePacks::traitsOf(activeIndex);pt&&!(cycle&&pumpWeapon())){   // the pack's own postures
        const auto& o=cycle?(reloadSneak&&pt->cycleThirdSneak.length>0?pt->cycleThirdSneak:pt->cycleThird):(reloadSneak&&pt->reloadThirdSneak.length>0?pt->reloadThirdSneak:pt->reloadThird);
        if(o.length>0)timing={o.length,o.sound,o.attach};
        // first person = the pack's own reloadFirst / cycleFirst when it gives one (the clip lengths differ per view)
        if(cam==0)if(const auto* f=hazePacks::packTime(activeIndex,cycle?3:0))timing={f->length,f->sound,f->attach};
        // the PHASE afterload close = its own per-view time when the pack gives one (else the cycle time above)
        if(cycle&&mag.afterLoadOwed&&hazePacks::afterLoadPhase(activeIndex)){
            const hazeGun::Timing* a=cam==0?hazePacks::packTime(activeIndex,6):nullptr;
            if(cam!=0){if(reloadSneak)a=hazePacks::packTime(activeIndex,8);if(!a)a=hazePacks::packTime(activeIndex,7);}
            if(a){timing={a->length,a->sound,a->attach};HAZE_DIAG_INFO("Afterload close time: {:.3f} s {}",a->length,cam==0?"first person":"third person");}
        }
    }
    // step 5: tactical clip (round chambered) / charging-handle clip lengths, per view and posture.
    const auto local=chamberTraits(activeIndex);   // P3: the gun's chamber traits (pack: CHAMBER / CLIP)
    const bool chargeCycle=cycle&&hazeChamber::chargeAction(local);
    const auto kind=cycle||shellWeapon()?hazeChamber::Reload::normal:hazeChamber::kind(hazeChamber::split(local),mag.chamber(),mag.loaded,mag.needsCycle,hazeChamber::openSplit(local));
    const bool tacticalClip=hazeChamber::insertOnly(local,kind);
    double clipShortest=0;
    if(tacticalClip){const auto l=hazeChamber::tacticalLength(local,cam==0,reloadSneak);timing.length=l.longest;clipShortest=l.shortest;}
    else if(chargeCycle){const auto l=hazeChamber::chargeLength(local,cam==0,reloadSneak);timing={l.longest,.25,.05};clipShortest=l.shortest;}
    // R02: this owner's magazine is already out (a cancelled reload): the pack's insert-only clip, if it has one.
    // The out state is per session / weapon / instance / hand and cleared on holster, another gun or a seated magazine.
    const auto* insertPack=!cycle&&!shellWeapon()&&!akimboWeapon()?hazePacks::modelOf(activeIndex):nullptr;
    const int insertPhase=insertPack?hazePack::insertPhase(*insertPack,magazineOut.out(magazineOwner(),magazineHand()),kind==hazeChamber::Reload::tactical):0;
    if(insertPhase){const double l=hazePack::insertLength(*insertPack,insertPhase==6,cam==0,reloadSneak);timing.length=l;timing.attach=std::min(timing.attach,l);clipShortest=l;}
    // an installed look's first-person clip time (MODTIME), e.g. a dual magazine.
    // third person uses the look's <clip>Third time (sneaking: <clip>ThirdSneak first); none: the gun's own.
    if(gun&&!akimboWeapon())if(const auto* model=hazePacks::modelOf(activeIndex);model&&model->ext){
        const auto a=std::atomic_load(&hazeModRuntime::published);
        // (MODTIMEPAIR recheck): an unmodified held gun (no instance) = every position on its default.
        if(a&&(a->weapon==gun->GetFormID()||(!a->id&&a->held==gun->GetFormID()))){
            const auto& looks=a->weapon==gun->GetFormID()?a->looks:hazeModRuntime::noLooks;
            // the lever / bolt cycle of a shot (5); not the PHASE afterload close.
            // the pump stroke of a shot uses the same cycle times.
            const bool closeCycle=cycle&&mag.afterLoadOwed&&hazePacks::afterLoadPhase(activeIndex);
            const bool pumpStroke=cycle&&!chargeCycle&&!closeCycle&&pumpWeapon();
            const std::size_t k=insertPhase?(insertPhase==6?4:3):tacticalClip?1:chargeCycle?2:cycle?(closeCycle?6:5):shellWeapon()?6:0;
            std::size_t at=k;const std::array<double,3>* t=nullptr;
            if(k<6){
                if(cam==0)t=hazePack::lookTime(*model->ext,looks,at);
                else{if(reloadSneak){at=12+k;t=hazePack::lookTime(*model->ext,looks,at);}if(!t){at=6+k;t=hazePack::lookTime(*model->ext,looks,at);}}
            }
            if(t){
                timing={(*t)[0],(*t)[1],(*t)[2]};clipShortest=k&&!pumpStroke?(*t)[0]:0;   // a pump keeps length - 0.03
                HAZE_DIAG_INFO("Look clip time ({}): {:.3f} s {}",hazePack::lookTimeNames[at],(*t)[0],cam==0?"first person":"third person");
            }
        }
    }
    reloadAttachAt=retryAttachAt(timing.attach,timing.length);   // F01: no authored attach -> half the clip
    const bool leverShotgun=hazePacks::leverShotgun(activeIndex);   // the lever / bolt cycle path, not the pump
    double minimum=timing.length-(sg&&cycle&&!leverShotgun?.03:.12);
    if(clipShortest>0)minimum=clipShortest-.12;
    shellEndPending=pumpEndPending=shellInsertPending=false;
    if(sg&&cycle&&!chargeCycle&&!leverShotgun){
        if(!hazeShotgun::pumpAction(sg))return;
        // A pump still has to complete after firing its final loaded shell.
        if(mag.fault||mag.pending||mag.reloading||!mag.needsCycle)return;
        auto& pump=shotgunPumps[activeIndex];
        if(!pump.required())pump.restore(sg->action,true,shotgunContext());
        pumpClip=pump.begin(shotgunContext());if(!pumpClip.generation)return;
        mag.stopCadence();mag.cycleBlocked=false;mag.cycling=mag.reloading=true;
        mag.attached=mag.ended=false;mag.elapsed=0;mag.minimum=minimum;
    }else if(shellWeapon()&&!cycle){
        if(mag.fault||mag.pending||mag.reloading||!shellReload.start(shotgunContext(),hazeShotgun::ReloadType::ShellByShell,mag.loaded,mag.capacity,n))return;
        if(mag.loaded==0&&hazeShotgun::pumpAction(sg)){
            // An inserted shell in an empty tube is not chambered by cancellation.
            mag.needsCycle=true;mag.cycleBlocked=false;
            shotgunPumps[activeIndex].restore(sg->action,true,shotgunContext());
        }
        speedLoaderFill=mag.loaded==0&&ufg::revolver(profileRow(activeIndex).id)&&hazeModRuntime::activeFor(gun).speedLoader;
        shellLoadedAtStart=mag.loaded;   // (v14 A2)
        shellChargePending=mag.loaded==0&&(hazeChamber::chargeShotgun(chamberTraits(activeIndex))||hazePacks::tubeFeed(activeIndex));   // step 5; pack tube lever
        shellFeed.clear();shellClip=shellReload.beginInsertion(shotgunContext(),mag.loaded,mag.capacity,n);
        if(!shellClip.cycle){shellReload.cancel();return;}
        shellStarting=true;shellStartEndPending=false;shellHudCompleting=false;shellProgressAt=0;shellEndAt=shellCycle=0;
        mag.stopCadence();mag.cycling=false;mag.reloading=true;mag.attached=mag.ended=false;
        mag.elapsed=0;mag.minimum=0; // Continuous clip proof owns insertion timing.
    }else if(!(cycle?mag.startCycle(minimum):mag.startReload(n,minimum))){if(akimboWeapon())akimboReloadChain=false;return;}
    reloadRecovery.begin(timing.length,mag.minimum,shellReload.active());
    if(akimboWeapon()){akimboReloadChain=true;akimboPresses.clear();publishAkimboAction(true);}
    hazeSkill::movement::fireReady=false;
    drawReadyRecovery.action();
    hazePerf::fireTiming.breakSeries();
    hazeSkill::interrupt();
    hazeSkill::movement::update(gun,mag.reloading,mag.cycling);
    clearDmrPose();
    adsCycleReturn.weapon=restoreADS; // clearDmrPose cancels the old ADS lease first
    if(cycle)adsCycleHold=false;   // the held cycle has started (click or ADS end)
    publishAds();
    shotPosePreparation.clear();trigger.clear();
    stopSound();
    reloadKind=kind;reloadSeated=reloadCharged=false;seatCommitBefore=-1;reloadTacticalClip=tacticalClip;reloadCharge=chargeCycle;
    reloadChamberEmpty=!cycle&&mag.loaded<=0;akimboSlideIn=-1;akimboSlideClosed=false;   // 5g
    // PHASE afterload - the lever owed right after a tube shell load may use its own OAR phase value.
    // only the cycle itself takes the obligation; a shell load (cancelled before an insert or not) keeps it.
    const int afterLoad=cycle&&gun&&mag.afterLoadOwed?hazePacks::afterLoadPhase(activeIndex):0;if(cycle)mag.afterLoadOwed=false;
    if(cycle)afterLoadCycleActive=afterLoad&&gun?gun->GetFormID():0;   // a cancelled afterload close is retried as one
    if(afterLoad)HAZE_DIAG_INFO("Tube lever after the shell load: reload phase {}",afterLoad);
    // PHASE clipload - a tube reload with room and rounds for the clip starts in the pack's clip-load phase.
    int shellPhase=3;
    if(shellStarting&&(hazePacks::tubeFeed(activeIndex)||hazePacks::clipLoad(activeIndex).first)){   // a shell shotgun with PHASE clipload
        const auto [clipPhase,clipRounds]=hazePacks::clipLoad(activeIndex);
        shellPhase=hazePack::clipLoadStart(clipPhase,clipRounds,mag.capacity,mag.loaded,n);
        if(clipPhase)HAZE_DIAG_INFO("Tube reload start phase {} (clip load {} rounds: loaded={}/{} available={})",shellPhase,clipRounds,mag.loaded,mag.capacity,n);
    }
    bumpGeneration();reloadCamera=cam;armed=false;reloadGlobal->value=cycle?(afterLoad?static_cast<float>(afterLoad):2.f):shellStarting?static_cast<float>(shellPhase):insertPhase?static_cast<float>(insertPhase):tacticalClip?4:1;
    if(akimboWeapon()&&hazeAkimbo::ordinaryView(cam)&&!cycle)akimboReloadProof.begin(akimboReloadContext(),activeHand,true);
    else akimboReloadProof.clear();
    player()->NotifyAnimationGraph("attackStop");
    startPending=true;startRetried=false;
    if(cycle&&manualResume&&player()->GetAttackState()==RE::ATTACK_STATE_ENUM::kNone){
        startPending=false;
        bool accepted=player()->NotifyAnimationGraph("reloadStart");
        HAZE_DIAG_INFO("Interrupted bolt direct resume accepted={} camera={} sneak={}",accepted,cam,reloadSneak);
        if(!accepted){cancel("direct bolt reloadStart rejected");return;}
    }
    // Individual rounds have an insertion cue only after the feed proof commits.
    // Do not replay metallic magazine audio for each non-AA12 shotgun pump.
    // Manual magazine/bolt reloads and committed per-round cues stay separate.
    soundPending=hazeShotgunAudio::reloadCue(profileRow(activeIndex).id,shellStarting,cycle); soundAt=timing.sound;
    if(cycle&&boltSound&&hazeRegistry::defaults(profileRow(activeIndex)).boltAudio)soundAt=.15;
    if(cycle&&!chargeCycle&&pumpWeapon()&&!hazePacks::modelOf(activeIndex)&&hazeShotgunAudio::pumpCue(profileRow(activeIndex).id)){soundPending=true;soundAt=hazeShotgunAudio::pumpCueAt;}   // V8
    if(chargeCycle)soundPending=false;   // 5f: HazeChargeSound in the Charge clip plays the handle / slide
    // 5f: magazine reloads of guns with the magazine events sound per action (out / in / handle) instead of the common WAV.
    if(!cycle&&!shellStarting&&hazeMagazineVisual::supported(gun))soundPending=false;
    if(insertPhase){soundPending=false;HAZE_DIAG_INFO("Insert-only reload: magazine already out, phase {} kind={} loaded={}",insertPhase,kind==hazeChamber::Reload::tactical?"tactical":"empty",mag.loaded);}   // its CUE / action sounds
    if(kind!=hazeChamber::Reload::normal||chargeCycle)HAZE_DIAG_INFO("Reload split: {} tacticalClip={} charge={} loaded={}",
        kind==hazeChamber::Reload::tactical?"round chambered":kind==hazeChamber::Reload::empty?"empty":"-",tacticalClip,chargeCycle,mag.loaded);
    HAZE_DIAG_INFO("{} queued gun={} loaded={} stock={} camera={} sneak={} phase={} minimum={:.3f}",cycle?"bolt cycle":shellStarting?"shell reload start":"magazine reload",profileRow(activeIndex).name,mag.loaded,n,cam,reloadSneak,reloadGlobal->value,mag.minimum);
}
// These native functions are registered without tasklet execution. VM calls are
// serialized with main-thread updates, with one outstanding Weapon.Fire at most.
// the checks and the snapshot of the old AuthorizeShot, main thread only.
bool shotAllowed(){
    return ready&&valid()&&validAmmo()&&(!akimboWeapon()||hazeMuzzle::handMarker(player(),activeHand==hazeAkimbo::Hand::left))&&(!ads.active||adsView.ready(camera()))&&ballistics::featureReady(gun)&&shotgunPayloadSupported()&&!safeSelected()&&
       !(heldShotgun()&&
         !hazeShotgun::fireAllowed(shotgunContext(),shellReload,shotgunPumps[activeIndex]));
}
bool prepareAuthorization(std::uint32_t token){
    requireMain("prepareAuthorization");
    std::scoped_lock guard(lock);
    if(token!=mag.pending||mag.authorized) return false;
    if(!shotAllowed()) { mag.invalidateUnstarted(); return false; }
    hazePerf::authorizedAt=std::chrono::steady_clock::now();
    hazePerf::authorizeWait.add(std::chrono::duration<double,std::milli>(hazePerf::authorizedAt-shotStart).count());
    shotAmmo=ammo;stockBefore=inventoryCount(shotAmmo);normalBefore=shotAmmo==normalAmmo?stockBefore:inventoryCount(normalAmmo);silverBefore=shotAmmo==activeSilver?stockBefore:inventoryCount(activeSilver);mag.loaded=std::min(mag.loaded,hazeAkimbo::available(stockBefore,akimboOtherLoaded()));
    // Magazine::authorize's own preconditions, checked before the shot can be claimed and fired.
    if(mag.fault||mag.reloading||mag.loaded<=0)return false;
    // The non-tasklet authorization also closes the previous shell's mark
    // before a native or VM firing path can create the next projectile.
    hazeSkill::flushCounterMarks(false);
    ballistics::beginShot(token,gun->GetFormID(),shotAmmo->GetFormID());
    hazeSkill::audio::armShot(gun,token);
    // the transaction launch callbacks read; loadedAfter = after Magazine::authorize's --loaded.
    shotTx.publish({token,gun->GetFormID(),shotAmmo->GetFormID(),fireSession,ready&&session&&valid(),mag.loaded-1,false,akimboWeapon()&&activeHand==hazeAkimbo::Hand::left});
    return true;
}
bool commitAuthorization(std::uint32_t token){
    const bool accepted=mag.authorize(token);
    if(accepted)shotTx.markClaimed(token);   // native path: claimed at commit (the VM path already marked it)
    if(accepted&&profileRow(activeIndex).mode==ufg::FireMode::bolt&&mag.loaded>0)mag.needsCycle=true;
    return accepted;
}
// Native (synchronous, main thread) path: same order as the old AuthorizeShot.
bool authorizeNow(std::uint32_t token){return prepareAuthorization(token)&&commitAuthorization(token);}
// Papyrus UFGN_API.AuthorizeShot (VM thread): claim the armed token only. Never touches Plugin state.
// the bridge calls Weapon.Fire right after this returns, so the transaction is marked claimed here,
// before the launch callbacks can run; the magazine itself is committed by the main thread's settleArmed.
bool authorize(RE::StaticFunctionTag*, std::int32_t token) {
    hazeThreadProbe::sample(hazeThreadProbe::authorize);   // the VM thread (diagnostic)
    const auto t=static_cast<std::uint32_t>(token);
    if(!armedShot.claim(t))return false;
    shotTx.markClaimed(t);return true;
}
// Main thread: bring mag in line with the VM's claim. final=true (completion arrived): an unclaimed token is revoked.
void settleArmed(bool final){
    requireMain("settleArmed");
    std::uint32_t token=0;
    switch(armedShot.settle(mag.pending,mag.authorized,[]{return shotAllowed();},final,token)){
    case ufg::ShotHandshake::Settle::commit:commitAuthorization(token);break;
    case ufg::ShotHandshake::Settle::revoked:mag.invalidateUnstarted();break;
    default:break;   // idle, waiting, stale
    }
}
hazeVisualRecoil::Context visualRecoilContext(){
    return {gun?gun->GetFormID():0,activeInstance,fireSession,gunInputContext.epoch,
        equipSerial.load(std::memory_order_acquire)};
}
bool visualRecoilAllowed(){
    const auto p=player();
    return p&&ready&&session&&camera()==9&&!adsView.returnsToFirst()&&combat::recoilEnabled&&
        !mag.reloading&&!mag.cycling&&!bashPending&&!adsBashHeld&&valid()&&!dodging()&&
        !p->IsSprinting()&&!p->IsInKillMove()&&p->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash;
}
void finishChecked(std::int32_t token,bool allowRepair) {
    requireMain("finishChecked");
    std::scoped_lock guard(lock);
    shotTx.retire(static_cast<std::uint32_t>(token));   // the launch is over for this token
    if(static_cast<std::uint32_t>(token)!=mag.pending) return;
    hazeSkill::audio::finishShot(static_cast<std::uint32_t>(token));
    bool fired=mag.authorized;int after=inventoryCount(shotAmmo);
    if(fired&&heldShotgun()){
        const auto proof=ballistics::shotReceipt();
        if(!proof.confirmed(static_cast<std::uint32_t>(token)))
            SKSE::log::warn("Shotgun shell token={} expected={} tracked={} mismatch={} consumed={}; no replay/refund",token,proof.expected,proof.launches,proof.mismatch,stockBefore-after);
    }
    if(fired&&stockBefore-after!=1){
        auto proof=ballistics::shotReceipt();int otherDelta=shotAmmo==normalAmmo?silverBefore-inventoryCount(activeSilver):normalBefore-inventoryCount(normalAmmo);
        if(allowRepair&&session&&!mag.fault&&ufg::repairMissingConsumption(fired,shotAmmo==normalAmmo||shotAmmo==activeSilver,proof.confirmed(token),stockBefore-after,otherDelta,after)){
            // A proven projectile already exists. Repair only the missing consumption;
            // never retry Fire, consume twice, or guess when a different ammo changed.
            // owed and removed together (flushOwedAmmo); the stock reads already count it as gone
            if(owedAmmo&&owedAmmo!=shotAmmo)flushOwedAmmo();
            const auto now=std::chrono::steady_clock::now();if(!owedCount)owedFirst=now;
            owedAmmo=shotAmmo;++owedCount;owedLast=now;
            after=inventoryCount(shotAmmo);
            if(hazePerf::sample(hazePerf::repairs))HAZE_DIAG_INFO("Shot consumption repaired token={} delta={} (sampled; total={})",token,stockBefore-after,hazePerf::repairs.load());
        }
        if(hazePerf::verbose||stockBefore-after!=1||!proof.confirmed(token))HAZE_DIAG_INFO("Shot accounting ammo={:08X} token={} launches={} mismatch={} before={} after={} selectedDelta={} otherDelta={}",shotAmmo?shotAmmo->GetFormID():0,token,proof.launches,proof.mismatch,stockBefore,after,stockBefore-after,otherDelta);
    }
    hudStockDirty=true;
    mag.finish(static_cast<std::uint32_t>(token),stockBefore-after);
    fireLatencyMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-shotStart).count();
    if(fired)hazePerf::fireWait.add(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-hazePerf::authorizedAt).count());
    if(mag.fault) fail("shot ammunition delta was not one");
    else if(fired) {
        if(requestedAutomatic){
            if(ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token)))
                hazePerf::fireTiming.record(gun->GetFormID(),ballistics::shotLaunchTime(),requestedInterval*1000,
                    std::chrono::duration<double,std::milli>(hazePerf::authorizedAt-shotStart).count(),fireLatencyMs,
                    std::max(0.0,(ballistics::shotLaunchTime()-std::chrono::duration<double>(hazePerf::authorizedAt.time_since_epoch()).count())*1000),
                    std::max(0.0,(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()-ballistics::shotLaunchTime())*1000),requestedNative);
            else hazePerf::fireTiming.breakSeries();
        }
        ads.shot(gun?gun->GetFormID():0);
        {   // an AR / SMG press owned through [AutoPressOwned]
            // plays the attack release clip per proved shot, as the native press does (no launch, consumption or held bits).
            const unsigned pc=postureClass(activeIndex);const bool view=hazeADS::ordinaryView(camera());
            if((mcm::autoPressMotion.load()||hazePacks::shotMotion(activeIndex))&&ufg::pressPrimaryOwned(pc,view,mcm::adsEnabled,mcm::autoPressOwned.load())&&!ufg::pressPrimary(pc,view,mcm::adsEnabled)&&
               !akimboWeapon()&&!heldShotgun()&&!mag.reloading&&!mag.cycling&&ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token))&&
               [](){   // the first shot of a burst only - the crossbow graph leaves Release by itself (Aim, IdleDrawn)
                   // and refuses a Release while in it, so one per shot cycled Release / Aim / IdleDrawn every 0.64 s.
                   static std::chrono::steady_clock::time_point last{};const auto now=std::chrono::steady_clock::now();
                   const bool first=now-last>std::chrono::milliseconds(350);last=now;return first;}()){
                auto pl=player();bool played=pl->NotifyAnimationGraph("attackRelease");
                if(!played)played=pl->NotifyAnimationGraph("crossbowAttackStart");
                if(played)ownedShotRecovery={gun?gun->GetFormID():0u,0.f,0u};   // back to the drawn idle after it
                static unsigned motionLogs=0;if(hazeDiagOn() &&motionLogs++<16)SKSE::log::info("Owned shot motion: {} ads={} sneak={} camera={}",played?"release clip":"graph refused",ads.active,pl->IsSneaking(),camera());
            }
        }
        const auto& profile=profileRow(activeIndex);
        const auto p=player();
        if(profile.id==0x1030&&ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token))){
            ++minigunConfirmedShots;
            minigunConfirmedOwner={fireSession,activeInstance,gun?gun->GetFormID():0};
        }
        hazeVisualRecoil::leftShot=akimboWeapon()&&activeHand==hazeAkimbo::Hand::left;
        if(ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token)))hazeSlide::shot(gun,hazeVisualRecoil::leftShot);   // V5
        if(hazeCasing::settings.enabled){
            const bool confirmed=ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token));
            hazeCasing::pending.shot(casingOwner(),hazeCasing::model(effectiveAmmo(activeIndex)),casingTiming(),hazeVisualRecoil::leftShot,confirmed);
            static unsigned observations=0;
            if(observations++<8)HAZE_DIAG_INFO("Haze casing receipt: weapon={:08X} confirmed={} timing={} queued={} retained={}",
                gun?gun->GetFormID():0,confirmed,static_cast<unsigned>(casingTiming()),hazeCasing::pending.count,hazeCasing::pending.retained);
        }
        const float stanceScale=p&&hazeGun::machineGun(profile.id)?
            ufg::stanceRecoilScale(true,p->IsSneaking(),p->IsMoving()):1.f;
        // the pack's shot clips (part motion triggers hazeshot / .hip / .ads) start
        // once per proved cartridge of the held gun, here and only here (no graph release, no extra launch or consumption).
        // SHOTVISUAL|...|pack: the Haze mesh pulse below is left out only when a BODY layer clip of the pack really started in
        // this view (it drives at least one bone). Part clips alone (bolt / trigger) or a body layer that did
        // not bind keep the Haze pulse, so a failed body layer never silently removes the recoil (visual only: gameplay
        // recoil, spread, camera and perk paths stay either way).
        const bool proved=ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token));
        const auto packShot=proved&&valid()&&!mag.reloading&&!mag.cycling?hazePartMotionBridge::shot(gun,ads.active,!akimboWeapon()&&mag.loaded<=0):hazePartMotionBridge::ShotResult{};   // last round
        const auto* pg=proved?hazeRegistry::packModel(gun):nullptr;
        const auto* coreShot=proved&&camera()==0?hazeCoreView::of(gun):nullptr;
        const bool packVisual=((pg&&pg->packShotVisual)||(coreShot&&coreShot->shotLayer))&&packShot.body>0;
        if(pg&&pg->packShotVisual&&!packShot.body){
            static unsigned kept=0;if(kept++<8)HAZE_DIAG_INFO("Pack shot visual: no body layer started (camera={} reloading={} wanted={} parts={}) - Haze mesh pulse kept",
                camera(),mag.reloading,packShot.wanted,packShot.parts);}
        // One body-visual pulse per proved cartridge, independent of release HKX playback.
        if(hazeVisualRecoil::onEngineThread()&&visualRecoilAllowed()&&!packVisual&&
           ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token))){
            hazeVisualRecoil::pulse.shot(visualRecoilContext(),hazeVisualRecoil::now(),requestedAutomatic,
                requestedInterval,postureClass(activeIndex),ufg::revolver(profile.id),mcm::recoilScale.load(),stanceScale);   // the posture class
        }
        if(akimboWeapon()&&akimboBurst.active&&akimboBurst.matches(akimboPreparationContext())&&ballistics::shotReceipt().confirmed(static_cast<std::uint32_t>(token)))
            akimboBurst.confirm(activeHand);
        postShotWait=.2;
        const auto pose=poseProfile();   // follow-up 2: effective class / own action
        // diagnostic (the muzzle points down on a third-person sneaking, moving hip shot).
        if(camera()==9&&!ads.active&&player()->IsSneaking()){
            static unsigned sneakShotReports=0;
            if(hazeDiagOn() &&sneakShotReports++<64)SKSE::log::info("Haze sneak hip shot weapon={:08X} moving={} poseReady={} packOwnIdle={} hipPose={} pose2841={} attack={} automatic={}",
                gun?gun->GetFormID():0,player()->IsMoving(),hazePacks::readyIdle(activeIndex,camera()),packOwnIdle(),hazePose::hipPose(pose),
                dmrPoseGlobal?dmrPoseGlobal->value:-1.f,static_cast<unsigned>(player()->GetAttackState()),pose.automatic);
        }
        if(dmrPoseGlobal&&valid()&&hazePose::holdView(camera(),pose)&&!mag.reloading&&!bashPending&&!dodging()&&hazePose::supported(pose)&&
            !packOwnIdle()){   // POSE ready (in its views) - the pack gun keeps its own idle
            dmrPose.shot(profile.id,pose);dmrPoseGlobal->value=2.f;   // post-shot hold = ADS layer
        }
        // R01: a POSE-ready pack gun (in this view) keeps its idle but still turns to the camera after a proved
        // hip shot in third person (no ADS layer value is written).
        else if(proved&&valid()&&camera()==9&&!ads.active&&!mag.reloading&&!bashPending&&!dodging()&&packOwnIdle())
            packFacing.shot(gun?gun->GetFormID():0,activeInstance,fireSession,requestedAutomatic);
        // finishChecked runs on the game thread. Queue recoil here,
        // before a bolt cycle changes generation; aim writes remain in update.
        ++combat::queued;++combat::taskRuns;
        // Recoil of the held modified/upgraded instance, once per confirmed shot (F2).
        if(valid()&&!mag.reloading){
            const float perGunKick=ballistics::recoilFor(gun)*hazeSkill::recoil(gun)*hazeModRuntime::activeFor(gun).multiplier(hazeMods::Field::recoil);
            // the horizontal recoil (same parts / skill chain) and its tendency; the spread-direction kick is gone.
            // the parts' recoil_horizontal (the recoil tier factor stays on both).
            const float horizontal=ballistics::recoilHorizontalFor(gun)*hazeSkill::recoil(gun)*hazeModRuntime::activeFor(gun).horizontalRecoil();
            combat::confirmedShot(camera(),perGunKick,stanceScale,horizontal,ballistics::recoilBiasFor(gun));
        }
        else combat::rejectTask("actor-state-or-reload");
        if(pumpWeapon()){
            shotgunPumps[activeIndex].committedShot(hazeShotgun::ActionType::Pump,shotgunContext());
            mag.needsCycle=true;mag.cycleBlocked=false;
        }else if(profileRow(activeIndex).mode==ufg::FireMode::bolt&&mag.loaded>0)mag.needsCycle=true;
        // a shot fired while aiming does not cycle by itself - ADS end or a fresh click starts it.
        if(hazeChamber::holdCycleAfterAimedShot(mag.needsCycle,ads.active,cyclingWeapon(),autoCycleAfterShot.load())){
            mag.cycleBlocked=true;adsCycleHold=true;
            static unsigned holds=0;if(hazeDiagOn() &&holds++<16)SKSE::log::info("ADS shot: cycle held until ADS ends or a fresh click loaded={}",mag.loaded);
        }else if(hazeDiagOn() &&mag.needsCycle&&cyclingWeapon()){
            static unsigned autos=0;
            if(autos++<16)HAZE_DIAG_INFO("Shot: cycle starts by itself (ads={} auto={}) loaded={}",ads.active,autoCycleAfterShot.load(),mag.loaded);
        }
    }
}
// leaving ADS releases a cycle held by an ADS shot (only that block; other interruptions still need a click).
void releaseAdsCycleHold(const char* why){
    if(!adsCycleHold)return;
    adsCycleHold=false;
    if(mag.needsCycle&&mag.cycleBlocked){mag.cycleBlocked=false;if(hazeDiagOn())SKSE::log::info("ADS cycle hold released ({}) loaded={}",why,mag.loaded);}
}
bool drainFireCompletion(){
    // The VM callback only publishes a token. Actor/inventory work stays here.
    if(!ready||!session||!mag.pending)return false;
    auto token=fireCompletions.take(fireSession);
    if(!token||token!=mag.pending)return false;
    settleArmed(true);   // B1: claimed -> authorized; never claimed -> not fired
    finishChecked(token,true);return true;
}
void finish(RE::StaticFunctionTag*,std::int32_t token){
    // Compatibility entry for old PEX files (VM thread); completion is consumed on the game thread.
    SKSE::GetTaskInterface()->AddTask([token]{
        std::scoped_lock guard(lock);
        if(static_cast<std::uint32_t>(token)==mag.pending)fireCompletions.publish(fireSession,static_cast<std::uint32_t>(token));
    });
}
// a pack gun may turn Haze common sounds off (SOUND|...|common) when its own CUE lines play them.
bool packQuiet(unsigned bit){const auto* pg=gun?hazeRegistry::packModel(gun):nullptr;return pg&&(pg->commonOff&bit)!=0;}
// AIMLOCK|...|off - the pack aligns its own sights in this view (camera 0 first / 9 third person).
// the held BOLTHOLD gun's bolt is locked back (part motion hold clip). Not akimbo, not a core gun.
bool packBoltHeld(){
    const auto* pg=gun?hazeRegistry::packModel(gun):nullptr;
    if(!pg||!pg->boltHold||akimboWeapon()||!ready||!session)return false;
    if(pg->boltCocked)return hazeChamber::boltCocked(mag.loaded,mag.needsCycle,mag.reloading,mag.cycling,reloadKind==hazeChamber::Reload::empty,reloadCharged);
    return hazeChamber::boltHeld(mag.loaded,mag.needsCycle,mag.reloading,mag.cycling,reloadKind==hazeChamber::Reload::empty,reloadCharged);
}
// V5: the slides of a core pistol (each akimbo gun by its own rounds and its own reload).
hazeSlide::State slideState(){
    hazeSlide::State s{};if(!gun||!ready||!session)return s;
    const bool magazine=mag.reloading&&!mag.cycling;
    if(!akimboWeapon()){s.held[0]=hazeSlide::heldOpen(mag.loaded,mag.needsCycle,magazine,reloadKind==hazeChamber::Reload::empty||(reloadKind==hazeChamber::Reload::normal&&reloadChamberEmpty),reloadCharged||akimboSlideClosed)&&!(mag.cycling&&akimboSlideClosed);return s;}
    for(int h=0;h<2;++h){const bool own=magazine&&(activeHand==hazeAkimbo::Hand::left)==(h!=0);s.held[h]=hazeSlide::heldOpen(h?loadedLeft():loadedRight(),false,own,reloadChamberEmpty,akimboSlideClosed);}
    return s;
}
// R02: a pack gun's proved seat (HazeMagVisualIn) sets the real rounds now; the reload still owns firing.
void commitSeatedRounds(){
    if(seatCommitBefore>=0||!mag.reloading||mag.cycling||reloadKind==hazeChamber::Reload::normal||akimboWeapon())return;
    if(!gun||!hazeRegistry::packModel(gun))return;
    const auto r=hazeChamber::afterSeatedCancel(reloadKind,reloadCharged,mag.capacity,hazeAkimbo::available(stock(),akimboOtherLoaded()),mag.chamber());
    seatCommitBefore=mag.loaded;mag.loaded=r.loaded;hudStockDirty=true;
    static unsigned logs=0;
    if(hazeDiagOn() &&logs++<24)SKSE::log::info("Seat commit: loaded {} -> {} kind={} charged={} owedIfCancelled={} elapsed={:.3f}s view={}",seatCommitBefore,mag.loaded,
        reloadKind==hazeChamber::Reload::tactical?"tactical":"empty",reloadCharged,r.owed,mag.elapsed,camera());
}
// the held pack gun's sight line (an installed look's MODANCHOR sightline, else the gun's
// SIGHTLINE while no sight is installed), picked again only when the weapon or the published looks change (equip, look
// install / removal, another instance, load); nullptr = the aim lock keeps the barrel +Y.
// the held pack gun's sight (identity + pack line) and its calibrated line (SightCalibration.h), rebuilt with the
// published looks / weapon / calibration revision. axis: the calibrated line's unit direction (or the pack one; nothing
// = +Y); shift: the calibrated rear point minus the pack rear point (the parallel part), only when one is stored.
struct PackSightState{bool pack=false,core=false;std::string plugin,look;std::uint32_t local=0;bool hasLine=false;hazeSightCal::Line packLine{},gunLine{},line{};
    int eyeRef=0;float eyeDistance=0.f;   // SightChoice
    std::optional<float> eyeCal;          // the calibrated eye-to-sight distance of this gun x sight
    std::optional<std::array<float,3>> axis,shift;};
const PackSightState& packSight(){
    static decltype(std::atomic_load(&hazeModRuntime::published)) keep;static RE::FormID keyGun=0;static unsigned keyRevision=~0u;static PackSightState st;
    auto a=std::atomic_load(&hazeModRuntime::published);const RE::FormID id=gun?gun->GetFormID():0;
    const unsigned rev=hazeSightCal::store.revision;
    if(a!=keep||id!=keyGun||rev!=keyRevision){
        keep=a;keyGun=id;keyRevision=rev;st=PackSightState{};
        if(const auto* g=gun?hazeRegistry::packModel(gun):nullptr){
            const auto c=hazePack::sightChoice(*g,a&&a->weapon==id?hazePack::sightLooks(g->ext?&*g->ext:nullptr,a->visual,a->folded):hazeModRuntime::noLooks,a&&a->weapon==id&&a->altAim);   // folded sights   // G07-RAIL-01: the shown sight
            st.pack=true;st.plugin=g->plugin;st.local=g->local;st.look=c.look;st.hasLine=c.line.has_value();st.eyeRef=c.eyeRef;st.eyeDistance=c.eyeDistance;
            st.packLine=c.line?*c.line:hazeSightCal::barrel;
            st.gunLine=g->sightline?*g->sightline:hazeSightCal::barrel;   // the base delta's reference (the gun's own line)
            if(st.look.empty())st.packLine=st.gunLine;
            st.line=hazeSightCal::store.apply(st.plugin,st.local,st.look,st.packLine,st.gunLine);
            st.eyeCal=hazeSightCal::store.eye(st.plugin,st.local,st.look);
            const bool calibrated=!hazeSightCal::same(st.line,st.packLine);
            if(c.line||calibrated)st.axis=hazePack::unitLine(st.line);
            if(calibrated){std::array<float,3> d{st.line[0]-st.packLine[0],st.line[1]-st.packLine[1],st.line[2]-st.packLine[2]};
                if(d[0]!=0.f||d[1]!=0.f||d[2]!=0.f)st.shift=d;}
            static unsigned logs=0;
            if(hazeDiagOn() &&st.axis&&logs++<16)SKSE::log::info("Aim lock sight line: weapon={:08X} look={} calibrated={} axis=({:.4f}, {:.4f}, {:.4f})",id,st.look.empty()?"-":st.look,calibrated,(*st.axis)[0],(*st.axis)[1],(*st.axis)[2]);
        }
        else if(const auto* v=hazeCoreView::of(gun)){   // a core gun with its own first-person sight data
            if(const auto* s=hazeCoreView::choose(*v,hazeWeaponVisuals::installed(gun),a&&(a->weapon==id||a->probe==id)&&((a->folded>>hazePack::foldSight)&1u))){
                st.pack=st.core=true;st.plugin="Haze_Arsenal.esp";st.local=v->local;st.look=s->part;st.hasLine=true;st.eyeRef=s->part.empty()||s->part=="folded"?0:1;st.eyeDistance=s->eye;
                st.packLine=s->line;st.gunLine=hazeSightCal::barrel;for(const auto& b:v->sights)if(b.part.empty())st.gunLine=b.line;
                st.line=hazeSightCal::store.apply(st.plugin,st.local,st.look,st.packLine,st.gunLine);st.eyeCal=hazeSightCal::store.eye(st.plugin,st.local,st.look);
                st.axis=hazePack::unitLine(st.line);
                if(!hazeSightCal::same(st.line,st.packLine)){std::array<float,3> d{st.line[0]-st.packLine[0],st.line[1]-st.packLine[1],st.line[2]-st.packLine[2]};
                    if(d[0]!=0.f||d[1]!=0.f||d[2]!=0.f)st.shift=d;}
                static unsigned coreLogs=0;
                if(hazeDiagOn()&&coreLogs++<16)SKSE::log::info("Aim lock core sight: weapon={:08X} part={} eye={:.1f} line=({:.2f}, {:.2f}, {:.2f})-({:.2f}, {:.2f}, {:.2f})",id,s->part.empty()?"-":s->part,s->eye,
                    st.line[0],st.line[1],st.line[2],st.line[3],st.line[4],st.line[5]);
            }
        }
    }
    return st;
}
const std::array<float,3>* packSightAxis(){const auto& s=packSight();return s.axis&&!(s.core&&camera()!=0)/* third person keeps the barrel line of a core gun */?&*s.axis:nullptr;}
const std::array<float,3>* packSightShift(){const auto& s=packSight();return s.shift?&*s.shift:nullptr;}
// the eye relief distance of the sight in use - the look's own (MODANCHOR eyedistance), else the MCM one.
// a sight look (eyeRef front) uses the MCM sight distance, the gun's own line the base distance.
// a calibrated distance of this gun x sight comes first.
float packSightDefaultEye(){const auto& s=packSight();return s.eyeDistance>0.f?s.eyeDistance:!s.look.empty()?mcm::adsSightDistance.load():mcm::adsEyeDistance.load();}
float packSightEyeDistance(){const auto& s=packSight();return s.eyeCal?*s.eyeCal:packSightDefaultEye();}
// the rear point of the line in use (gun model frame) for the eye relief; only a pack gun with a real or calibrated line.
const std::array<float,3>* packSightRear(){
    static std::array<float,3> rear{};const auto& s=packSight();
    if(!s.pack||!(s.hasLine||!hazeSightCal::same(s.line,s.packLine)))return nullptr;
    const std::size_t o=s.eyeRef==1?3:0;   // a sight look: its front point (the lens)
    rear={s.line[o],s.line[o+1],s.line[o+2]};return &rear;
}
// one measurement per first-person ADS entry while the calibration mode is on (after this frame's aim lock / preview).
void sightMeasureTick(RE::PlayerCharacter* p,float dt){
    static float readyFor=0;static bool logged=false;static std::string what;static unsigned logs=0;
    const bool active=mcm::sightCalibration.load()&&mcm::sightCalibrationMode.load()&&p&&ready&&session&&!paused()&&equipped()&&camera()==0&&ads.active&&adsView.ready(0)&&!mag.reloading&&!mag.cycling;
    if(!active){readyFor=0;logged=false;return;}
    const auto& st=packSight();if(!st.pack)return;
    const std::string id=st.plugin+"|"+std::to_string(st.local)+"|"+st.look;
    if(id!=what){what=id;readyFor=0;logged=false;}
    readyFor+=dt;if(logged||readyFor<0.5f||logs>=200)return;
    auto weapon=hazeAimLock::weaponOf(p,gun,true);RE::NiPoint3 eye,f;if(!weapon||!hazeAimLock::cameraRay(eye,f))return;
    logged=true;++logs;
    RE::NiPoint3 right{f.y,-f.x,0.f};if(right.Unitize()<1e-4f)right={1.f,0.f,0.f};
    const RE::NiPoint3 up{right.y*f.z-right.z*f.y,right.z*f.x-right.x*f.z,right.x*f.y-right.y*f.x};
    const auto& w=weapon->world;const float s=w.scale>0?w.scale:1.f;
    std::array<float,6> suggest=st.line;std::string pts;
    for(int k=0;k<2;++k){
        const RE::NiPoint3 m{st.line[k*3],st.line[k*3+1],st.line[k*3+2]};
        const RE::NiPoint3 world=w.translate+(w.rotate*m)*s;const RE::NiPoint3 v=world-eye;
        const float along=v.Dot(f);const RE::NiPoint3 perp=v-f*along;
        const float r=perp.Dot(right),u=perp.Dot(up);
        // the same offset in the gun model frame (transpose of the world rotation, unscaled)
        const auto& R=w.rotate.entry;
        const RE::NiPoint3 pm{(R[0][0]*perp.x+R[1][0]*perp.y+R[2][0]*perp.z)/s,(R[0][1]*perp.x+R[1][1]*perp.y+R[2][1]*perp.z)/s,(R[0][2]*perp.x+R[1][2]*perp.y+R[2][2]*perp.z)/s};
        suggest[k*3]+=pm.x;suggest[k*3+1]+=pm.y;suggest[k*3+2]+=pm.z;
        char b[320];std::snprintf(b,sizeof b," %s: along=%.2f right=%.3f up=%.3f (%.3f / %.3f deg) model=(%.3f,%.3f,%.3f)",k?"front":"rear",along,r,u,
            along>0?std::atan2(r,along)*57.29578f:0.f,along>0?std::atan2(u,along)*57.29578f:0.f,pm.x,pm.y,pm.z);
        pts+=b;
    }
    float worldFov=0,firstFov=0;if(auto c=RE::PlayerCamera::GetSingleton()){worldFov=c->GetRuntimeData2().worldFOV;firstFov=c->GetRuntimeData2().firstPersonFOV;}
    HAZE_DIAG_INFO("Haze sight measure gun={}|{:X} look={} fov world={:.1f} 1st={:.1f} aimPredict={} calibrated={} line={}{} suggest={}",st.plugin,st.local,
        st.look.empty()?"-":st.look,worldFov,firstFov,hazeAimPredict::weapon.load()==(gun?gun->GetFormID():0u),!hazeSightCal::same(st.line,st.packLine),
        hazeSightCal::triple(st.line,0)+"|"+hazeSightCal::triple(st.line,3),pts,hazeSightCal::triple(suggest,0)+"|"+hazeSightCal::triple(suggest,3));
}
// the calibration mode. On: a pack gun in first person, no menu. Ends with the key, the option off,
// or when the gun / view no longer qualifies (sightCalibrationActive). Main thread, `lock` held by the caller.
bool sightCalibrationQualifies(){return ready&&session&&equipped()&&camera()==0&&packSight().pack;}
void setSightCalibrationMode(bool on,const char* why){
    if(mcm::sightCalibrationMode.exchange(on)==on)return;
    mcm::sightCalibrationTilt.store(false);
    char text[320];
    if(on)std::snprintf(text,sizeof text,"조준선 보정 모드 시작: 우클릭으로 정조준, 방향키 이동, Shift+방향키 또는 Tab 전환 뒤 방향키 기울기, Ctrl+위/아래 단위, Delete 되돌림, PgUp/PgDn 눈과 조준기 거리(Ctrl 0.1), End 거리 기본값. 같은 키로 끝");
    else std::snprintf(text,sizeof text,"조준선 보정 모드 끝%s",why);
    notify(text);
    SKSE::log::info("Haze sight calibration mode {} {}",on?"started":"ended",why);
}
// The mode key (any time the option is on) and Tab (in the mode). True = consumed. Dispatch filter (main thread).
bool sightCalibrationKey(RE::ButtonEvent* b){
    if(!mcm::sightCalibration.load()||!(hazePacks::present()||hazeCoreView::present())||b->GetDevice()!=RE::INPUT_DEVICE::kKeyboard)return false;   // no pack - the key is the game's
    const auto code=static_cast<int>(b->GetIDCode());const int key=mcm::sightCalibrationKey.load();
    const bool modeKey=key>0&&code==key,tab=code==0x0F;
    if(!modeKey&&!tab)return false;
    std::scoped_lock guard(lock);
    const bool on=mcm::sightCalibrationMode.load();
    if(blockingMenu())return false;
    if(!on){
        if(!modeKey||!b->IsDown())return false;
        if(!sightCalibrationQualifies()){notify("조준선 보정 모드: 조준선 값이 있는 총을 1인칭으로 들고 있을 때만 켤 수 있음");return true;}
        setSightCalibrationMode(true,"(key)");return true;
    }
    if(!b->IsDown())return true;   // held / released: consumed while the mode is on
    if(modeKey){setSightCalibrationMode(false,"");return true;}
    const bool tilt=!mcm::sightCalibrationTilt.load();mcm::sightCalibrationTilt.store(tilt);
    notify(tilt?"조준선 보정: 방향키 = 기울기 (앞쪽 점)":"조준선 보정: 방향키 = 평행 이동");
    return true;
}
// the calibration keys (keyboard only). only in the calibration mode; they act in first-person Haze ADS.
// Arrows move the sight picture (the line the other way), Shift or the Tab toggle tilts (front point only), Ctrl + Up / Down
// scales the step, Delete resets. Returns true when the key is consumed (PlayerControls then sees no action for it).
bool routeSightCalibration(RE::ButtonEvent* b){
    if(!mcm::sightCalibration.load()||!mcm::sightCalibrationMode.load()||b->GetDevice()!=RE::INPUT_DEVICE::kKeyboard)return false;
    const auto code=b->GetIDCode();
    const bool arrow=code==0xC8||code==0xD0||code==0xCB||code==0xCD,del=code==0xD3;
    const bool eyeKey=code==0xC9||code==0xD1,eyeReset=code==0xCF;   // PageUp / PageDown / End
    const bool modifier=code==0x1D||code==0x9D||code==0x2A||code==0x36;   // Ctrl / Shift (read by GetAsyncKeyState) stay out of the game
    if(!arrow&&!del&&!modifier&&!eyeKey&&!eyeReset)return false;
    if(blockingMenu())return false;
    if(!(ready&&session&&equipped()&&camera()==0&&ads.active&&adsView.ready(0)))return true;   // the mode keeps them out of the game
    const auto& st=packSight();if(!st.pack)return true;
    if(modifier)return true;       // no Sneak / Run toggles while calibrating
    if(!b->IsDown())return true;   // held / released arrows stay consumed while calibrating
    static float step=hazeSightCal::defaultStep;
    // Shift / Ctrl from the game's key events (ReloadInput.h); Tab = sticky tilt.
    const bool shift=mcm::calibrationShift.load()||mcm::sightCalibrationTilt.load(),ctrl=mcm::calibrationCtrl.load();
    char text[256];
    if(eyeKey||eyeReset){   // the eye-to-sight distance of this gun x sight (default = MCM / the pack look)
        const char* where=st.look.empty()?"기본 조준선":"이 조준기";
        const char* off=mcm::adsEyeRelief.load()?"":" - MCM 눈과 조준기 거리 고정이 꺼져 있어 적용 안 됨";
        if(eyeReset){
            const bool had=hazeSightCal::store.resetEye(st.plugin,st.local,st.look);if(had)hazeSightCal::save();
            std::snprintf(text,sizeof text,"눈과 조준기 거리 (%s): 기본값 %.1f로 되돌림 (%s)%s",where,packSightDefaultEye(),had?"저장됨":"저장된 값 없음",off);notify(text);
            SKSE::log::info("Haze eye calibration reset gun={}|{:X} look={} had={}",st.plugin,st.local,st.look.empty()?"-":st.look,had);
            return true;
        }
        const float stepEye=ctrl?hazeSightCal::eyeFineStep:hazeSightCal::eyeStep;
        const float to=hazeSightCal::store.setEye(st.plugin,st.local,st.look,packSightEyeDistance()+(code==0xC9?stepEye:-stepEye));
        const bool saved=hazeSightCal::save();
        std::snprintf(text,sizeof text,"눈과 조준기 거리 (%s, 이 총만): %.1f (기본 %.1f)%s%s",where,to,packSightDefaultEye(),saved?"":" (저장 실패)",off);notify(text);
        static unsigned eyeLogs=0;
        if(eyeLogs++<400)SKSE::log::info("Haze eye calibration gun={}|{:X} look={} distance={:.3f} default={:.3f} saved={}",st.plugin,st.local,st.look.empty()?"-":st.look,to,packSightDefaultEye(),saved);
        return true;
    }
    if(del){
        const bool had=hazeSightCal::store.reset(st.plugin,st.local,st.look);if(had)hazeSightCal::save();
        std::snprintf(text,sizeof text,"조준선 보정: %s (%s)",st.look.empty()?"기본 조준선을 팩 값으로 되돌림, 모든 조준기에 적용":"이 조준기 값 지움, 기본 보정을 따름",
            had?"저장됨":"저장된 값 없음");notify(text);
        SKSE::log::info("Haze sight calibration reset gun={}|{:X} look={} had={}",st.plugin,st.local,st.look.empty()?"-":st.look,had);
        return true;
    }
    if(ctrl&&(code==0xC8||code==0xD0)){
        step=hazeSightCal::scaledStep(step,code==0xC8);
        std::snprintf(text,sizeof text,"조준선 보정 단위 %.3f",step);notify(text);return true;
    }
    // The sight picture moves with the arrow: the line moves the other way (the hands follow the line to the eye).
    const float dx=code==0xCB?step:code==0xCD?-step:0.f,dz=code==0xC8?-step:code==0xD0?step:0.f;
    const auto m=shift?hazeSightCal::Move::tilt:hazeSightCal::Move::translate;
    const auto to=hazeSightCal::store.move(st.plugin,st.local,st.look,st.packLine,st.gunLine,m,dx,dz);
    if(!to){notify("조준선 보정: 범위를 벗어나 옮기지 않음 (조준선 길이 1 이상, +Y에서 10도 이내)");return true;}
    const bool saved=hazeSightCal::save();
    std::snprintf(text,sizeof text,"조준선 %s %.3f (%s): 뒤 %.3f,%.3f,%.3f 앞 %.3f,%.3f,%.3f%s",shift?"기울기":"이동",step,
        st.look.empty()?"기본, 모든 조준기에 적용":"이 조준기만",(*to)[0],(*to)[1],(*to)[2],(*to)[3],(*to)[4],(*to)[5],saved?"":" (저장 실패)");
    notify(text);
    static unsigned logs=0;
    if(logs++<400)SKSE::log::info("Haze sight calibration gun={}|{:X} look={} {} step={:.3f} line={} saved={}",st.plugin,st.local,
        st.look.empty()?"-":st.look,shift?"tilt":"move",step,hazeSightCal::format(hazeSightCal::Entry{st.plugin,st.local,st.look,st.packLine,*to}),saved);
    return true;
}
// calibrating =
// the mode on, first-person Haze ADS with a pack gun, no menu. The input dispatch then keeps only the calibration keys and the
// ADS button (ReloadInput.h). Main thread (input poll).
// the filter is on for the whole calibration mode (not only in ADS); a menu lets everything through.
// the input filter routes the calibration keys itself (ReloadInput.h); the state lock as routeGunInput holds it.
bool routeSightCalibrationLocked(RE::ButtonEvent* b){std::scoped_lock guard(lock);return routeSightCalibration(b);}
bool sightCalibrationActive(){
    if(!mcm::sightCalibrationMode.load())return false;
    std::scoped_lock guard(lock);
    if(!mcm::sightCalibration.load()){setSightCalibrationMode(false," (MCM 옵션 꺼짐)");return false;}
    if(blockingMenu())return false;
    if(!sightCalibrationQualifies()){setSightCalibrationMode(false," (1인칭이 아니거나 조준선 값이 없는 총)");return false;}
    return true;
}
bool packAimLockOff(int view){const auto* pg=gun?hazeRegistry::packModel(gun):nullptr;
    if(!pg&&view==0&&gun&&profileRow(activeIndex).cal==2&&!hazeCoreView::of(gun))return true;   // (0.99.10): a core pistol has no sight line - no first-person aim lock (its own class, not a part's class set)
    return pg&&(pg->aimLockOff&(view==0?1u:view==9?2u:0u))!=0;}
void playReloadSound() {
    if(!soundPending)return;
    soundPending=false;
    if(packQuiet(mag.cycling?hazePack::common::cycle:hazePack::common::reload))return;   // the pack cues own it
    auto selected=mag.cycling&&boltSound&&(hazeRegistry::defaults(profileRow(activeIndex)).boltAudio||reloadCharge)?boltSound:sound;
    if(mag.cycling&&!reloadCharge&&chargeHandleSound&&!hazePacks::modelOf(activeIndex)&&hazeShotgunAudio::pumpCue(profileRow(activeIndex).id))selected=chargeHandleSound;   // V8: the pump / lever
    if(selected) {
        stopSound();
        auto audio=RE::BSAudioManager::GetSingleton();
        if(audio&&audio->GetSoundHandle(reloadSound,selected->soundDescriptor)) {
            reloadSound.SetPosition(player()->GetPosition());
            reloadSound.SetObjectToFollow(player()->Get3D());
            const bool played=reloadSound.Play();   // F12 (1.1.1): Play() outside the diag macro - its arguments are not evaluated with diag logs off
            HAZE_DIAG_INFO("reload sound play={}",played);
        } else SKSE::log::warn("reload sound handle creation failed");
    }
}
void playDrySound() {
    if(!drySound)return;
    auto audio=RE::BSAudioManager::GetSingleton();
    if(dryHandle.IsValid())dryHandle.Stop();
    if(audio&&audio->GetSoundHandle(dryHandle,drySound->soundDescriptor)){
        dryHandle.SetPosition(player()->GetPosition());dryHandle.SetObjectToFollow(player()->Get3D());dryHandle.Play();
    }
}
// the safe selector blocks the shot with the dry click (rate-limited like the empty click).
void playSafetyClick(){if(dryFire.click(0))playDrySound();}
// One selector press (the wheel's selector cell): the next mode, a click and a notification. A mode without a pump drops an
// owed pump stroke (as R3 does on bind); the shot cadence follows the new mode at the next shot.
void cycleSelector(){
    if(!gun||!equipped())return;
    const auto m=hazeModRuntime::activeFor(gun);
    const auto ring=selectorRing(m);
    const auto now=selectorState();const auto next=hazeAttach::next(ring,now);
    hazeModRuntime::storeSelector(gun,activeInstance,next);
    if(!hazeMods::keepsOwedCycle(pumpWeapon(),profileRow(activeIndex).mode==ufg::FireMode::bolt,hazeChamber::chargeAction(chamberTraits(activeIndex)))&&mag.needsCycle&&!mag.cycling){
        mag.needsCycle=mag.cycleBlocked=false;hudStockDirty=true;
        if(const auto* sg=heldShotgun())shotgunPumps[activeIndex].restore(sg->action,false,shotgunContext());
    }
    trigger.clear();dryFire.clear();playDrySound();
    if(!hazeModUI::wheelShown)hazeModUI::notify((std::string("Haze: ")+HZT("조정간")+" "+modeText(next)).c_str());   // (5): the card shows it
    HAZE_DIAG_INFO("Haze selector {:08X}: {} -> {} (modes {})",gun->GetFormID(),modeText(now),modeText(next),ring.count);
}
void playDryFire() {
    if(!dryFire.click(mag.loaded)||!drySound||packQuiet(hazePack::common::dry))return;
    auto audio=RE::BSAudioManager::GetSingleton();
    if(dryHandle.IsValid())dryHandle.Stop();
    if(audio&&audio->GetSoundHandle(dryHandle,drySound->soundDescriptor)){
        dryHandle.SetPosition(player()->GetPosition());dryHandle.SetObjectToFollow(player()->Get3D());dryHandle.Play();
    }
}
// 5f: one-shot action sound on its own handle (never cuts the reload / cycle sound), following the player.
void playActionSound(RE::BGSSoundDescriptorForm* descriptor) {
    if(!descriptor)return;
    auto p=player();auto audio=RE::BSAudioManager::GetSingleton();
    if(!p||!audio)return;
    RE::BSSoundHandle cue;
    if(audio->GetSoundHandle(cue,descriptor->soundDescriptor)){cue.SetPosition(p->GetPosition());cue.SetObjectToFollow(p->Get3D());cue.Play();}
}
void playRoundInsertSound() {
    if(!roundInsertSound||packQuiet(hazePack::common::insert))return;
    auto p=player();auto audio=RE::BSAudioManager::GetSingleton();
    if(!p||!audio)return;
    // One-shot handle is intentionally independent of reloadSound: finishing
    // a full magazine must not cut off the final cartridge's seating sound.
    RE::BSSoundHandle cue;
    if(audio->GetSoundHandle(cue,roundInsertSound->soundDescriptor)){
        cue.SetPosition(p->GetPosition());cue.SetObjectToFollow(p->Get3D());cue.Play();
    }
}
bool syncWeapon() {
    auto object=player()->GetEquippedObject(false);
    const auto overflow=std::max(0,static_cast<int>(hazeSkill::value(40,hazePerkValues::p40_rounds)));   // never negative
    mag.overflowLimit=ledger[activeIndex].overflowLimit=effectiveClass(activeIndex)==0?overflow:0;   // R1
    mag.chamberLimit=hazeChamber::rounds(chamberTraits(activeIndex));   // step 4c
    if(const auto found=hazeRegistry::slotOfEquipped(guns,object)) {
        const std::size_t i=*found;
        // a modified gun instance owns its magazine and ammo type (owner id > 0).
        auto instance=hazeModRuntime::equippedInstance();
        // (tester): refresh() runs from the queued equip task, so right after a swap equippedInstance() can
        // still name the previous gun's owner. Switching on that stale owner stored the other gun's (emptied, other
        // caliber) magazine and ammo type into the modified instance: after any modification a swap always came back at
        // 0 rounds. Re-read the right-hand instance whenever a switch is about to happen.
        if(i!=activeIndex||instance!=activeInstance)instance=hazeModRuntime::refresh();
        // Parts/tier changed on the owner being held, possibly while the paused window was
        // open: empty the working magazine at the new capacity BEFORE any switch stores it.
        if(activeInstance&&hazeModRuntime::resetPending(activeInstance)){
            settleArmed(true);   // a claimed shot becomes authorized and blocks the reset
            if(!hazeMods::resetForChangedParts(mag,hazeModRuntime::capacityFor(activeInstance,profileRow(activeIndex).capacity)))return false;
            if(akimboWeapon()){
                auto& other=otherMagazine();other.capacity=mag.capacity;other.restore(0,other.sequence,other.shots,other.fault);
            }
            hazeModRuntime::takeReset(activeInstance);
            // R5: a class change (part / look) moves the held instance to its class ammunition. The loaded rounds
            // stay in the inventory (a magazine only reserves them), so nothing is lost; the next reload loads the new ammo.
            if(const auto c=effectiveAmmo(activeIndex,activeInstance);c<caliberCount&&standards[c]&&standards[c]!=normalAmmo){
                normalAmmo=standards[c];activeSilver=silvers[c];caliber=calibers[c];ammo=normalAmmo;
                if(auto owner=hazeModRuntime::find(activeInstance))owner->ammo=0;
                if(inventoryCount(normalAmmo)>0)if(auto manager=RE::ActorEquipManager::GetSingleton()){manager->EquipObject(player(),normalAmmo,nullptr,1,nullptr,false,false,false,true);
                    // bolts equipped on the drawn crossbow start the
                    // engine reload (CrossBow_ReloadDwarven) - the magazine was just emptied and no Haze reload runs, so the graph
                    // leaves it at once (CrossBow_ReloadState: reloadStop -> Ready, as cancel() does).
                    if(!mag.reloading&&!mag.cycling){player()->NotifyAnimationGraph("reloadStop");HAZE_DIAG_INFO("Instance class: the engine reload of the ammunition equip stopped");}}
                HAZE_DIAG_INFO("Instance class: {:08X} now uses ammunition class {} ({:08X})",gun->GetFormID(),c,normalAmmo->GetFormID());
            }
            cancel("weapon parts changed");hudStockDirty=true;
            HAZE_DIAG_INFO("parts changed {} loaded={}/{}",profileRow(activeIndex).name,mag.loaded,mag.capacity);
        }
        if(i==activeIndex&&instance==activeInstance)return true;
        // B1: before the swap, a VM-claimed fallback shot becomes authorized (and is waited for
        // below); an unclaimed one is revoked so the VM cannot fire it against the next weapon's magazine.
        settleArmed(true);
        // Finish an already authorized engine shot against its original ledger.
        if(mag.pending&&mag.authorized)return false;
        cancel("comparison weapon changed");
        adsCycleHold=boltWaitArmed=false;   // review L7: never carried to the next gun
        // selectOwner is the original right-hand-only transfer. Store/switch
        // back before using it so the left ledger can never overwrite right.
        if(akimboWeapon())selectAkimboHand(hazeAkimbo::Hand::right);
        ledger[i].overflowLimit=effectiveClass(i)==0?overflow:0;   // R1
        // selectOwner stores the outgoing magazine. Its type was bound when
        // the rounds were granted, not from the new weapon's ammo selection.
        // a pump keeps the stroke it owes with an empty tube across the switch.
        hazeMods::selectOwner(mag,ledger,activeIndex,activeInstance,i,instance,hazeModRuntime::capacityFor(instance,profileRow(i).capacity),
            [](std::uint32_t id)->ufg::Magazine&{return hazeModRuntime::magazine(id);},hazeShotgun::pumpAction(shotgunOfSlot(i)));
        activeHand=hazeAkimbo::Hand::right;
        leftLedger[i].capacity=mag.capacity;
        if(instance)hazeModRuntime::leftMagazine(instance).capacity=mag.capacity;
        mag.chamberLimit=leftLedger[i].chamberLimit=hazeChamber::rounds(chamberTraits(i));   // step 4c
        if(instance)hazeModRuntime::leftMagazine(instance).chamberLimit=mag.chamberLimit;
        mag.overflowLimit=ledger[i].overflowLimit;gun=guns[i];normalAmmo=standards[effectiveAmmo(i,instance)];activeSilver=silvers[effectiveAmmo(i,instance)];caliber=calibers[effectiveAmmo(i,instance)];   // R1 / R5
        if(activeInstance){
            hazeModRuntime::takeReset(activeInstance);           // its stored magazine was already emptied
            auto owned=RE::TESForm::LookupByID<RE::TESAmmo>(hazeModRuntime::ammo(activeInstance));
            // Never reinterpret loaded rounds as another ammo type.
            if(!owned||(owned!=normalAmmo&&owned!=activeSilver)){
                owned=nullptr;
                if(auto owner=hazeModRuntime::find(activeInstance))owner->ammo=0;
                mag.loaded=0;mag.needsCycle=mag.cycleBlocked=false;
                if(akimboWeapon())otherMagazine().loaded=0;
            }
            ammo=owned?owned:normalAmmo;
        }else ammo=magazineAmmo[i]?magazineAmmo[i]:normalAmmo;
        // A loaded owner's saved ammo is part of that magazine, not a request
        // to reinterpret it as the previously held gun's global ammo selection.
        // Use the same engine equip path as auto-ammo, applied immediately on the
        // main thread, before the manual material-change check below can run.
        if(akimboWeapon()){
            auto& left=otherMagazine();left.capacity=mag.capacity;
            hazeAkimbo::clampReservations(mag.loaded,left.loaded,inventoryCount(ammo));
        }else if(mag.loaded>0)mag.loaded=std::min(mag.loaded,inventoryCount(ammo));
        if(mag.loaded>0||akimboOtherLoaded()>0){
            if(player()->GetCurrentAmmo()!=ammo)if(auto manager=RE::ActorEquipManager::GetSingleton())
                manager->EquipObject(player(),ammo,nullptr,1,nullptr,false,false,false,true);
            if(player()->GetCurrentAmmo()==ammo)autoAmmoRequest=0;
            else{
                // Engine refusal/no manager cannot permit an unbacked or
                // differently typed shot. Drop only the reservation, no items.
                mag.loaded=0;if(akimboWeapon())otherMagazine().loaded=0;mag.needsCycle=mag.cycleBlocked=false;
                SKSE::log::warn("Owner ammo restore refused for {:08X}; magazine emptied, inventory unchanged",gun->GetFormID());
            }
        }
        if(pumpWeapon())shotgunPumps[i].restore(hazeShotgun::ActionType::Pump,mag.needsCycle,shotgunContext());
        // R3: an owed cycle the instance's action no longer has (pump -> semi / auto) is dropped.
        if(mag.needsCycle&&!hazeMods::keepsOwedCycle(pumpWeapon(),profileRow(i).mode==ufg::FireMode::bolt,hazeChamber::chargeAction(chamberTraits(i)))){
            mag.needsCycle=mag.cycleBlocked=false;HAZE_DIAG_INFO("Instance action: owed pump of {:08X} dropped (action is not pump)",gun->GetFormID());}
        graphBound=false;held=false;armed=false;
        drawReadyRecovery.reset();observeGunInput();
        hudStockDirty=true;
        HAZE_DIAG_INFO("selected {} loaded={}/{}",profileRow(i).name,mag.loaded,mag.capacity);
        return true;
    }
    return false;
}
void updateAmmoMaterial(RE::TESAmmo* selected){
    if(!selected||selected==ammo||(selected!=normalAmmo&&selected!=activeSilver)||!workingMagazineEquipped())return;
    // Let the in-flight shot finish against its original material.
    settleArmed(true);
    if(mag.pending&&mag.authorized)return;
    cancel("ammo material changed");
    mag.loaded=0;
    if(akimboWeapon())otherMagazine().loaded=0;
    mag.needsCycle=pumpWeapon()&&shotgunPumps[activeIndex].required();
    if(activeInstance)hazeModRuntime::find(activeInstance)->ammo=selected->GetFormID();
    else magazineAmmo[activeIndex]=selected;
    ammo=selected;
    magazineHome()=mag;
    hudStockDirty=true;
    HAZE_DIAG_INFO("Ammo material changed to {:08X}; reload required",selected->GetFormID());
}
void applyAutoAmmo() {
    if(!mcm::autoAmmo){autoAmmoRequest=0;return;}
    if(!autoAmmoRequest)return;
    auto p=player();auto current=p?p->GetEquippedObject(false):nullptr;
    if(!current||current->GetFormID()!=autoAmmoRequest||!equipped()){autoAmmoRequest=0;return;}
    if(mag.pending)return; // an authorized projectile keeps its original ammunition
    autoAmmoRequest=0; // consume once; ammunition equip events cannot request it again
    if(p->IsDead())return;
    auto selected=p->GetCurrentAmmo();
    auto choice=ufg::chooseAutoAmmo(selected==normalAmmo,selected==activeSilver,inventoryCount(normalAmmo),inventoryCount(activeSilver),mcm::autoAmmo,mcm::allowSilverFallback);
    auto next=choice==ufg::AutoAmmo::standard?normalAmmo:choice==ufg::AutoAmmo::silver?activeSilver:nullptr;
    auto manager=RE::ActorEquipManager::GetSingleton();
    if(!next||!manager||selected==next)return;
    manager->EquipObject(p,next,nullptr,1,nullptr,false,false,false);
    hudStockDirty=true;
    HAZE_DIAG_INFO("Haze auto-ammo gun={:08X} requestedAmmo={:08X} currentAmmo={:08X}",gun->GetFormID(),next->GetFormID(),p->GetCurrentAmmo()?p->GetCurrentAmmo()->GetFormID():0);
}
// a gun switched in from an SKSE task (e.g. Wheeler) can keep the previous gun's ammunition when the
// equip-event task and the weapon sync run in the other order. Keep the held gun on its own caliber: magazine ammo when
// loaded, the auto-ammo choice when empty. Same-caliber standard/silver choices are the player's and are left alone.
float caliberAmmoCooldown=0;
void repairCaliberAmmo(float dt) {
    caliberAmmoCooldown=std::max(0.f,caliberAmmoCooldown-dt);
    if(!mcm::autoAmmo||caliberAmmoCooldown>0||!ready||!session||!gun||!equipped())return;
    if(mag.pending||mag.reloading||mag.cycling)return;
    auto p=player();if(!p||p->IsDead())return;
    auto current=p->GetCurrentAmmo();
    if(current&&(current==normalAmmo||current==activeSilver))return;
    RE::TESAmmo* next=nullptr;
    if(mag.loaded>0&&ammo&&(ammo==normalAmmo||ammo==activeSilver)&&inventoryCount(ammo)>0)next=ammo;
    else{
        auto choice=ufg::chooseAutoAmmo(false,false,inventoryCount(normalAmmo),inventoryCount(activeSilver),mcm::autoAmmo,mcm::allowSilverFallback);
        next=choice==ufg::AutoAmmo::standard?normalAmmo:choice==ufg::AutoAmmo::silver?activeSilver:nullptr;
    }
    caliberAmmoCooldown=.5f;
    auto manager=RE::ActorEquipManager::GetSingleton();
    if(!next||!manager)return;
    manager->EquipObject(p,next,nullptr,1,nullptr,false,false,false,true);
    hudStockDirty=true;
    HAZE_DIAG_INFO("Haze caliber ammo repair gun={:08X} from={:08X} to={:08X} loaded={} result={:08X}",gun->GetFormID(),
        current?current->GetFormID():0,next->GetFormID(),mag.loaded,p->GetCurrentAmmo()?p->GetCurrentAmmo()->GetFormID():0);
}
class FireCompletion final : public RE::BSScript::IStackCallbackFunctor {
    const std::uint32_t token;
    const std::uint64_t sessionID;
public:
    FireCompletion(std::uint32_t t,std::uint64_t s):token(t),sessionID(s){}
    void operator()(RE::BSScript::Variable) override {
        // VM callback threads never read inventory or mutate actor state.
        fireCompletions.publish(sessionID,token);
    }
    void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
};
void prepareShotPosture(bool waitForPose=false){
    const auto id=profileRow(activeIndex).id;const auto pose=poseProfile();   // follow-up 2: effective class / own action
    if(!hazePose::hipView(camera(),pose)||!dmrPoseGlobal||!valid()||mag.reloading||mag.cycling||mag.loaded<=0||mag.fault||
        !hazePose::hipPose(pose)||packOwnIdle())return;   // POSE ready (in its views)
    const bool alreadyReady=ads.active||(dmrPose.weapon==id&&dmrPose.remaining>0);
    if(waitForPose&&!ads.active)shotPosePreparation.defer(id,pose,gunInputContext.epoch,poseUpdateSerial,alreadyReady,camera());
    dmrPose.shot(id,pose);dmrPoseGlobal->value=2.f;   // hip-shot preparation = ADS layer
    if(!ads.active&&!alreadyReady){
        // Prepare before the launcher samples the shot. This is not a native
        // primary gesture; no release/firing event or held bits are fabricated.
        if(player()->NotifyAnimationGraph("BowDraw"))releasedAimCleanup.arm(gunInputContext,camera(),player()->IsSneaking());
    }
}
bool beginAkimboPreparation(unsigned requested){
    if(!akimboWeapon()||!hazeAkimbo::ordinaryView(camera())||mag.pending||mag.reloading||!valid()||!validAmmo())return false;
    bindGraph();if(!graphBound)return false;
    const auto continuing=akimboPlayback.mask();
    // A second hand can enter through the release's real AttackWinStart (at
    // clip-end -.167), without waiting for the first hand's .2s clip to finish.
    // No fabricated bowDrawn or attack/control-bit writes are used.
    if(!continuing)player()->NotifyAnimationGraph("attackStop");
    bumpGeneration();akimboPreparation.begin(akimboPreparationContext(),requested,continuing|requested);
    publishAkimboMask(akimboPreparation.visual);drawReadyRecovery.action();
    const bool accepted=player()->NotifyAnimationGraph("crossbowAttackStart");
    if(!accepted&&!continuing){
        static unsigned rejected=0;if(rejected++<8)SKSE::log::warn("Akimbo preparation request rejected mask={}; no cartridge requested",requested);
        clearAkimboPreparation();return false;
    }
    // A release may not accept reentry until its real AttackWinStart. Keep
    // this bounded gesture alive for that event rather than dropping a valid
    // other-hand press in the first .033s of the existing recoil clip.
    return true;
}
void requestShot() {
    requireMain("requestShot");
    if(!validAmmo()||!ballistics::featureReady(gun)||!shotgunPayloadSupported()) return;
    auto firingVariant=profileRow(activeIndex);firingVariant.mode=fireMode();
    {   // R3: the instance's rate / semi_interval (R2 set); a semi action without any interval uses 60 / (RPM x rate)
        const auto im=hazeModRuntime::activeFor(gun);
        if(im.rate)firingVariant.rate=*im.rate;
        if(im.semiInterval)firingVariant.semiInterval=*im.semiInterval;
        static unsigned intervalLogs=0;
        if(im.action&&firingVariant.mode==ufg::FireMode::semi&&firingVariant.semiInterval<=0&&intervalLogs++<4)
            SKSE::log::warn("Instance action semi without semi_interval on {:08X}: interval from 60 / (RPM x rate)",gun->GetFormID());
    }
    requestedInterval=shotInterval(firingVariant,rpm)/(hazeSkill::enabled()?hazeSkill::powers.rateMultiplier(hazeSkill::clock):1.f);
    // Fire-rate parts scale the final request interval (revolvers included: semiInterval path),.
    requestedInterval/=std::max(.05f,hazeModRuntime::activeFor(gun).multiplier(hazeMods::Field::rpm));
    requestedAutomatic=automaticWeapon();
    auto token=mag.request(hazeAkimbo::available(stock(),akimboOtherLoaded()),requestedInterval,requestedAutomatic);if(!token) return;
    if(akimboWeapon())publishAkimboAction(false);
    if(!akimboWeapon())prepareShotPosture();
    drawReadyRecovery.action();
    shotStart=std::chrono::steady_clock::now();
    requestedNative=hazeNativeFire::canInvoke(player());
    if(requestedNative){
        if(authorizeNow(token)){
            {hazeSuppressor::Shot suppressed(gun);hazeNativeFire::invoke(gun,player(),shotAmmo);}   // H5: suppressed sound for this call only
            // The checked engine callback returned synchronously. Keep the same
            // projectile proof, ammunition reconciliation, recoil and perk path.
            // Even a failed launch must NOT be retried through Papyrus.
            finishChecked(static_cast<std::int32_t>(token),true);
        }
        return;
    }
    ++hazeNativeFire::fallback;
    // B1: check on the main thread now; the VM only claims the armed token.
    // a refused shot is not dispatched, so it must not stay pending (no completion will clear it).
    if(!prepareAuthorization(token)){mag.invalidateUnstarted();return;}
    armedShot.arm(token);
    hazeSuppressor::beginAsyncShot(gun);   // H5: until this transaction completes
    fireCompletions.arm(fireSession,token);
    auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback{new FireCompletion(token,fireSession)};
    auto args=RE::MakeFunctionArguments(static_cast<RE::TESObjectWEAP*>(gun),static_cast<RE::Actor*>(player()),static_cast<RE::TESAmmo*>(ammo),static_cast<std::int32_t>(token));
    if(!vm->DispatchStaticCall("UFGN_Bridge","FireOnceOptimized",args,callback)) {armedShot.clear();shotTx.retire(token);mag.invalidateUnstarted();fail("Fire bridge dispatch failed");}
}
void pumpAkimboBurst(){
    if(!akimboBurst.active)return;
    if(!akimboBurst.matches(akimboPreparationContext())||!valid()||!validAmmo()||mag.reloading||dodging()||player()->IsSprinting()){
        clearAkimboPreparation();return;
    }
    for(unsigned step=0;step<2&&akimboBurst.active&&!mag.pending;++step){
        if(!akimboBurst.matches(akimboPreparationContext())||!valid()||!validAmmo()){
            clearAkimboPreparation();return;
        }
        const auto hand=akimboBurst.take(mag.pending!=0);if(!hand)break;
        if(!selectAkimboHand(*hand)){clearAkimboPreparation();return;}
        requestShot(); // existing one-token authorize/engine callback/receipt
    }
    if(!akimboBurst.active||mag.pending||akimboBurst.pending)return;
    const auto confirmed=akimboBurst.confirmed;akimboBurst.clear();
    if(confirmed){
        akimboPlayback.shot(confirmed);publishAkimboMask(akimboPlayback.mask());
        if(!player()->NotifyAnimationGraph("attackRelease")){
            static unsigned rejected=0;if(rejected++<8)SKSE::log::warn("Akimbo paired visual release rejected mask={}",confirmed);
        }
    }else{clearAkimboAction();player()->NotifyAnimationGraph("attackStop");}
}

void finishShellLoading(bool completed) {
    speedLoaderFill=false;
    if(!shellReload.active()||!mag.reloading||mag.cycling)return;
    const auto sg=heldShotgun();
    if(!shellWeapon())return;
    // Preserve only already committed rounds; retire all pending feed tasks.
    // Consume the interrupting gesture, including any queued release.
    invalidatePrimaryInput();drawReadyRecovery.pause();bumpGeneration();
    shellReload.cancel();shellFeed.clear();shellClip={};shellStarting=false;
    mag.cancel();startPending=soundPending=reloadRequested=false;postShotWait=0;boltWaitArmed=false;
    shellEndPending=shellInsertPending=shellStartEndPending=pumpEndPending=false;
    stopSound();hazeSkill::movement::clear();hudStockDirty=true;
    // mag.cancel() preserved the pre-reload chamber obligation (an empty-tube
    // start set it in startReload), so only an unpumped chamber pumps afterwards.
    // step 5: an M1014 loaded from an empty tube (or still owing it) racks the handle before firing.
    const bool chargeOwed=(hazeChamber::chargeShotgun(chamberTraits(activeIndex))&&mag.loaded>0&&(mag.needsCycle||shellChargePending))||
        (hazePacks::tubeFeed(activeIndex)&&mag.loaded>0&&shellChargePending);   // an empty-tube load works the lever once
    // a pack tube rifle has no shotgun specification - keep the lever still owed from the last shot.
    const bool leverOwed=(!sg||hazePacks::leverShotgun(activeIndex))&&hazePacks::tubeFeed(activeIndex)&&mag.needsCycle;   // lever shotgun too
    // (v14 A2): every tube load that inserted a round owes the afterload action.
    const bool closeOwed=hazePacks::afterLoadAlways(activeIndex)&&hazePacks::afterLoadPhase(activeIndex)&&mag.loaded>0&&shellLoadedAtStart>=0&&mag.loaded>shellLoadedAtStart;
    shellLoadedAtStart=-1;
    mag.needsCycle=hazeShotgun::pumpAfterShellLoad(sg,mag.needsCycle)||chargeOwed||leverOwed||closeOwed;mag.cycleBlocked=false;shellChargePending=false;
    if(closeOwed&&!chargeOwed&&!leverOwed)HAZE_DIAG_INFO("Tube afterload owed after the shell load (always) loaded={}",mag.loaded);
    if(leverOwed)HAZE_DIAG_INFO("Tube lever still owed after the shell load loaded={}",mag.loaded);
    mag.afterLoadOwed=mag.needsCycle&&gun&&hazePacks::afterLoadPhase(activeIndex)!=0;   // PHASE afterload (on the magazine)
    if(chargeOwed)HAZE_DIAG_INFO("M1014 charging handle owed after the shell load loaded={}",mag.loaded);
    if(sg)shotgunPumps[activeIndex].restore(sg->action,mag.needsCycle,shotgunContext());
    // Phase must stay neutral until the outgoing reload blend is finished.
    // A successful event dispatch is not proof of graph deactivation.
    reloadGlobal->value=0;shellExit.begin(shotgunContext());shellHudCompleting=completed;
    // a completed load that owes its action (afterload / lever / charge) holds the part poses for that clip.
    if(completed&&mag.needsCycle&&(chargeOwed||leverOwed||closeOwed||mag.afterLoadOwed))hazePartMotionBridge::holdRequested=true;
    else hazePartMotionBridge::stopRequested=true;   // (v12): the load's part clips and cues end with it (an 8-insert clip after a 1-shell top-up)
    const bool stopped=player()->NotifyAnimationGraph("reloadStop");
    const bool readyRequested=player()->NotifyAnimationGraph("attackStop");
    if(completed){
        hazeSkill::reloadCompleted(gun,mag.loaded,mag.capacity,stock(),false);
        deferredPosture.completed();
        ballistics::clearBloom(player()->GetFormID(),gun->GetFormID());   // completed shell load
    }else deferredPosture.cancel();
    HAZE_DIAG_INFO("Shotgun feed closed completed={} loaded={} stock={} needsPump={} reloadStop={} attackStop={} blendWait={}",
        completed,mag.loaded,stock(),mag.needsCycle,stopped,readyRequested,hazeShotgun::FeedExit::settleSeconds);
}
void tryCompleteReload() {
    if(mag.reloading&&dedicatedShotgunReload()){
        if(startPending||!valid()||!validAmmo()||camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)return;
        if(mag.cycling){
            if(!pumpEndPending||mag.elapsed<mag.minimum)return;
            if(!bindWorkingAmmo()){cancel("pump magazine owner or ammo changed");return;}
            if(!shotgunPumps[activeIndex].complete(pumpClip,shotgunContext())){cancel("stale shotgun pump completion");return;}
            releaseCasings(true);
            pumpEndPending=false;pumpClip={};mag.needsCycle=mag.cycleBlocked=false;
            mag.cancel();mag.needsCycle=false;
            // Dedicated annotation proves completion but is not a graph
            // transition. Explicitly return the crossbow graph to Ready.
            player()->NotifyAnimationGraph("reloadStop");
            reloadGlobal->value=0;soundPending=false;hazeSkill::movement::clear();hudStockDirty=true;
            HAZE_DIAG_INFO("Shotgun pump complete loaded={} stock={}",mag.loaded,stock());return;
        }
        if(shellReload.active()){
            // No reloadStop/reloadStart between insertions: one clip carries
            // all shell ordinals. Retain future notifications at low FPS.
            while(shellClip.cycle){
                const auto step=static_cast<unsigned>(shellClip.cycle);
                const bool inserted=shellFeed.inserted(step);
                // the clip has no cycle for this ordinal (fewer cycles than the tube needs) -> end normally.
                if(!inserted&&step>1&&shellEndAt>0&&hazeShotgun::clipOutOfInserts(mag.elapsed-shellEndAt,shellCycle)){
                    HAZE_DIAG_INFO("Shell clip has no more inserts after ordinal {} loaded={}/{} wait={:.2f}",step-1,mag.loaded,mag.capacity,mag.elapsed-shellEndAt);
                    finishShellLoading(true);return;
                }
                if(inserted&&!bindWorkingAmmo()){cancel("shell magazine owner or ammo changed");return;}
                if(inserted&&shellReload.insert(shellClip,shotgunContext(),mag.loaded,mag.capacity,stock())){
                    hudStockDirty=true;
                    releaseCasings(false); // break-action only (nothing left after its unload event); revolvers use their earlier unload event
                    playRoundInsertSound();
                    HAZE_DIAG_INFO("Shotgun shell committed ordinal={} loaded={} stock={}",step,mag.loaded,stock());
                    shellProgressAt=mag.elapsed;   // a long tube clip is not a stalled reload
                    // speed loader: the first proved insertion of an empty revolver loads the whole
                    // cylinder (stock-limited); the feed limit below then ends the reload with this clip's End.
                    if(speedLoaderFill){
                        speedLoaderFill=false;const int full=std::min(mag.capacity,stock());
                        if(full>mag.loaded){mag.loaded=full;hudStockDirty=true;HAZE_DIAG_INFO("Speed loader filled the cylinder loaded={} stock={}",mag.loaded,stock());}
                    }
                    magazineHome()=mag;
                }
                // Full/last available round has already been proved by insert.
                // Do not wait indefinitely for a redundant final End annotation.
                if(hazeShotgun::feedLimitReached(mag.loaded,mag.capacity,stock())){
                    // The sixth revolver End includes the original cylinder-closing
                    // motion. Earlier ends let partial refills blend back promptly.
                    // (v14 A1): a pack FEED tube gun also waits for that round's End
                    // (the clip's closing motion), at most the clip-out wait after the insert.
                    const bool tube=hazePacks::tubeFeed(activeIndex);
                    // (M1887 0 -> 6): the graph left the reload right after that insert (no End comes) - the load is done.
                    const bool graphGone=!shellFeed.ended(step)&&reloadRecovery.graphExited();
                    if(graphGone)HAZE_DIAG_INFO("Feed full and the reload graph exited before End {}: load completed loaded={}/{}",step,mag.loaded,mag.capacity);
                    if((!ufg::revolver(profileRow(activeIndex).id)&&!tube)||shellFeed.ended(step)||graphGone||
                       (tube&&shellProgressAt>0&&hazeShotgun::clipOutOfInserts(mag.elapsed-shellProgressAt,shellCycle)))finishShellLoading(true);
                    return;
                }
                if(!shellFeed.ended(step))return;
                if(!shellReload.finishInsertion(shellClip,shotgunContext())){
                    // Delivery order may differ across graph tasks. Keep end
                    // proof until matching insert arrives; timeout grants nothing.
                    return;
                }
                if(shellEndAt>0)shellCycle=mag.elapsed-shellEndAt;shellEndAt=mag.elapsed;   // clip-out detection
                shellClip=shellReload.beginInsertion(shotgunContext(),mag.loaded,mag.capacity,stock());
                // One reload clip proves at most clipSlots shells (capacity or a pack FEED line, <= 16; core tube
                // clips hold 16 cycles). A clip with fewer cycles ends the reload above; the next reload inserts the rest.
                if(shellClip.cycle>hazePacks::clipSlots(activeIndex,mag.capacity)){HAZE_DIAG_INFO("Shell reload reached the clip limit loaded={}/{}",mag.loaded,mag.capacity);finishShellLoading(true);return;}
            }
            finishShellLoading(true);return;
        }
    }
    if(startPending||!mag.reloading||!mag.attached||!mag.ended||mag.elapsed<mag.minimum)return;
    if(!valid()||!validAmmo()||(camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)){cancel("completion context changed");return;}
    if(!bindWorkingAmmo()){cancel("reload magazine owner or ammo changed");return;}
    bool wasCycling=mag.cycling;
    const int committed=mag.loaded,before=seatCommitBefore;uncommitSeatedRounds();   // R02: complete adds the seat itself
    if(!mag.complete(hazeAkimbo::available(stock(),akimboOtherLoaded()))){if(before>=0){seatCommitBefore=before;mag.loaded=committed;}}
    else {
        if(!wasCycling)magazineOut.clear(magazineOwner(),magazineHand());   // a full reload seats a magazine
        // step 5: an empty bolt-action reload works the bolt next (the existing cycle runs on its own).
        const bool emptyDone=!wasCycling&&reloadKind==hazeChamber::Reload::empty&&mag.loaded>0;
        const bool boltNext=emptyDone&&hazeChamber::bolt(chamberTraits(activeIndex));
        const bool chargeNext=emptyDone&&!boltNext&&gun&&hazeModRuntime::activeFor(gun).chargeAfterReload;   // look flag
        // (v12): a bolt worked right after the reload ejects the pending casing itself (its HazeCasingCycle events).
        if(!boltNext)releaseCasings(wasCycling);
        if(boltNext||chargeNext){
            mag.needsCycle=true;mag.cycleBlocked=false;
            postShotWait=std::max(postShotWait,boltAfterReloadWait);   // 5d: let the reload blend leave ReloadState first
            // but only until the graph says it left ReloadState (attackStop of Ready, Events.inl); 0.3 s = upper bound.
            boltWaitArmed=true;boltWaitElapsed=0;boltWaitKind=boltNext?"Empty bolt reload: the bolt":"Empty reload (charge_after_reload): the handle";
            if(hazeDiagOn())SKSE::log::info("Bolt wait armed: graph before [{}]",hazeGraphTrail::dump(2.0));   //
            // the reload state's exit (attackStop) already came - no wait.
            boltWaitSameClip=reloadTacticalClip;
            if(const double ago=hazeGraphTrail::now()-lastPlayerAttackStop;ago>=0&&ago<.5){
                boltWaitArmed=false;postShotWait=boltWaitSameClip?std::max(0.0,sameClipBlendWait-ago):0;
                static unsigned logs=0;if(logs++<16)HAZE_DIAG_INFO("{} starts in {:.2f} s - the graph left the reload state {:.2f} s ago{}",boltWaitKind,postShotWait,ago,
                    boltWaitSameClip?" (tactical clip: the reload blend ends first)":"");
            }
            if(boltNext)HAZE_DIAG_INFO("Empty bolt reload: the bolt is worked before the first shot (at the graph state exit, at most {:.2f} s); casing kept for the bolt",boltAfterReloadWait);
            else HAZE_DIAG_INFO("Empty reload (charge_after_reload): the handle is worked before the first shot (at the graph state exit, at most {:.2f} s)",boltAfterReloadWait);
        }
        if(!wasCycling&&reloadTacticalClip&&reloadSound.IsValid())reloadSound.FadeOutAndRelease(120);   // the clip skipped the handle
        reloadKind=hazeChamber::Reload::normal;reloadSeated=reloadCharged=reloadTacticalClip=reloadCharge=false;seatCommitBefore=-1;
        if(const auto sg=heldShotgun()){
            mag.needsCycle=hazeShotgun::pumpAction(sg)&&!wasCycling;
            mag.cycleBlocked=false;
            shotgunPumps[activeIndex].restore(sg->action,mag.needsCycle,shotgunContext());
        }
        hazeSkill::movement::clear();
        // step 4c: a kept chambered round counts as capacity, so Casket's absolute target does not drop it.
        hazeSkill::reloadCompleted(gun,mag.loaded,mag.capacity+(mag.loaded>mag.capacity?1:0),stock(),wasCycling);
        // a completed magazine reload starts the next magazine at base spread;
        // a bolt/pump cycle (wasCycling) is not a reload and keeps the bloom.
        if(!wasCycling)ballistics::clearBloom(player()->GetFormID(),gun->GetFormID());
        deferredPosture.completed();
        if(profileIndex()==0&&reloadCamera==0&&!reloadSneak&&reloadSound.IsValid())reloadSound.FadeOutAndRelease(80);
        soundPending=false;reloadGlobal->value=0;
        if(wasCycling&&hazePose::holdView(camera(),poseProfile())&&!blockingMenu()&&!dodging()&&!bashPending&&dmrPoseGlobal&&!packOwnIdle()&&dmrPose.cycleCompleted(profileRow(activeIndex).id,poseProfile())){
            // Completion has been proved by the reload annotations AND minimum
            // duration. Magazine reload/cancel never grants this ready tail.
            dmrPoseGlobal->value=2.f;   // bolt-completion hold = ADS layer
            if(player()->NotifyAnimationGraph("BowDraw"))
                releasedAimCleanup.arm(gunInputContext,camera(),player()->IsSneaking());
        }
        magazineHome()=mag;
        if(akimboWeapon()){
            akimboReloadProof.clear();
            const bool leftNext=akimboReloadChain&&activeHand==hazeAkimbo::Hand::right&&
                hazeAkimbo::nextReload(loadedRight(),loadedLeft(),mag.capacity,stock(),false,mag.chamber()).has_value();
            clearAkimboAction();akimboReloadNext=leftNext;akimboReloadChain=leftNext;
            // Dispatch the next hand only after one engine update exits ReloadState.
            if(leftNext)player()->NotifyAnimationGraph("reloadStop");
        }
        HAZE_DIAG_INFO("reload complete loaded={} stock={}",mag.loaded,stock());
    }
}
// Capture primary edges BEFORE their native symbolic action is suppressed.
// There is one producer; input-sink ordering can no longer drop an owned up.
void queuePrimaryEdge(bool pressed,bool onPress){
    requireMain("queuePrimaryEdge");
    if(!ready||!session||primaryBlockedBatch||blockingMenu())return;
    const auto eventSession=fireSession,eventInputEpoch=gunInputContext.epoch;
    const auto eventWeapon=gunInputContext.weapon;const auto eventEquip=equipSerial.load();
    SKSE::GetTaskInterface()->AddTask([pressed,onPress,eventSession,eventInputEpoch,eventWeapon,eventEquip]{
        std::scoped_lock guard(lock);
        if(!ready||!hazeSession::acceptsQueuedEvent(session,eventSession,fireSession)||!player())return;
        if(equipSerial.load()!=eventEquip)return;   // an off-main equip event arrived after this edge
        observeGunInput();
        // An edge belongs to the exact weapon AND draw phase in
        // which it was received. A holster/equip event invalidates
        // it before this delayed task can recreate a release shot.
        if(!gunInputContext.accepts(eventInputEpoch,eventWeapon))return;
        const bool cancelledLoading=pressed&&shellReload.active();
        if(cancelledLoading){
            if(valid()&&validAmmo()&&!dodging()&&!mag.fault)finishShellLoading(false);
            else cancel("shell click in invalid state");
            return; // The click requests cycle only, never a shot.
        }
        if(shellExit.active()){
            // No queued shot from taps/holds during the exit blend,
            // including future automatic + shell-loading weapons.
            shotPosePreparation.clear();trigger={};held=armed=false;return;
        }
        bool resume=ufg::resumeBoltClick(pressed,!trigger.down,cyclingWeapon(),
            valid()&&validAmmo()&&!dodging()&&!mag.fault,
            mag.pending||mag.reloading||shellExit.active()||bashPending||player()->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash,
            mag.needsCycle,mag.cycleBlocked);
        // Still record the edge as ineligible: its release must never fire.
        if(pressed&&onPress&&validAmmo()&&mag.cooldown<=ufg::SemiReleaseWindow&&!mag.pending&&!mag.needsCycle)prepareShotPosture(true);
        ufg::recordPrimaryEdge(trigger,held,armed,pressed,
            valid()&&(validAmmo()||mag.loaded==0)&&!mag.pending&&!mag.reloading&&!shellExit.active()&&!mag.needsCycle&&!mag.fault&&!dodging()&&!bashPending&&player()->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash&&((!onPress&&pressed)||ufg::releaseCadenceAllowed(fireMode(),cyclingWeapon(),mag.cooldown)),cancelledLoading,onPress);
        if(resume){cycleResumeRequested=true;HAZE_DIAG_INFO("Interrupted bolt resume requested by fresh primary click loaded={}",mag.loaded);}
    });
}
