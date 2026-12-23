class Events final : public RE::BSTEventSink<RE::InputEvent*>, public RE::BSTEventSink<RE::BSAnimationGraphEvent>, public RE::BSTEventSink<RE::TESEquipEvent>, public RE::BSTEventSink<RE::MenuOpenCloseEvent>, public RE::BSTEventSink<RE::TESContainerChangedEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* e, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override {
        if(e&&(e->oldContainer==0x14||e->newContainer==0x14)){hudStockDirty=true;hazeCarry::inventoryChanged(e->baseObj);hazeIEDVisuals::inventoryChanged(e->baseObj);}
        if(e&&e->oldContainer==0x14)hazeAmmoDisplay::playerRemoved(e->baseObj);   // equipped Haze ammo all handed away
        if(e)ballistics::corpse::containerChanged(*e);   // corpse-round event line
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
        if(e&&!e->opening&&e->menuName==RE::JournalMenu::MENU_NAME){
            hazePerkResetUI::invalidate();
            SKSE::GetTaskInterface()->AddTask([]{std::scoped_lock guard(lock);const hazeIni::Scope iniOnce;refreshReticleSettings("MCM/Journal closed");hazeAimLock::readSettings();applyAdsCamera();});
        }
        if(e)hazePerkResetUI::observeMenu(e->menuName,e->opening);
        // Observe the opening without carrying the skill mutex into Main's lock.
        if(e)hazeSkill::observeMenuEvent(e->menuName,e->opening);
        // (1.0): favourites and instances change inside a menu - look again when it closes; overlays that never change them
        // (they open and close all the time) start nothing. Looted items come through the container events as before.
        if(e&&!e->opening&&e->menuName!=RE::HUDMenu::MENU_NAME&&e->menuName!=RE::CursorMenu::MENU_NAME&&e->menuName!=RE::FaderMenu::MENU_NAME&&e->menuName!="LootMenu"){hazeCarry::dirty=true;hazeIEDVisuals::dirty=true;}
        // Passive overlays (including LootMenu) are not a gameplay interruption.
        // Actual blocking menus retain the old input/ADS cleanup path.
        if(e&&e->opening)onMain([]{std::scoped_lock guard(lock);if(blockingMenu()){hazeScopeHide::restore();cancelAds();discardReleasedAim();hud::hide();invalidatePrimaryInput();drawReadyRecovery.pause();offhandHeld=false;deferredPosture.cancel();hazeActionHUD::release();}});
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* events, RE::BSTEventSource<RE::InputEvent*>*) override {
        if(!events)return RE::BSEventNotifyControl::kContinue;
        // the only sink that takes the main lock in place; input is delivered on the main thread. Its
        // registration no longer happens under the main lock, so even an off-main delivery would only wait, not cycle.
        // a loading-screen batch (another thread, no firing session: main menu, pre-load, load) has nothing to apply -
        // it no longer takes the main lock (it waited there behind the load callbacks) or logs a warning per batch; it is
        // counted (reportOffMainInput). With a session live an off-main batch keeps the old path and its warning.
        std::optional<OffMainInputActive> offMainActive;   // S1 (test builds)
        if(!onMainThread()&&expectedMainThread()){
            if(!sessionPub.load(std::memory_order_acquire)){
                if(offMainInputSkipped.fetch_add(1,std::memory_order_relaxed)==0)offMainInputThread.store(GetCurrentThreadId(),std::memory_order_relaxed);
                return RE::BSEventNotifyControl::kContinue;
            }
            offMainInputLive.fetch_add(1,std::memory_order_relaxed);offMainInputLiveThread.store(GetCurrentThreadId(),std::memory_order_relaxed);
            if(hazeDiagOn()){offMainActive.emplace();if(playerUpdateRunning.load(std::memory_order_acquire))offMainInputOverlap.fetch_add(1,std::memory_order_relaxed);}   // S1
            requireMain("input event");
        }
        std::uint64_t eventSession,eventInputEpoch;RE::FormID eventWeapon;bool cancelInputBatch=false,allowAttackInput=false;
        {std::scoped_lock guard(lock);if(!ready||!session)return RE::BSEventNotifyControl::kContinue;
            observeGunInput();
            // This sink may run before OR after PlayerControls. Its raw events
            // have been restored after routing. Resolve Ready Weapon again so
            // even fresh down/up in that same batch cannot re-arm our Trigger
            // if the native Ready request leaves the engine Drawn for a frame.
            allowAttackInput=!paused()&&!blockingMenu();
            cancelInputBatch=gunInputContext.weapon&&fullyDrawn()&&allowAttackInput&&mcm::readyWeaponBatch(*events);
            if(cancelInputBatch){invalidatePrimaryInput();drawReadyRecovery.pause();}
            eventSession=fireSession;eventInputEpoch=gunInputContext.epoch;eventWeapon=gunInputContext.weapon;}
        for(auto e=*events;e;e=e->next) {
            auto b=e->AsButtonEvent();if(!b)continue;
            bool attack=b->QUserEvent()=="Right Attack/Block";
            if(attack&&(!allowAttackInput||cancelInputBatch))continue;
            const bool offhand=b->QUserEvent()=="Left Attack/Block";
            if((attack||offhand)&&allowAttackInput){
                std::scoped_lock guard(lock);
                // PlayerControls routing cancels the prior release before its
                // down. Do not repeat it here: this sink can run after a same-
                // batch down/up has already armed that NEW release's lease.
                if(offhand&&!akimboWeapon()&&(b->IsDown()||b->IsUp()))offhandHeld=!adsContext()&&b->IsPressed();
                if(b->IsPressed()&&!blockingMenu())drawReadyRecovery.pause();
            }
            if(attack)continue; // primary edges are captured only by PlayerControls routing
            bool v=hazeHardware::macro(b)==mcm::reloadKey.load()&&b->IsDown()&&!mcm::reserved(mcm::reloadKey.load(),mcm::swapped||hazeHardware::gamepadKey(mcm::reloadKey.load()));
            bool status=mcm::statusKey.load()&&hazeHardware::macro(b)==mcm::statusKey.load()&&b->IsDown()&&!mcm::reserved(mcm::statusKey.load());
            if(!attack&&!v&&!status)continue;
            SKSE::GetTaskInterface()->AddTask([v,status,eventSession,eventInputEpoch,eventWeapon,eventEquip=equipSerial.load()] {
                std::scoped_lock guard(lock);
                if(!ready||!hazeSession::acceptsQueuedEvent(session,eventSession,fireSession)||!player())return;
                observeGunInput();
                if(paused()||!equipped())return;
                if(v&&!blockingMenu()&&equipSerial.load()==eventEquip&&gunInputContext.accepts(eventInputEpoch,eventWeapon)){
                    manualReloadPress();
                }if(status&&!blockingMenu())report();
            });
        }
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*) override {
        if(!e||e->actor.get()!=player())return RE::BSEventNotifyControl::kContinue;
        // a script can equip on a VM thread. Off the main thread only the equip serial moves now
        // (queued input edges check it); the rest runs on the main thread exactly as before.
        const bool weapon=[&]{auto changed=RE::TESForm::LookupByID(e->baseObject);return changed&&changed->As<RE::TESObjectWEAP>();}();
        if(weapon)hazeModRuntime::epoch.fetch_add(1);   // same-FormID gun A -> B = a new stamp
        hazeThreadProbe::sample(hazeThreadProbe::equipEvent);   // delivering thread (diagnostic)
        const bool deferred=!onMainThread();
        if(weapon&&deferred)equipSerial.fetch_add(1);
        // the firing session this event was received in. A deferred event that reaches the
        // main thread after a load/new game boundary belongs to the old session and is dropped there.
        const auto receivedSession=sessionPub.load(std::memory_order_acquire);
        onMain([base=e->baseObject,equippedNow=e->equipped,weapon,deferred,receivedSession]{equipChanged(base,equippedNow,weapon,deferred,receivedSession);});
        return RE::BSEventNotifyControl::kContinue;
    }
    static void equipChanged(RE::FormID baseObject,bool equippedNow,bool weapon,bool deferred,std::uint64_t receivedSession){
        requireMain("equipChanged");
        std::scoped_lock eventGuard(lock);
        if(deferred&&!hazeGraphEpoch::sessionCurrent(receivedSession,session?fireSession:0))return;   // (C12-H02)
        if(ready&&session) {
            hazeCarry::dirty=true;
            bool removed=gun&&baseObject==gun->GetFormID()&&!equippedNow;
            auto requested=equippedNow?baseObject:0;
            auto removedForm=equippedNow?0:baseObject;
            if(weapon){
                ++akimboAbilityEquipRevision;
                // Invalidate synchronously: queued mouse tasks must not outlive
                // the equipment transition, even when re-equipping one gun.
                invalidatePrimaryInput();drawReadyRecovery.reset();
            }
            const bool hazeWeapon=weapon&&std::any_of(guns.begin(),guns.end(),[baseObject](const auto candidate){
                return candidate&&candidate->GetFormID()==baseObject;
            });
            const auto trace=hazeWeapon?hazePerf::armEquipTrace():0;
            const auto queued=hazePerf::equipTraceNow(trace);
            SKSE::GetTaskInterface()->AddTask([removed,requested,removedForm,eventSession=fireSession,trace,queued] {
                hazePerf::EquipTaskSample sample(trace,requested?requested:removedForm,requested!=0,queued);
                std::scoped_lock guard(lock);
                sample.lockMs=hazePerf::equipTraceMs(sample.start);
                if(!ready||!hazeSession::acceptsQueuedEvent(session,eventSession,fireSession)||!player())return;
                const auto at=hazePerf::equipTraceNow(trace);
                hazeModRuntime::refresh(); // which (modified) instance is now in the right hand
                sample.refreshMs=hazePerf::equipTraceMs(at);
                graphBound=false;combat::enforcePlayer();
                if(removedForm)settleArmed(true);   // before unequip trims the magazine
                if(removedForm)for(std::size_t i=0;i<guns.size();++i)if(guns[i]&&guns[i]->GetFormID()==removedForm){
                    if(i==activeIndex){mag.unequip();hudStockDirty=true;}else ledger[i].unequip();break;
                }
                if(removed||!equipped()||!validAmmo())cancel("equipment changed");
                if(ready&&session&&requested)for(auto candidate:guns)if(candidate&&candidate->GetFormID()==requested){autoAmmoRequest=requested;break;}
            });
        }
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::BSAnimationGraphEvent* e, RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override {
        if(!e)return RE::BSEventNotifyControl::kContinue;
        std::string tag=e->tag.c_str();
        std::transform(tag.begin(),tag.end(),tag.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        // (2c): graph jobs may deliver this off the main thread. Only the tag and the holder identity are
        // copied there; every state check and change runs on the main thread. Inline delivery (e.g. from our own
        // NotifyAnimationGraph on the main thread) keeps the old synchronous order.
        hazeThreadProbe::sample(hazeThreadProbe::graphEvent);   // delivering thread (diagnostic)
        const bool holderPlayer=e->holder==player(),holderNull=e->holder==nullptr;
        if(hazeDiagOn() &&holderPlayer)hazeGraphTrail::record(tag);   // (melee fence, bolt wait); test builds
        // the reload/cycle action this event belongs to, read from the atomic mirror.
        const auto received=generationPub.load(std::memory_order_acquire);
        // P5d: part motion clips (tag + payload) of the player's graph, on the main thread.
        if(holderPlayer&&hazePartMotionBridge::interesting(tag)){
            std::string payload=e->payload.c_str()?e->payload.c_str():"";
            if(onMainThread())hazePartMotionBridge::event(tag,payload);
            else SKSE::GetTaskInterface()->AddTask([tag,payload,st=hazeModRuntime::stamp(),received]{   // stale = dropped
                if(!(st==hazeModRuntime::stamp())||!currentGeneration(received)){staleEvent(tag);return;}
                hazePartMotionBridge::event(tag,payload);});
        }
        if(holderPlayer&&tag.starts_with("hazefold")){   // a clip opens / folds the held gun's stock or bipod
            std::string payload=e->payload.c_str()?e->payload.c_str():"";
            if(onMainThread())hazeModRuntime::foldEvent(tag,payload);
            else SKSE::GetTaskInterface()->AddTask([tag,payload,st=hazeModRuntime::stamp(),received]{   // not on another gun / session / action
                if(!(st==hazeModRuntime::stamp())||!currentGeneration(received)){staleEvent(tag);return;}
                hazeModRuntime::foldEvent(tag,payload);});
        }
        if(onMainThread())graphEvent(tag,holderPlayer,holderNull,false,received);
        else SKSE::GetTaskInterface()->AddTask([tag,holderPlayer,holderNull,received]{graphEvent(tag,holderPlayer,holderNull,true,received);});
        return RE::BSEventNotifyControl::kContinue;
    }
    // the reload / cycle action a deferred event belongs to is still the current one.
    static bool currentGeneration(std::uint64_t received){std::scoped_lock guard(lock);return hazeGraphEpoch::current(received,generation);}
    static void staleEvent(const std::string& tag){static unsigned n=0;if(n++<16)HAZE_DIAG_INFO("Graph event {} dropped: held gun / session / action changed before it ran",tag);}
    // deferred=true: already running as a main-thread task, so the follow-up work runs now instead of one more frame later.
    template<class F> static void followUp(bool deferred,F&& f){if(deferred)f();else SKSE::GetTaskInterface()->AddTask(std::function<void()>(std::forward<F>(f)));}
    static void graphEvent(std::string tag,bool holderPlayer,bool holderNull,bool deferred,std::uint64_t received){
        requireMain("graphEvent");
        // A deferred event whose action was cancelled/replaced (cancel, new reload or cycle, load) is stale: drop it
        // before any state check or change. Inline delivery is current by construction.
        if(deferred){std::scoped_lock guard(lock);if(!hazeGraphEpoch::current(received,generation))return;}
        const bool mine=holderPlayer||holderNull;
        // (conditional): every locked section below re-checks the generation before it reads
        // or changes reload state, so the event stays bound to its action even if a load could ever run between sections.
        auto stale=[&]{return deferred&&!hazeGraphEpoch::current(received,generation);};
        // step 5: the new magazine is seated / the charging handle has been pulled (every split gun, any view).
        if(tag=="hazemagvisualin"||tag=="hazechargedone"){
            std::scoped_lock guard(lock);
            if(!stale()&&holderPlayer&&ready&&session&&mag.reloading&&!mag.cycling&&!startPending&&camera()==reloadCamera){
                if(tag=="hazechargedone")reloadCharged=true;else {reloadSeated=true;commitSeatedRounds();   // R02
                    // a look whose empty reload clip charges the gun itself (charge_in_reload) - charged once seated.
                    if(reloadKind==hazeChamber::Reload::empty&&gun&&hazeModRuntime::activeFor(gun).chargeInReload)reloadCharged=true;}
            }
        }
        if(tag=="hazechargedone"){std::scoped_lock guard(lock);if(!stale()&&holderPlayer&&mag.reloading)akimboSlideClosed=true;return;}   // V5: the hand let the slide go (also in a separate charge)
        if(tag=="hazedrawsettled"){std::scoped_lock guard(lock);   // H01; R01: logged where it is received
            if(holderPlayer&&ready&&session&&gun){
                const bool waiting=drawSettle.blocks();const double waited=drawSettle.waited;
                const bool accepted=drawSettle.marker(gun->GetFormID(),equipSerial.load(std::memory_order_acquire));
                static unsigned logs=0;
                if(logs++<32)HAZE_DIAG_INFO("Draw settle marker: weapon={:08X} serial={} epoch={} view={} waiting={} accepted={} waited={:.3f}s",
                    gun->GetFormID(),equipSerial.load(std::memory_order_acquire),gunInputContext.epoch,camera(),waiting,accepted&&waiting,waited);
            }
            return;}
        // 5f: the charging handle / slide is pulled now (full empty reload or the Charge clip).
        if(tag=="hazechargesound"){
            std::scoped_lock guard(lock);
            if(!stale()&&holderPlayer&&ready&&session&&mag.reloading&&!startPending&&camera()==reloadCamera)
                {if(!packQuiet(hazePack::common::charge))playActionSound(chamberTraits(activeIndex).slide?slideSound:chargeHandleSound);}
            return;
        }
        // R03: hand markers 1-99 (HazeMagVisualHand<N>; two digits for pack seat poses)
        const auto digit=[&](std::size_t i){return tag[i]>='0'&&tag[i]<='9';};
        const bool handMarker=tag.starts_with("hazemagvisualhand")&&(tag.size()==17||(tag.size()==18&&tag[17]>='1'&&tag[17]<='9')||
            (tag.size()==19&&tag[17]>='1'&&tag[17]<='9'&&digit(18)));
        if(tag=="hazemagvisualout"||handMarker||tag=="hazemagvisualin"){
            std::scoped_lock guard(lock);
            // first person (camera 0) as well as third person (9); the view must still be the one the reload started in.
            if(!stale()&&holderPlayer&&ready&&session&&mag.reloading&&!mag.cycling&&!startPending&&
                hazeMagazineVisual::viewSupported(reloadCamera)&&camera()==reloadCamera&&hazeMagazineVisual::markers(gun)&&equipped()){   /* part-motion magazines too */
                const bool alreadyOut=magazineOut.out(magazineOwner(),magazineHand());
                magazineVisualSequence.mark(generation,tag=="hazemagvisualout"?hazeMagazineVisual::Mark::out:
                    handMarker?hazeMagazineVisual::Mark::hand:hazeMagazineVisual::Mark::in,
                    handMarker&&tag.size()==18?static_cast<std::uint8_t>(tag[17]-'0'):handMarker&&tag.size()==19?static_cast<std::uint8_t>((tag[17]-'0')*10+(tag[18]-'0')):std::uint8_t{0},!alreadyOut);
                if(handMarker&&alreadyOut)magDropHandGeneration=generation;   // the new magazine is in the hand
                // Step 4: from "out" until "in" (or completion) this hand has no magazine; a cancel in between leaves 0 rounds.
                if(tag=="hazemagvisualout"){
                    magazineOut.set(magazineOwner(),magazineHand());
                    if(!alreadyOut&&!packQuiet(hazePack::common::magout))playActionSound(magazineRemoveSound);   // 5f: a magazine actually leaves
                    // step 4b: the rounds leave with the magazine. Only a completed reload fills it
                    // again, so a cancel after the new magazine is seated still leaves 0. The inventory is not touched.
                    // Step 4c: a closed-bolt gun keeps its chambered round.
                    const int kept=hazeChamber::afterMagazineOut(mag.loaded,mag.chamber(),mag.needsCycle);
                    if(mag.loaded>kept){
                        HAZE_DIAG_INFO("Magazine out: loaded {} -> {} until the reload completes (hand {})",mag.loaded,kept,magazineHand());
                        mag.loaded=kept;magazineHome()=mag;hudStockDirty=true;
                    }
                }
                else if(tag=="hazemagvisualin"){
                    magazineOut.clear(magazineOwner(),magazineHand());if(!packQuiet(hazePack::common::magin))playActionSound(magazineInsertSound);   // 5f
                    if(akimboWeapon()&&reloadChamberEmpty)akimboSlideIn=akimboSlideDelay;   // 5g: no slide motion, the sound follows the insert
                }
            }
            return;
        }
        if(tag=="hazecasingcycle_fp"||tag=="hazecasingcycle_tp"){
            std::scoped_lock guard(lock);
            if(stale()||!holderPlayer||!ready||!session||!mag.reloading||!mag.cycling||startPending)return;
            const hazeCasing::CycleContext context{true,holderPlayer,ready,session,hazeCasing::settings.enabled,
                mag.reloading,mag.cycling,startPending,valid()&&workingMagazineEquipped(),validAmmo(),
                player()->IsSneaking()==reloadSneak,camera(),reloadCamera,casingTiming()};
            if(hazeCasing::acceptCycleEvent(tag,context)){
                // Visual receipt only. Clearing the retained case makes the existing
                // completion fallback and cancel/replay unable to eject it twice.
                hazeCasing::pending.release(casingOwner(),hazeCasing::model(effectiveAmmo(activeIndex)),hazeCasing::Timing::cycle,true);
            }
            return;
        }
        if(tag=="hazecasingunload_fp"||tag=="hazecasingunload_tp"){
            std::scoped_lock guard(lock);
            if(!stale()&&holderPlayer&&ready&&session&&hazeCasing::settings.enabled&&
               mag.reloading&&!mag.cycling&&!startPending&&shellStarting&&shellReload.active()&&
               valid()&&validAmmo()&&hazeCasing::earlyUnload(casingTiming())&&   // break-actions too
               camera()==reloadCamera&&player()->IsSneaking()==reloadSneak&&hazeCasing::unloadEvent(tag,reloadCamera)){
                // Cosmetic queue only: no graph calls, ammunition changes, or reload completion.
                hazeCasing::pending.release(casingOwner(),hazeCasing::model(effectiveAmmo(activeIndex)),hazeCasing::Timing::reload,false);
                if(hazeDiagOn())SKSE::log::info("Casings out at the unload event {} (elapsed {:.3f})",tag,mag.elapsed);
            }
            return;
        }
        if(ufg::reloadMotionEvent(tag)&&holderPlayer){
            std::scoped_lock guard(lock);if(stale())return;
            const auto epoch=deferred?received:generation;
            // Inline graph delivery must not recursively send more graph
            // events or switch OAR globals in the middle of that graph job.
            followUp(deferred,[epoch]{
                std::scoped_lock guard(lock);if(!ready||!session||epoch!=generation)return;
                if(mag.reloading||shellExit.active()||akimboReloadChain){
                    mag.cycleBlocked=mag.needsCycle;cancel("reload interrupted by motion");hudStockDirty=true;
                }
            });
            return;
        }
        if(tag=="reloadstop"&&holderPlayer){
            std::scoped_lock guard(lock);if(stale())return;
            if(ready&&session&&mag.reloading)reloadRecovery.graphStopped(mag.elapsed,startPending);
        }
        if((tag=="beginweaponsheathe"||ufg::externalInterrupt(tag))&&mine){
            std::scoped_lock guard(lock);if(stale())return;
            struct Scope{Scope(){graphCallback=true;}~Scope(){graphCallback=false;}} callback;
            if(ready&&session){akimboPresses.clear();invalidatePrimaryInput();drawReadyRecovery.pause();clearDmrPose();}
        }
        if(const auto event=hazeAkimbo::readyEvent(tag);event&&holderPlayer){
            std::scoped_lock guard(lock);if(stale())return;
            if(!ready||!session||!akimboWeapon()||!valid()||!validAmmo()||mag.pending||mag.reloading||camera()!=event->view)return;
            akimboPreparation.ack(*event,akimboPreparationContext());return;
        }
        if((tag=="attackwinstart"||tag=="attackstop")&&holderPlayer){
            std::scoped_lock guard(lock);if(stale())return;
            if(akimboWeapon())akimboPreparation.window(akimboPreparationContext());
        }
        if(tag=="attackstop"&&mine){
            std::scoped_lock guard(lock);
            if(stale()){if(hazeDiagOn())if(boltWaitArmed)SKSE::log::info("Bolt wait: attackStop dropped (stale graph epoch)");return;}
            if(hazeDiagOn())if(boltWaitArmed&&!(ready&&session&&mag.needsCycle&&!mag.reloading))
                HAZE_DIAG_INFO("Bolt wait: attackStop ignored ready={} session={} needsCycle={} reloading={}",ready,session,mag.needsCycle,mag.reloading);
            // Ready state's outgoing notification, not our NotifyAnimationGraph request.
            if(bashPending)bashGraphReady=true;
            lastPlayerAttackStop=hazeGraphTrail::now();   // the arming may come after this exit
            // the reload blend has left ReloadState - the owed bolt / Charge may start on the next update.
            if(boltWaitArmed&&ready&&session&&mag.needsCycle&&!mag.reloading){
                if(hazeDiagOn())SKSE::log::info("{} is worked after {:.2f} s (state exit) graph [{}]",boltWaitKind,boltWaitElapsed,hazeGraphTrail::dump(.8));
                boltWaitArmed=false;postShotWait=boltWaitSameClip?sameClipBlendWait:0;
            }
        }
        if((tag=="bashstart"||tag=="bashrelease"||tag=="bashstop")&&mine) {
            std::scoped_lock guard(lock);if(stale())return;
            if(bashPending||bashObserve>0)HAZE_DIAG_INFO("Reload interrupt: observed graph event={}",tag);
        }
        if(const auto feed=hazeShotgun::parseFeedEvent(tag)){
            std::scoped_lock guard(lock);if(stale())return;
            if(!holderPlayer||!shellWeapon()||!shellReload.active()||!shellStarting||startPending)return;
            const auto epoch=deferred?received:generation;const auto owner=shellReload.token();const auto proof=*feed;
            followUp(deferred,[epoch,owner,proof]{
                std::scoped_lock guard(lock);
                if(!session||generation!=epoch||!shellStarting||!mag.reloading||startPending||
                   !shellReload.active()||owner!=shellReload.token()||!valid()||!validAmmo()||
                   camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)return;
                if(shellFeed.record(proof,shotgunContext().view)){
                    HAZE_DIAG_INFO("Shotgun feed proof insert={} ordinal={} elapsed={:.3f}",proof.insert,proof.ordinal,mag.elapsed);
                    tryCompleteReload();
                }
            });
            return;
        }
        const auto shotgunEvent=hazeShotgun::parseEvent(tag);
        if(shotgunEvent&&shotgunEvent->kind==hazeShotgun::EventKind::PumpDone){
            std::scoped_lock guard(lock);if(stale())return;
            // A non-player graph or the inactive perspective must not insert twice.
            if(!holderPlayer||!dedicatedShotgunReload()||!mag.reloading||startPending)return;
            const auto event=*shotgunEvent;
            if(!hazeShotgun::matchesPhase(event,shotgunContext().view,shellStarting,mag.cycling,shellClip.cycle))return;
            HAZE_DIAG_INFO("Shotgun animation proof event={} phase={} step={} elapsed={:.3f}",tag,shellStarting?3:mag.cycling?2:1,shellClip.cycle,mag.elapsed);
            const auto epoch=deferred?received:generation;const auto pump=pumpClip;
            followUp(deferred,[event,epoch,pump]{
                std::scoped_lock guard(lock);
                if(!session||epoch!=generation||!dedicatedShotgunReload()||!mag.reloading||startPending||
                   !valid()||!validAmmo()||camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)return;
                if(!hazeShotgun::matchesPhase(event,shotgunContext().view,shellStarting,mag.cycling,shellClip.cycle))return;
                if(mag.cycling&&pump==pumpClip)pumpEndPending=true;
                tryCompleteReload();
            });
            return;
        }
        if(const auto proofEvent=hazeAkimbo::reloadEvent(tag)){
            std::scoped_lock guard(lock);if(stale())return;
            if(akimboWeapon()&&hazeAkimbo::ordinaryView(reloadCamera)){
                const auto epoch=deferred?received:generation;
                followUp(deferred,[event=*proofEvent,epoch,holderPlayer]{
                    std::scoped_lock guard(lock);
                    if(!session||epoch!=generation||!akimboWeapon()||!hazeAkimbo::ordinaryView(reloadCamera))return;
                    const bool allowed=ready&&mag.reloading&&!mag.cycling&&valid()&&validAmmo()&&
                        camera()==reloadCamera&&player()->IsSneaking()==reloadSneak;
                    if(!akimboReloadProof.record(event,akimboReloadContext(),holderPlayer,startPending,allowed))return;
                    mag.attached=akimboReloadProof.attached;mag.ended=akimboReloadProof.done;
                    // Exactly one line per accepted attachment/done, not every
                    // generic engine exit or duplicate graph notification.
                    HAZE_DIAG_INFO("Akimbo reload proof hand={} event={} generation={} elapsed={:.3f} attach={} done={} minimum={:.3f}",
                        static_cast<unsigned>(activeHand),event==hazeAkimbo::ReloadEvent::attach?"arrowAttach":"handDone",epoch,mag.elapsed,mag.attached,mag.ended,mag.minimum);
                    tryCompleteReload();
                });
                return; // generic engine reloadStop never proves this new pair in either view
            }
        }
        if(tag!="arrowattach"&&tag!="reloadstop"&&!ufg::externalInterrupt(tag))return;
        std::uint64_t epoch; {
            std::scoped_lock guard(lock);if(stale())return;epoch=deferred?received:generation;
            if(mag.reloading)HAZE_DIAG_INFO("graph event={} holderPlayer={} holderNull={} elapsed={:.3f} attach={} end={}",tag,holderPlayer,holderNull,mag.elapsed,mag.attached,mag.ended);
        }
        if(!mine)return;
        followUp(deferred,[tag=std::move(tag),epoch] {
            std::scoped_lock guard(lock);if(!session||epoch!=generation)return;
            if(ufg::externalInterrupt(tag))clearDmrPose();
            if(!mag.reloading)return;
            if(ufg::externalInterrupt(tag)){interruptReload(tag.c_str());return;}
            if(dedicatedShotgunReload())return; // Only dedicated shell/pump proof grants shotgun state.
            if(startPending)return;
            if(tag=="staggerstart"||tag=="weaponsheathe"||!valid()||!validAmmo()||(camera()!=reloadCamera||player()->IsSneaking()!=reloadSneak)){cancel("animation interrupted");return;}
            if(tag=="arrowattach")mag.attached=true;
            // Latch completion after attachment; an early end event must not be lost.
            if(tag=="reloadstop"&&mag.attached)mag.ended=true;
            tryCompleteReload();
        });
    }
} events;
void bindGraph() {
    player()->RemoveAnimationGraphEventSink(&events);
    graphBound=player()->AddAnimationGraphEventSink(&events);
    HAZE_DIAG_INFO("reload graph bound={}",graphBound);
}

