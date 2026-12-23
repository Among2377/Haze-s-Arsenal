void notify(std::string text) {
    RE::SendHUDMessage::ShowHUDMessage(text.c_str());
}
void cancel(const char* reason,bool stopGraph=true) {
    reloadRecovery.clear();
    akimboReloadProof.clear();clearAkimboPreparation(stopGraph);akimboPresses.clear();akimboReloadChain=akimboReloadNext=false;clearAkimboAction();
    hazeSkill::movement::clear();
    hazePerf::fireTiming.breakSeries();
    hazeSkill::audio::finishShot();hazeSkill::interrupt();
    clearDmrPose();
    cycleResumeRequested=false;
    if(bashReleasePending||adsBashHeld)dispatchBashInput(false);adsBashHeld=false;
    bashPending=bashReleasePending=false;bashObserve=0;
    deferredPosture.cancel();
    combat::recoil.clear();
    invalidatePrimaryInput();drawReadyRecovery.pause();postShotWait=0;
    bool was=mag.reloading; const bool wasCycle=mag.cycling; uncommitSeatedRounds(); mag.cancel();   /* R02: the seated rule below re-applies it */if(was||wasCycle)hazePartMotionBridge::stopRequested.store(true); soundPending=false; startPending=false; bumpGeneration();
    if(was)akimboSlideIn=-1;   // 5g: a cancelled reload owes no slide sound
    // step 4: the magazine was already dropped. The rounds were in it; the inventory is not touched.
    // Step 4c: "out" already left at most the chambered round; that round stays and can be fired.
    if(was&&magazineOut.out(magazineOwner(),magazineHand())&&mag.loaded>mag.chamber()){
        HAZE_DIAG_INFO("Magazine out at cancel: loaded {} -> {} (hand {})",mag.loaded,mag.chamber(),magazineHand());
        mag.loaded=mag.chamber();magazineHome()=mag;hudStockDirty=true;
    }
    // step 5: the new magazine was already seated. Round chambered: capacity + 1. Empty gun: a full
    // magazine, and the charging handle / bolt is owed unless it was already pulled.
    if(was&&!wasCycle&&reloadSeated&&reloadKind!=hazeChamber::Reload::normal){
        const auto r=hazeChamber::afterSeatedCancel(reloadKind,reloadCharged,mag.capacity,hazeAkimbo::available(stock(),akimboOtherLoaded()),mag.chamber());
        HAZE_DIAG_INFO("Seated magazine at cancel: loaded {} -> {} owed={}",mag.loaded,r.loaded,r.owed);
        mag.loaded=r.loaded;mag.needsCycle=r.owed;mag.cycleBlocked=r.owed;magazineHome()=mag;hudStockDirty=true;
    }
    if(was&&shellChargePending&&mag.loaded>0){mag.needsCycle=true;mag.cycleBlocked=true;HAZE_DIAG_INFO("M1014 charging handle owed after a cancelled load");}
    // PHASE afterload|always - a cancelled tube load that inserted a round owes the close action like a
    // completed one (finishShellLoading); a cancelled close cycle that is still owed keeps its afterload phase for the retry.
    if(was&&!wasCycle&&gun&&hazePacks::afterLoadAlways(activeIndex)&&hazePacks::afterLoadPhase(activeIndex)&&mag.loaded>0&&
       shellLoadedAtStart>=0&&mag.loaded>shellLoadedAtStart){
        mag.needsCycle=mag.cycleBlocked=true;mag.afterLoadOwed=true;   // on the magazine
        HAZE_DIAG_INFO("Tube afterload owed after a cancelled shell load loaded={} (start {})",mag.loaded,shellLoadedAtStart);}
    if(wasCycle&&mag.needsCycle&&afterLoadCycleActive){mag.afterLoadOwed=true;HAZE_DIAG_INFO("Tube afterload close cancelled - kept owed with its phase");}
    if(was||wasCycle){afterLoadCycleActive=0;shellLoadedAtStart=-1;}
    reloadKind=hazeChamber::Reload::normal;reloadSeated=reloadCharged=reloadTacticalClip=reloadCharge=shellChargePending=false;
    if(!was&&shellExit.active())HAZE_DIAG_INFO("Shotgun exit blend ended by cancel: {} loaded={} needsCycle={}",reason,mag.loaded,mag.needsCycle);   // 5c diagnosis
    shellReload.cancel();shellFeed.clear();shellExit.clear();shotgunPumps[activeIndex].cancel();
    shellClip={};pumpClip={};shellEndPending=pumpEndPending=shellInsertPending=false;
    shellStarting=shellStartEndPending=shellHudCompleting=shellAfterPump=false;
    stopSound(); // Also stop a sound tail after the state machine has completed.
    settleArmed(true);   // B1: a claimed fallback shot is in flight (authorized); an unclaimed one is revoked
    mag.invalidateUnstarted(); armed=false; reloadRequested=false;
    dryFire.clear();if(dryHandle.IsValid())dryHandle.Stop();
    if(reloadGlobal) reloadGlobal->value=0;
    if(was) {
        if(stopGraph&&player()) {
            // CrossBow_ReloadState has a reloadStop -> Ready transition, NOT
            // attackStop. Cancel the magazine first so this cannot grant rounds.
            player()->NotifyAnimationGraph("reloadStop");
            player()->NotifyAnimationGraph("attackStop");
        }
        HAZE_DIAG_INFO("reload cancelled: {}; loaded={}",reason,mag.loaded);
    }
}
void manualReloadPress(){
    requireMain("manualReloadPress");
    cancelAds(); // Includes a suspended cycle-return intent in either key route.
    if(ufg::cancelOnReloadPress(mag.reloading,shellExit.active(),akimboReloadChain)){
        // The same common exit used by a fresh ADS press preserves proved
        // rounds / pump and bolt obligations, then retires all delayed proof.
        mag.cycleBlocked=mag.needsCycle;cancel("reload key interruption");hudStockDirty=true;
    }else{
        reloadRequested=true;cycleResumeRequested=false;
        if(mag.needsCycle)HAZE_DIAG_INFO("Reload key requests magazine reload while bolt required loaded={}",mag.loaded);
    }
}
// Main-thread input interception: only a new off-hand gesture during our reload.
bool interruptBash(RE::ButtonEvent* b){
 std::scoped_lock guard(lock);
 auto key=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
 if(swallowedBash.contains(key)){if(b->IsUp())swallowedBash.erase(key);return true;}
 if(b->QUserEvent()!="Left Attack/Block"||!b->IsDown()||!ready||!valid()||!mag.reloading||dodging())return false;
 swallowedBash.insert(key);
 bashDevice=b->GetDevice();bashKey=b->GetIDCode();
 mag.cycleBlocked=mag.needsCycle;
 cancel("right-click bash");held=false;
 // Give the graph one player update to apply reloadStop, then deliver a normal
 // off-hand gesture. No artificial 40ms delay and no unrelated RightInterrupt.
 bashPending=true;bashGraphReady=false;bashReleasePending=false;bashWait=0;bashEpoch=generation;hudStockDirty=true;
 HAZE_DIAG_INFO("Reload interrupt: reload graph exit requested; loaded={} needsCycle={} attackState={}",mag.loaded,mag.needsCycle,static_cast<unsigned>(player()->GetAttackState()));
 return true;
}
bool interceptCycleAim(RE::ButtonEvent* b){
 std::scoped_lock guard(lock);
 auto key=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
 if(swallowedCycle.contains(key)){if(b->IsUp())swallowedCycle.erase(key);return true;}
 if(b->QUserEvent()!="Right Attack/Block")return false;
 if(!ufg::resumeBoltClick(b->IsDown(),true,cyclingWeapon(),
       ready&&valid()&&validAmmo()&&!dodging()&&!mag.fault,
       mag.pending||mag.reloading||bashPending||player()->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash,
       mag.needsCycle,mag.cycleBlocked))return false;
 // The existing event sink still observes this edge and requests the bolt.
 // Suppress only PlayerControls' aim transition for the entire consumed gesture.
 swallowedCycle.insert(key);return true;
}
bool routeAdsInput(RE::ButtonEvent* b){
 if(b->QUserEvent()=="Sprint"&&adsSprintFence){
  if(b->IsDown()||b->IsUp())adsSprintFence=false;
  else return true; // don't let a stale held sprint immediately undo ADS
 }
 const auto key=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
 if(b->IsDown()&&adsGestures.erase(key)){adsMix.release();ads.edge(false,adsMode(),false,0);}
 if(adsGestures.contains(key)){
   if(b->IsUp()){adsGestures.erase(key);adsMix.release();ads.edge(false,adsMode(),false,0);if(adsMode()==hazeADS::Mode::hold)adsSprintEntry.clear();publishAds();}
  return true;
 }
 if(b->QUserEvent()=="Left Attack/Block"&&b->IsDown()&&adsContext()&&fullyDrawn()){
  adsGestures.insert(key);hazeHardware::captureAds(key);offhandHeld=false;
   if(adsMode()==hazeADS::Mode::toggle&&(adsSprintEntry.weapon||adsCycleReturn.weapon)){
    adsCycleReturn.clear();
    adsSprintEntry.clear();ads.edge(true,hazeADS::Mode::toggle,false,0);publishAds();return true;
   }
  // A fresh ADS press interrupts all reload mechanisms via their common exit.
  // cancel() retains loaded rounds and needsCycle, invalidates delayed insert/
  // completion events, and uses reloadStop to leave the native reload graph.
  if(!adsBlockedBatch&&valid()&&!dodging()&&(mag.reloading||shellExit.active())){
   mag.cycleBlocked=mag.needsCycle;cancel("ADS reload interruption");hudStockDirty=true;
  }
  // the 10 % entry rule only when ADS is off - a refused entry must not cost the sprint.
  const bool sprintEntry=!adsBlockedBatch&&(ads.active?adsEligible(true):adsEntryAllowed(true))&&player()->IsSprinting();
  if(sprintEntry){
   // Canonical engine action: synthesized Sprint-up alone does not stop it.
   if(auto controls=RE::PlayerControls::GetSingleton();controls&&controls->sprintHandler)controls->sprintHandler->SetHeldStateActive(false);
   const bool accepted=RE::SourceActionMap::DoAction(player(),RE::DEFAULT_OBJECT::kActionSprintStop);
   const bool signalled=accepted||player()->NotifyAnimationGraph("SprintStop");
   // TDM's sprint update reads this request latch independently of the
   // animation/ActorState sprint flag. Clear the request, then let the normal
   // engine stop transition clear ActorState; never fabricate that state.
   player()->GetPlayerRuntimeData().playerFlags.isSprinting=false;
   adsSprintFence=true;
   if(signalled)adsSprintEntry.request(gun->GetFormID());
   HAZE_DIAG_INFO("ADS SprintStop accepted={} signalled={} waitingForEngine={}",accepted,signalled,player()->IsSprinting());
  }
  // (견착/ADS 혼용): in third person the press waits 0.25 s for the tap / hold decision (updateAds);
  // sprint-stop above still runs, the decision itself waits for ordinary eligibility.
  if(shoulderMixPress()){
   adsSprintEntry.clear();ads.down=true;
   if(!adsBlockedBatch)adsMix.press(gun->GetFormID());
   publishAds();return true;
  }
  // R01: pressed while this gun's DRAWSETTLE draw is still owed - remembered for this weapon / equip serial
  // (a second toggle-mode press during the wait withdraws it).
  if(!adsBlockedBatch&&drawSettle.blocks()&&!ads.active){
   if(adsMode()==hazeADS::Mode::toggle&&adsDrawWaitWeapon)adsDrawWaitWeapon=0;
   else {adsDrawWaitWeapon=gun->GetFormID();adsDrawWaitSerial=equipSerial.load(std::memory_order_acquire);}
  }
  // entry needs 10% stamina. an exit press with ADS on is never refused by it (user exit counts).
  ads.edge(true,adsMode(),!adsBlockedBatch&&(ads.active?adsEligible():adsEntryAllowed()),gun->GetFormID());
  publishAds();return true;
 }
 const bool melee=mcm::meleeKey&&hazeHardware::macro(b)==mcm::meleeKey;
 if(melee&&b->IsUp()){
  const bool owned=adsBashHeld||swallowedBash.contains(key);
  adsBashHeld=false;offhandHeld=false;swallowedBash.erase(key);
  if(owned&&!bashPending)dispatchBashInput(false);
  return owned;
 }
 if(!melee||!adsContext()||!fullyDrawn())return false;
 if(b->IsDown()&&valid()&&!dodging()&&!mcm::reserved(mcm::meleeKey)&&mcm::meleeKey!=mcm::reloadKey.load()){
  swallowedBash.erase(key);cancelAds();invalidatePrimaryInput();cancelNativePrimary();
  hazeHardware::captureBash(key);
  auto synthetic=RE::ButtonEvent::Create(b->GetDevice(),RE::BSFixedString("Left Attack/Block"),b->GetIDCode(),1.f,0.f);
  if(synthetic){
   bashDevice=b->GetDevice();bashKey=b->GetIDCode();
   if(interruptBash(synthetic)){adsBashHeld=true;}
   else adsBashHeld=dispatchBashInput(true);
   HAZE_DIAG_INFO("ADS melee input key={} delivered={} deferred={}",mcm::meleeKey,adsBashHeld,bashPending);
   offhandHeld=adsBashHeld;synthetic->~ButtonEvent();RE::free(synthetic);
  }
 }
 return true;
}
void queuePrimaryEdge(bool pressed,bool onPress);
void queueAkimboPress(hazeAkimbo::Hand hand){
 const auto eventSession=fireSession,eventEpoch=gunInputContext.epoch,eventEquip=equipSerial.load();const auto eventWeapon=gunInputContext.weapon;
 SKSE::GetTaskInterface()->AddTask([hand,eventSession,eventEpoch,eventEquip,eventWeapon]{
  std::scoped_lock guard(lock);if(!ready||!hazeSession::acceptsQueuedEvent(session,eventSession,fireSession)||equipSerial.load()!=eventEquip)return;
  observeGunInput();
  if(!akimboWeapon()||!gunInputContext.accepts(eventEpoch,eventWeapon)||!valid()||primaryBlockedBatch||mag.reloading||akimboReloadChain||dodging()||bashPending||player()->IsSprinting())return;
  const auto& target=hand==activeHand?mag:otherMagazine();
  if(target.fault||target.reloading||target.cooldown>ufg::SemiReleaseWindow)return;
  akimboPresses.press(hand);drawReadyRecovery.action();
 });
}
bool routeGunInput(RE::ButtonEvent* b){
 std::scoped_lock guard(lock);
 if(routeSightCalibration(b))return true;   // only with the calibration mode on, in first-person ADS with a pack gun
 // A configured pad reload may reuse vanilla Ready Weapon while a Haze gun
 // is drawn. The event sink owns the reload; PlayerControls must not holster.
 if(b->GetDevice()==RE::INPUT_DEVICE::kGamepad&&hazeHardware::macro(b)==mcm::reloadKey.load()&&
    ready&&session&&equipped()&&fullyDrawn()&&!blockingMenu())return true;
 static unsigned attackFamily=2;
 if(b->IsDown()&&(b->QUserEvent()=="Right Attack/Block"||b->QUserEvent()=="Left Attack/Block")){
  const auto next=hazeHardware::family(static_cast<unsigned>(b->GetDevice()));
  if(attackFamily!=2&&next!=attackFamily){
   invalidatePrimaryInput(); // Release the old ADS camera/pose before its edge is reset.
   hazeHardware::resetGestures(ads,adsGestures);adsSprintFence=false;
   hazeHardware::primaryOwner={};hazeHardware::bashOwner={};
   if(bashReleasePending||adsBashHeld)dispatchBashInput(false);
   adsBashHeld=offhandHeld=false;bashPending=bashReleasePending=false;
  }
  attackFamily=next;
 }
 const auto hardwareKey=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
 if(b->IsUp()&&physicalPrimary.down&&physicalPrimary.key==hardwareKey){
  physicalPrimary.input(hardwareKey,false,true,gunInputContext);
  held=false; // queued release still handles 1P release-to-fire; keep buffered tap
 }
 if(ready&&session&&akimboWeapon()&&equipped()&&fullyDrawn()&&
    (b->QUserEvent()=="Right Attack/Block"||b->QUserEvent()=="Left Attack/Block")){
  if(b->IsDown()&&!primaryBlockedBatch&&!blockingMenu())queueAkimboPress(b->QUserEvent()=="Right Attack/Block"?hazeAkimbo::Hand::right:hazeAkimbo::Hand::left);
  return true; // both physical buttons are native fire; no ADS, block or bow gesture
 }
 if(routeAdsInput(b))return true;
 const bool primary=b->QUserEvent()=="Right Attack/Block";
 if((primary&&b->IsDown())||(b->QUserEvent()=="Left Attack/Block"&&b->IsPressed()))discardReleasedAim();
 if(primary){
  const auto key=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
  physicalPrimary.input(key,b->IsDown(),b->IsUp(),gunInputContext);
  if(b->IsDown())hazeHardware::capturePrimary(key);
  const bool pressControlled=ufg::pressPrimaryOwned(postureClass(activeIndex),   /* the posture class */hazeADS::ordinaryView(camera()),mcm::adsEnabled,
   mcm::autoPressOwned.load()&&!heldShotgun())||   // AR / SMG owned like a DMR (MCM, default on)
   ufg::pressShotgunOwned(heldShotgun()!=nullptr||convertedShotgun(),hazeADS::ordinaryView(camera()),mcm::adsEnabled);
  if(b->IsDown()||b->IsUp())queuePrimaryEdge(b->IsDown(),pressControlled||automaticWeapon());
  const bool ownsRelease=equipped()&&gunInputContext.weapon==gun->GetFormID()&&(pressControlled||heldShotgun()||ufg::revolver(profileRow(activeIndex).id));
  const bool nativeAllowed=!pressControlled&&ufg::nativePrimaryAllowed(!primaryBlockedBatch&&!shellExit.active(),ownsRelease,mag.loaded,mag.reloading,mag.needsCycle,mag.fault);
  const bool suppress=ufg::routePrimaryGesture(nativePrimary,swallowedCycle,key,b->IsDown(),b->IsUp(),gunInputContext,nativeAllowed,ownsRelease);
  if(suppress){cancelNativePrimary();return true;}
 }
 if(interruptBash(b)||interceptCycleAim(b))return true;
 if(primary&&b->IsDown())nativePrimary.nativeDown();
 return false;
}
void interruptReload(const char* reason){
 hazeSkill::interrupt();
 if(!mag.reloading&&!shellExit.active())return;
 mag.cycleBlocked=mag.needsCycle;
 cancel(reason,false);held=false;hudStockDirty=true;
}
void fail(const char* reason) {
    cancel(reason);mag.fault=true;
    SKSE::log::error("FAULT: {}",reason);notify("UFG Native stopped; see UFGNative.log");
}
