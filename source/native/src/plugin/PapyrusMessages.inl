// Retired native ABI kept so an older saved MCM script remains safe.
bool boltShapeAvailable(RE::StaticFunctionTag*){return false;}
void setBoltShape(RE::StaticFunctionTag*,std::int32_t,float){}
void applyMCM(RE::StaticFunctionTag*,std::vector<float> values){
 // an unbindable reload key no longer drops the whole packet (all-zero packets are still refused below).
 if(!ufg::settingsAllZero(values)){const float asked=values.size()>10?values[10]:0.f;
  if(ufg::repairReloadKey(values,mcm::reloadKey.load()))SKSE::log::warn("MCM reload key {} cannot be bound (keyboard / gamepad only); kept key {} and applied the other settings",asked,values[10]);}
 if(!ufg::settingsReady(values)){
  const int bad=ufg::settingsRejectIndex(values);
  if(ufg::settingsAllZero(values))SKSE::log::warn("MCM packet ignored: all {} values are 0 (MCM Helper returned no settings: MCM/Config/Haze_Arsenal/config.json or settings.ini not loaded); keeping active HUD/recoil/key settings",values.size());
  else if(bad<0)SKSE::log::warn("MCM packet ignored: unsupported packet size {}; keeping active HUD/recoil/key settings",values.size());
  else SKSE::log::warn("MCM packet ignored: {} values, first invalid value[{}]={} ({}); keeping active HUD/recoil/key settings",values.size(),bad,values[static_cast<std::size_t>(bad)],ufg::settingsFieldName(bad));
  return;}
 SKSE::GetTaskInterface()->AddTask([values=std::move(values)]{
  std::scoped_lock guard(lock);
  cancelAds();
  if(adsBashHeld)dispatchBashInput(false);adsBashHeld=false;
  if(values.size()>=35)hazeADS::movementReduction.store(values[34]*.01f);
  if(values.size()>=36)mcm::adsStaminaPerSecond=values[35];
  if(values.size()>=29){mcm::adsEnabled=values[25]!=0;mcm::adsToggle=values[26]!=0;mcm::adsTimeout=values[27];mcm::meleeKey=static_cast<unsigned>(values[28]);}
  readDodgeKey();
  hud::enabled=values[0]!=0;vanillaAmmo::enabled=values[1]!=0;
  hud::right=std::clamp(values[2],0.f,70.f);hud::bottom=std::clamp(values[3],0.f,70.f);
  hud::scale=std::clamp(values[4],.6f,1.8f);hud::opacity=std::clamp(values[5],.2f,1.f);
  combat::recoilEnabled=values[6]!=0;combat::recoil.clear();
  mcm::recoilScale=std::clamp(values[7],0.f,3.f);mcm::spreadScale=std::clamp(values[8],0.f,3.f);
  const auto gameplay=hazeGameplaySettings::read(values);
  hazePrices::apply(values.size()>=14?values[12]:1.f,values.size()>=14?values[13]:1.f,gameplay.parts);
  hazeEffectsVolume::apply(gameplay.effectsPercent);
  hazeAimSpine::configure(gameplay.pitch,gameplay.pitchPercent);
  mcm::autoAmmo=values.size()>=19?values[14]!=0:true;
  mcm::allowSilverFallback=values.size()>=19?values[15]!=0:true;
  hud::visibilityMode=values.size()>=19?static_cast<int>(values[16]):0;
  adsReticles.hip={values.size()>=19?static_cast<unsigned>(values[17]):0,values.size()>=19?values[18]:1.f};
  adsReticles.aim=values.size()>=31?hazeADS::Reticle{static_cast<unsigned>(values[29]),values[30]}:adsReticles.hip;
  adsReticles.hip.color=values.size()>=34?static_cast<unsigned>(values[31]):0;
  adsReticles.aim.color=values.size()>=34?static_cast<unsigned>(values[32]):0;
  adsReticles.clearClasses();
  if(values.size()>=60)for(unsigned i=0;i<6;++i){
   adsReticles.hipStyles[i]=static_cast<int>(values[36+i]);
   adsReticles.aimStyles[i]=static_cast<int>(values[42+i]);
   adsReticles.hipScales[i]=values[48+i];
   adsReticles.aimScales[i]=values[54+i];
  }
  // A delayed VM packet must not replace newer persisted appearance choices.
  refreshReticleSettings("MCM packet");
  if(values.size()>=22){hazeActionHUD::reloadStyle=static_cast<unsigned>(values[19]);hazeActionHUD::cycleStyle=static_cast<unsigned>(values[20]);hazeActionHUD::scale=values[21];}
  if(!mcm::autoAmmo)autoAmmoRequest=0;
  hud::activity.clear();
   applyAdsCamera();
  // Menu changes cancel an in-progress reload normally, without granting rounds.
  if(mag.reloading)cancel("MCM settings changed");
  mcm::keys(values[9]!=0,static_cast<unsigned>(values[10]),0u);
  hazeCombatNotices::setEnabled(values.size()>=24?values[22]!=0:true,values.size()>=24?values[23]!=0:true,values.size()>=25?values[24]!=0:true);
  const auto requestedMelee=mcm::meleeKey;
  std::string meleeConflict;
  if(requestedMelee){
   if(requestedMelee==mcm::reloadKey.load())meleeConflict=HZT("현재 장전 키와 겹칩니다.");
   else if(requestedMelee==mcm::dodgeKey)meleeConflict=HZT("TK Dodge 회피 키와 겹칩니다.");
   else if(mcm::reserved(requestedMelee))meleeConflict=HZT("무기 꺼내기·넣기 또는 기본 게임 조작에 사용 중인 키입니다.");
   if(!meleeConflict.empty())mcm::meleeKey=0;
  }
  SKSE::log::info("ADS melee setting requested={} applied={} reason={}",requestedMelee,mcm::meleeKey,meleeConflict);
  if(auto source=SKSE::GetModCallbackEventSource()){
   SKSE::ModCallbackEvent result{RE::BSFixedString("HazeADSMeleeKeyApplied"),RE::BSFixedString(meleeConflict),static_cast<float>(requestedMelee),nullptr};
   source->SendEvent(&result);
  }
  SKSE::log::info("Third-person ADS enabled={} toggle={} timeout={} meleeKey={} dodgeKey={}",mcm::adsEnabled,mcm::adsToggle,mcm::adsTimeout,mcm::meleeKey,mcm::dodgeKey);
  hud::last.clear();hudStockDirty=true;if(!hud::enabled)hud::hide();
  refreshStatus();
  SKSE::log::info("MCM applied HUD={} scale={} recoil={} spread={} reloadKey={} statusKey={} swap={} status={}",hud::enabled,hud::scale,mcm::recoilScale.load(),mcm::spreadScale.load(),mcm::reloadKey.load(),mcm::statusKey.load(),mcm::swapped.load(),mcm::keyStatus);
 });
}
// built on the main thread (refreshStatus); the VM's Status call only copies the text.
std::string buildStatus(){
 auto draw=mcm::drawMapping();
  // the label named an old DLL (0.25.13); show the shipped release and this DLL version.
  return HZF("Haze's Arsenal 1.2.1 (Main 1.2.1) | 본체={} | HUD={} | SmoothCam={} | 탄도={}\n장전 키 코드: {} | 무기 꺼내기·넣기: {} | 진단: {}\n{}",ready,hud::available(),combat::smooth!=nullptr,ballistics::ready.load(),mcm::reloadKey.load(),draw?draw->inputKey:255,mcm::statusKey.load(),HZT(mcm::keyStatus.c_str()));
}
void refreshStatus(){auto text=buildStatus();std::scoped_lock guard(statusLock);statusText=std::move(text);}
std::string mcmStatus(RE::StaticFunctionTag*){std::scoped_lock guard(statusLock);return statusText.empty()?std::string(HZT("Haze: 준비 중")):statusText;}
void mcmReport(RE::StaticFunctionTag*){SKSE::GetTaskInterface()->AddTask([]{std::scoped_lock guard(lock);report();});}
void recoverEquippedMagazine(RE::StaticFunctionTag*,RE::TESObjectWEAP* requested){
    const auto receivedSession=sessionPub.load(std::memory_order_acquire);
    const auto receivedOwner=std::atomic_load(&hazeModRuntime::published)->id;
    onMain([requested,receivedSession,receivedOwner]{
        std::scoped_lock guard(lock);
        if(!ready||!hazeSession::acceptsQueuedEvent(session,receivedSession,fireSession)){
            SKSE::log::info("MCM magazine recovery request rejected: stale session");return;
        }
        const auto weapon=requested?requested->GetFormID():0;
        magazineRecovery.request({receivedSession,weapon,receivedOwner});
        SKSE::log::info("MCM magazine recovery requested weapon={:08X} owner={}; waiting for menus to close",weapon,receivedOwner);
    });
}
void pumpMagazineRecovery(bool menuBlocked){
    const auto request=magazineRecovery.take(menuBlocked);
    if(!request)return;
    const auto result=[&]() -> const char* {
        const auto reject=[&](const char* reason,const char* text){
            SKSE::log::info("MCM magazine recovery rejected: {} weapon={:08X} owner={} pending={} fault={}",reason,request->weapon,request->owner,mag.pending,mag.fault);
            return text;
        };
        if(!ready||!hazeSession::acceptsQueuedEvent(session,request->session,fireSession))
            return reject("stale session",nullptr);
        // The base form can match after switching between two copies of a gun.
        // Check both the queued owner and the engine's currently worn instance.
        if(!request->weapon||!equipped()||gun->GetFormID()!=request->weapon||request->owner!=activeInstance||
           hazeModRuntime::idOf(hazeModRuntime::wornList(gun))!=activeInstance)
            return reject("weapon or owner changed",HZT("헤이즈 총기를 장착한 뒤 다시 시도하세요."));
        if(mag.pending)return reject("shot pending",HZT("발사 처리가 끝난 뒤 다시 시도하세요."));
        const bool recovered=mag.recoverFault();
        const bool otherRecovered=akimboWeapon()&&otherMagazine().recoverFault();
        if(!recovered&&!otherRecovered)return reject("healthy firearm",HZT("장착 총기가 정상입니다."));
        akimboPresses.clear();akimboReloadChain=akimboReloadNext=false;clearAkimboAction();

        invalidatePrimaryInput();
        reloadRequested=soundPending=startPending=false;
        if(pumpWeapon())shotgunPumps[activeIndex].restore(hazeShotgun::ActionType::Pump,false,shotgunContext());
        if(reloadGlobal)reloadGlobal->value=0;
        bumpGeneration();
        magazineHome()=mag;
        hudStockDirty=true;
        SKSE::log::info("MCM magazine fault recovered weapon={:08X} owner={} loaded=0 inventory unchanged",gun->GetFormID(),activeInstance);
        return HZT("총기를 복구했습니다. 다시 장전하세요.");
    }();
    if(result)notify(result);
}
// (main menu stall): engine event sinks and PrismaUI views that DataLoaded used to register
// while holding the main lock. Registering an event sink takes the event source's lock; the engine holds that lock while
// it delivers an event, and a Haze sink waiting for the main lock then closed the cycle. Here: after the main lock is
// released, on the same thread, in the original order, once. Every sink object has process lifetime.
struct StartupSinks{bool bridges=false,main=false;};
void registerStartupSinks(const StartupSinks& due){
    static bool bridgesDone=false,mainDone=false;
    const bool bridges=due.bridges&&!bridgesDone,mainSinks=due.main&&!mainDone;
    if(!bridges&&!mainSinks)return;
    const auto engineMain=RE::Main::GetSingleton();
    SKSE::log::info("Startup sinks: registering outside the main lock bridges={} main={} thread={} engineMain={}",bridges,mainSinks,
        GetCurrentThreadId(),engineMain?engineMain->threadID:0u);
    hazeModUI::flushLog();
    if(bridges){bridgesDone=true;hazeLocation::registerSinks();hazeMerchant::init();hazeStory::registerSinks();hazeSupply::registerSinks();}
    if(mainSinks){
        mainDone=true;
        hazeMuzzleFx::flashScale=[](RE::TESObjectWEAP* w){return w?hazeModRuntime::activeFor(w).multiplier(hazeMods::Field::muzzleFlash):1.f;};
        hazeMuzzle::flashHookReady.store(hazeMuzzleFx::init(),std::memory_order_release);
        RE::BSInputDeviceManager::GetSingleton()->AddEventSink(&events);
        RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESEquipEvent>(&events);
        RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESContainerChangedEvent>(&events);
        RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(&events);
        hazeSkill::installEndlessDeaths();
        hud::init();hazeCombatNotices::init();hazeHitNotifications::install();hazeSkillHUD::init();hazeActionHUD::init();hazeScope::init();hazeHitMarker::init();
    }
    SKSE::log::info("Startup sinks: registered");hazeModUI::flushLog();
}

// A successful load/new-game arms one bounded intent. Retry only readiness;
// each subsystem's real initialization remains once-only.
std::uint64_t merchantStartupBoundary=0;
double sessionStartupSeconds(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
void cancelSessionStartup(std::uint64_t expected){
    std::scoped_lock guard(lock);
    if(expected&&expected!=sessionStartupBoundary.load(std::memory_order_acquire))return;
    hazeCasing::pending.clear();
    // Detach only on the engine thread, outside this lock. A delayed old-session
    // task must not erase effects belonging to a subsequently loaded game.
    if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([old=fireSession]{hazeCasing::display.retire(old);hazeMagazineDrop::display.retire(old);hazeNpcVisual::reset();});   // NPC visuals
    sessionStartup.cancel();sessionStartupBoundary.fetch_add(1,std::memory_order_acq_rel);merchantStartupBoundary=0;
    session=false;publishSession(); // Main Menu also invalidates queued same-session gameplay work.
}
bool coreRequiredFormsReady(){
    return !startupPrototypeConflict&&gun&&normalAmmo&&caliber&&reloadGlobal&&sound&&
        std::all_of(standards.begin(),standards.end(),[](auto f){return f;})&&
        std::all_of(silvers.begin(),silvers.end(),[](auto f){return f;})&&
        std::all_of(calibers.begin(),calibers.end(),[](auto f){return f;});
}
void refreshCoreRequiredForms(){
    const auto d=RE::TESDataHandler::GetSingleton();if(!d||!dataBindingsLoaded||dataSetupComplete)return;
    for(unsigned c=0;c<caliberCount;++c){
        if(!standards[c])standards[c]=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(c),plugin);
        if(!silvers[c])silvers[c]=d->LookupForm<RE::TESAmmo>(hazeAmmo::silver(c),plugin);
        if(!calibers[c])calibers[c]=d->LookupForm<RE::BGSKeyword>(hazeAmmo::keyword(c),plugin);
    }
    if(!reloadGlobal)reloadGlobal=d->LookupForm<RE::TESGlobal>(0x802,plugin);
    if(!akimboActionGlobal)akimboActionGlobal=d->LookupForm<RE::TESGlobal>(hazeAkimbo::actionLocal,plugin);
    if(!sound)sound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x831,plugin);
    normalAmmo=standards[0];activeSilver=silvers[0];caliber=calibers[0];
    for(unsigned c=0;c<caliberCount&&c<hazeNpc::standardRounds.size();++c){hazeNpc::standardRounds[c]=standards[c];hazeNpc::silverRounds[c]=silvers[c];}
    if(!ammo)ammo=normalAmmo;
    for(std::size_t i=0;i<guns.size();++i)if(!magazineAmmo[i])magazineAmmo[i]=standards[effectiveAmmo(i)];
    ready=coreRequiredFormsReady();
}
void logMissingStartupForms(){
    const auto missing=[](const char* kind,unsigned id,bool present){if(!present)SKSE::log::error("Session required form unavailable: {} local={:06X}",kind,id);};
    missing("GLOB",0x802,reloadGlobal!=nullptr);missing("SNDR",0x831,sound!=nullptr);
    for(unsigned c=0;c<caliberCount;++c){missing("AMMO",hazeAmmo::standard(c),standards[c]!=nullptr);missing("AMMO",hazeAmmo::silver(c),silvers[c]!=nullptr);missing("KYWD",hazeAmmo::keyword(c),calibers[c]!=nullptr);}
    if(!gun)SKSE::log::error("Session required forms unavailable: no Haze weapon was resolved at DataLoaded");
}
void completeDataSetup(StartupSinks& due){
    if(dataSetupComplete||!ready)return;
        // Runtime keyword assignment avoids overwriting the original ammunition record.
        for(unsigned c=0;c<caliberCount;++c){standards[c]->AddKeyword(calibers[c]);silvers[c]->AddKeyword(calibers[c]);combat::bullets.insert(standards[c]);combat::bullets.insert(silvers[c]);}
        for(std::size_t i=0;i<guns.size();++i)if(guns[i])guns[i]->AddKeyword(calibers[profileRow(i).cal]);
        due.main=true;   // input/equip/container/menu sinks, Endless Death, HUD views: after the lock
        hazeRegistry::forEachWeapon(guns,[](RE::TESObjectWEAP* g){combat::firearms.insert(g);});
        combat::bullets.insert(ammo);combat::readRegistry();for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(auto o=hazeRegistry::originalForms[hazeRegistry::extraProfiles[k]];o&&combat::firearms.contains(o))combat::firearms.insert(hazeRegistry::extraForms[k]);ballistics::init();ballistics::corpse::install();hazeSkill::init();hazePerkBodyEffects::init();hazeADS::perks::init();
        // may run on the VM thread (fallback Weapon.Fire). Reads only the published shot
        // transaction (ShotTransaction.h) and the lease under its own leaf lock; no Plugin lock or state.
        hazeAkimbo::readShot=+[]()->ufg::ShotSnapshot{
            const auto tx=shotTx.read();return ufg::currentTransaction(tx,sessionPub.load(std::memory_order_acquire))?tx:ufg::ShotSnapshot{};
        };
        ballistics::playerShotgunLaunchGate=[](RE::TESObjectWEAP* fired,RE::TESAmmo* round){
            static hazeShotgun::PlayerLaunchLease lease;
            const auto tx=shotTx.read();
            const bool eligible=fired&&round&&ufg::launchEligible(tx,sessionPub.load(std::memory_order_acquire),fired->GetFormID(),round->GetFormID(),ballistics::shotReceipt());
            // Consume the attempt even when the engine launcher returns null;
            // a late native graph event must never replay a failed shell.
            std::scoped_lock leaseGuard(launchLeaseLock);
            return lease.claim(tx.session,fired?fired->GetFormID():0,tx.token,eligible);
        };
        hazeSkill::initEffects();
        hazeSkill::installDirectDamage();hazeSkill::installThreatMagic();
        hazeSkill::movement::install();
        hazeSkill::audio::init();
        hazeSkill::storyChanged=[]{hazeStory::schedule();};
        // during a claimed shot, the rounds after it from the transaction (any thread);
        // otherwise the magazine on the main thread, and "unknown" (-1) elsewhere.
        hazeSkill::loadedRounds=[]{const int n=ufg::roundsAfterLaunch(shotTx.read(),sessionPub.load(std::memory_order_acquire));return n>=0?n:onMainThread()?mag.loaded:-1;};
        hazeSkill::quickRefill=[](RE::FormID id,int amount,std::uint32_t owner){
            const auto generation=hazeSkill::sessionGeneration;
            auto p=player();const auto selected=p?p->GetCurrentAmmo():nullptr;
            const auto ammoID=selected?selected->GetFormID():0;
            SKSE::GetTaskInterface()->AddTask([id,amount,generation,ammoID,owner]{
                std::scoped_lock guard(lock);
                if(generation!=hazeSkill::sessionGeneration||!hazeSkill::enabled()||!hazeSkill::rank(haze::marksmanship::shotgun::quickDraw)||
                   !equipped()||!ammo||ammo->GetFormID()!=ammoID||mag.pending||mag.fault||
                   !haze::marksmanship::refillOwnerMatches(id,owner,gun->GetFormID(),activeInstance,hazeModRuntime::idOf(hazeModRuntime::wornList(gun))))return;
                const auto spec=heldShotgun();   // R10: the owner check above matched the held gun
                if(!spec||spec->reload!=hazeShotgun::ReloadType::ShellByShell||!bindWorkingAmmo())return;
                // Loaded rounds remain a reservation within stock. The regular
                // confirmed-shot path consumes them once; never remove twice.
                if(mag.refillUpToCapacity(stock(),amount))hudStockDirty=true;
                // Shell clip and pump completion tokens are preserved. a pump shotgun skips its
                // owed stroke, so the next press fires (ShotgunFeedPolicy quickDrawSkipsPump).
                if(hazeShotgun::quickDrawSkipsPump(spec,mag.needsCycle,mag.cycling)){
                    mag.needsCycle=mag.cycleBlocked=false;cycleResumeRequested=false;
                    shotgunPumps[activeIndex].restore(spec->action,false,shotgunContext());hudStockDirty=true;
                    HAZE_DIAG_INFO("Quick Draw readied the pump shotgun: owed stroke skipped loaded={}",mag.loaded);
                }
                magazineHome()=mag;
            });
        };
        hazeSkill::refillLoaded=[](RE::FormID id,int amount,std::uint32_t owner){auto epoch=hazeSkill::sessionGeneration;SKSE::GetTaskInterface()->AddTask([id,amount,epoch,owner]{
            std::scoped_lock guard(lock);
            if(epoch==hazeSkill::sessionGeneration&&equipped()&&
                haze::marksmanship::refillOwnerMatches(id,owner,gun->GetFormID(),activeInstance,hazeModRuntime::idOf(hazeModRuntime::wornList(gun)))){
                if(refillBonusWeapon!=id||refillBonusInstance!=owner)refillBonus=0;
                refillBonusWeapon=id;refillBonusInstance=owner;refillBonus=std::min(mag.capacity,refillBonus+amount);
            }else HAZE_DIAG_INFO("Endless refill skipped after kill: weapon/instance/session changed, weapon={:08X} instance={}",id,owner);
        });};
        if(ballistics::silver)ballistics::silver->AddKeyword(calibers[0]);
        for(auto silver:silvers)ballistics::standardBullets.erase(silver);
        repairAmmoMaterials("data loaded");
        hazeNativeFire::init();
        ballistics::recoilCallback=[](RE::TESObjectWEAP* fired,float kick){
            // Framework HK416 already receives recoil after verified inventory consumption.
            if(std::find(guns.begin(),guns.end(),fired)!=guns.end())return;
            SKSE::GetTaskInterface()->AddTask([fired,kick]{std::scoped_lock guard(lock);auto p=player();if(session&&p&&p->GetEquippedObject(false)==fired&&p->IsWeaponDrawn()&&!blockingMenu())combat::confirmedShot(camera(),kick);});
        };
        hazeModUI::init(); // PrismaUI weapon modification window
        refreshStatus();   // HUD/notice/scope/hit marker init (PrismaUI views, menu sinks) run after the lock
        std::ifstream config("Data/SKSE/Plugins/UFGNative.ini");std::string line;
        while(std::getline(config,line)){
          if(line.starts_with("RecoilEnabled="))combat::recoilEnabled=line.substr(14)!="0";
          if(line.starts_with("RecoilDegrees=")){try{auto v=std::stof(line.substr(14));if(std::isfinite(v))combat::kickDegrees=std::clamp(v,0.0f,2.0f);}catch(const std::exception&){} }
          if(line.starts_with("RPM=")) {
            try {auto v=std::stod(line.substr(4));if(std::isfinite(v))rpm=std::clamp(v,60.0,900.0);}catch(const std::exception&){SKSE::log::warn("Invalid RPM; using default");}
        }
        }
        SKSE::log::info("Ready. targetRPM={} (VM throughput may limit actual cadence)",rpm);
    dataSetupComplete=true;
}
void startSessionOnce(bool newGame){
        // A first NewGame does not have to pass through the serialization load
        // callbacks. Zero is an invalid owner for shell/pump policy. Issue a
        // startup epoch and clear the mailbox to reject old completions.
        ++fireSession;fireCompletions.clear();hazeActionHUD::release();
        SKSE::log::info("Haze firing session begun epoch={} newGame={}",fireSession,newGame);
        repairAmmoMaterials("session loaded");hazeModRuntime::convertLegacyParts("session loaded");   /* P5a */ hazeModRuntime::normalizeDefaults("session loaded");hazeModRuntime::convertReplaced("session loaded");hazeModRuntime::refundChangedLooks("session loaded");hazeModRuntime::payOwedKits("session loaded"); if(hazePacks::replaceWarnings&&!hazePacks::replaceWarned){hazePacks::replaceWarned=true;RE::SendHUDMessage::ShowHUDMessage(HZT("Haze: 적용되지 않았거나 중복된 총기 팩 교체가 있습니다(SKSE 로그 확인)"));}    /* REPLACE */ hazeNativeFire::init();autoAmmoRequest=0;session=true;publishSession();resetGunInput();reloadRequested=false;postShotWait=0;deferredPosture.cancel();swallowedSneak.clear();swallowedBash.clear();swallowedCycle.clear();bashPending=bashReleasePending=cycleResumeRequested=false;bashObserve=0;hazeCarry::reset();hazeIEDVisuals::reset();clearDmrPose();
        hudStockDirty=true;hudClock.elapsed=.05;
        clearDmrPose();reloadGlobal->value=0;mag.cancel();bumpGeneration();
        player()->RemoveAnimationGraphEventSink(&events);graphBound=player()->AddAnimationGraphEventSink(&events);
        hazeSkill::beginIntegration();
        ballistics::installCollisionFront();
        hazeNpc::begin();hazeNpc::reloadSound=sound;hazeStory::begin(newGame);hazeSupply::begin(newGame);
        hazeEffects::begin();hazeScope::session();hazeFavoriteLooks::session();   /* review L3: PackCarry removed */ refreshReticleSettings("session loaded");
        hazeModRuntime::refreshNames();hazeModRuntime::refresh();hazeModUI::sessionStarted();
        SKSE::GetTaskInterface()->AddTask([epoch=fireSession,boundary=sessionStartupBoundary.load()]{std::scoped_lock guard(lock);if(session&&epoch==fireSession&&boundary==sessionStartupBoundary.load()){hazeLocation::observeTaskThread();hazeLocation::begin();}});
        SKSE::log::info("session ready loaded={} fault={}",mag.loaded,mag.fault);
}
void pumpSessionStartup(){
    if(!onMainThread()){
        static std::atomic_uint rejectedPumps=0;
        if(rejectedPumps.fetch_add(1,std::memory_order_relaxed)<4)
            SKSE::log::warn("Session startup pump deferred off engine main thread: current={} expected={} engineMain={} boundary={}; waiting for engine update/task",GetCurrentThreadId(),expectedMainThread(),engineMainThread(),sessionStartupBoundary.load(std::memory_order_acquire));
        return;
    }
    const auto ui=RE::UI::GetSingleton();
    if(!ui||ui->IsMenuOpen(RE::MainMenu::MENU_NAME)||ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME))return;
    StartupSinks due;
    {
        std::scoped_lock guard(lock);
        const auto boundary=sessionStartupBoundary.load(std::memory_order_acquire);
        const auto outcome=sessionStartup.poll(boundary,sessionStartupSeconds());
        if(outcome==hazeSession::StartupRetry::Poll::idle||outcome==hazeSession::StartupRetry::Poll::waiting)return;
        if(outcome==hazeSession::StartupRetry::Poll::expired){
            SKSE::log::error("Session startup retry exhausted: epoch={} attempts={} ready={} dataSetup={} player={} (merchant uses its own retry)",boundary,sessionStartup.attempts,ready,dataSetupComplete,player()!=nullptr);
            if(!ready)logMissingStartupForms();return;
        }
        // Shop initialization does not depend on every combat ammo/sound binding.
        // Missing vendor forms are owned by the merchant's bounded retry path.
        if(player()&&dataBindingsLoaded&&!startupPrototypeConflict&&merchantStartupBoundary!=boundary){
            merchantStartupBoundary=boundary;hazeMerchant::begin();
        }
        if(!ready)refreshCoreRequiredForms();
        if(ready&&!dataSetupComplete)completeDataSetup(due);
        if(!player()||!ready||!dataSetupComplete){
            if(sessionStartup.logAttempt())SKSE::log::warn("Session startup deferred: epoch={} attempt={} player={} ready={} dataBindings={} dataSetup={} prototypeConflict={}",boundary,sessionStartup.attempts,player()!=nullptr,ready,dataBindingsLoaded,dataSetupComplete,startupPrototypeConflict);
            if(sessionStartup.attempts==1&&!ready)logMissingStartupForms();
        }
    }
    // Registration takes engine source locks: never call while Main's lock is held.
    registerStartupSinks(due);
    {
        std::scoped_lock guard(lock);
        const auto currentUI=RE::UI::GetSingleton();
        if(!currentUI||currentUI->IsMenuOpen(RE::MainMenu::MENU_NAME)||currentUI->IsMenuOpen(RE::LoadingMenu::MENU_NAME))return;
        if(player()&&ready&&dataSetupComplete&&sessionStartup.complete(sessionStartupBoundary.load(std::memory_order_acquire)))
            startSessionOnce(sessionStartup.newGame);
    }
}

void message(SKSE::MessagingInterface::Message* m) {
    if(m&&(m->type==SKSE::MessagingInterface::kPreLoadGame||m->type==SKSE::MessagingInterface::kNewGame))
        hazeMuzzle::reset();
    if(m&&(m->type==SKSE::MessagingInterface::kPreLoadGame||m->type==SKSE::MessagingInterface::kNewGame)&&
       hazeVisualRecoil::onEngineThread())hazeVisualRecoil::cancel();
    if(m&&(m->type==SKSE::MessagingInterface::kPreLoadGame||m->type==SKSE::MessagingInterface::kNewGame)&&hazeAimSpine::onEngineThread())
        hazeAimSpine::release(player());
    if(m&&(m->type==SKSE::MessagingInterface::kPreLoadGame||m->type==SKSE::MessagingInterface::kNewGame)){hazeHit::newSession();ballistics::corpse::clear();hazeEffects::suspend();hazeLocation::suspend();hazePerkResetUI::invalidate();hazeCombatNotices::clear();}
    // F2: the owed rounds of repaired shots leave the inventory before the save writes it
    if(m&&m->type==SKSE::MessagingInterface::kSaveGame&&onMainThread()){{std::scoped_lock owedGuard(lock);if(owedCount)flushOwedAmmo();}hazeNpc::flushAll();}   // N1: NPC counted rounds too
    combat::smoothMessage(m->type);
    if(m->type==SKSE::MessagingInterface::kPostPostLoad)hazeShotgunFacing::connect();
    StartupSinks due;   // filled under the lock, registered after it (registerStartupSinks)
    [&]{   // the main-locked part; a return below ends this part only
    std::scoped_lock guard(lock);
    if(m->type==SKSE::MessagingInterface::kDataLoaded) {
        // SKSE message dispatch may be moved by another plugin. Never use its
        // callback thread as the owner of subsequent gameplay state.
        SKSE::log::info("Haze DataLoaded thread: callback={} engineMain={} owner={}",GetCurrentThreadId(),engineMainThread(),expectedMainThread());
        if(const auto n=hazeText::load())SKSE::log::info("HazeText.txt: {} translated strings",n);   // H4
        {   // run-time gun values before any system copies them (HazeGunTable.txt, built-ins as fallback)
            hazeGunTable::Result r;
            if(hazeGunTable::load(r))SKSE::log::info("HazeGunTable.txt: guns={} times={} ammo={} changed={} rejected={}",r.guns,r.times,r.ammo,r.changed,r.rejected);
            else SKSE::log::warn("HazeGunTable.txt missing: built-in gun values used");
            if(r.rejected)SKSE::log::warn("HazeGunTable.txt: first rejected {}",r.firstError);
            hazePerkValueTable::Result p;
            if(hazePerkValueTable::load(p))SKSE::log::info("HazePerkValues.txt: tables={} changed={} rejected={}",p.tables,p.changed,p.rejected);
            else SKSE::log::warn("HazePerkValues.txt missing: built-in perk values used");
            if(p.rejected)SKSE::log::warn("HazePerkValues.txt: first rejected {}",p.firstError);
        }
        // a loader exception (file name, I/O) is logged; the game continues without that data.
        try{hazePacks::load();}catch(const std::exception& x){SKSE::log::error("Gun packs: load failed ({}) - no packs this session",x.what());hazePacks::defined.clear();}   // P1
        try{hazeWeaponRest::load();}catch(const std::exception& x){SKSE::log::error("Haze weapon rest: load failed ({}) - no correction this session",x.what());hazeWeaponRest::rests.clear();}
        try{hazeCoreView::load();}catch(const std::exception& x){SKSE::log::error("HazeCoreView.txt: load failed ({})",x.what());hazeCoreView::table={};}
        try{hazePartMotionBridge::init();}catch(const std::exception& x){SKSE::log::error("Part motion: load failed ({})",x.what());}   // P5d
        hazeRegistry::build(); // before every system that maps weapons
        hazePrices::extraGuns=[](float scale){   // P2: SHOP pack gun prices; without SHOP the plugin value stays
            unsigned n=0;
            for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(const auto* s=hazePacks::shop(hazeRegistry::originals+k);s&&hazeRegistry::extraForms[k]){
                static_cast<RE::TESValueForm*>(hazeRegistry::extraForms[k])->value=hazePrices::scaled(s->price,scale);++n;}
            return n;
        };
        hazeModRuntime::init(); // weapon modification parts
        hazePrices::extraKits=[]{return hazeModRuntime::packKitForms;};   // pack kits priced with the Haze kits
        hazeWeaponVisuals::init(); // HazeWeaponVisuals.txt rules
hazeSuppressor::init();
        hazeModUI::ammoInfo=[]{
            // The paused window can equip/edit another instance before the
            // working magazine is synchronized by the player update.
            auto weapon=hazeModRuntime::rightHandHaze();const auto slot=hazeRegistry::slotOfEquipped(guns,weapon);
            if(!slot)return hazeModUI::AmmoInfo{};
            const auto owner=hazeModRuntime::equippedInstance();const bool working=*slot==activeIndex&&owner==activeInstance;
            const auto& shown=working?mag:owner?hazeModRuntime::magazine(owner):ledger[*slot];
            const auto cap=owner?hazeModRuntime::capacityFor(owner,profileRow(*slot).capacity):shown.capacity;
            auto bound=working?ammo:owner?RE::TESForm::LookupByID<RE::TESAmmo>(hazeModRuntime::ammo(owner)):magazineAmmo[*slot];
            if(!bound)bound=standards[effectiveAmmo(*slot)];
            return hazeModUI::AmmoInfo{owner&&hazeModRuntime::resetPending(owner)?0:shown.loaded,cap,inventoryCount(bound),bound?bound->GetName():""};
        };
        // the Y wheel's fields for the held gun and its cell actions.
        hazeModUI::wheelState=[]()->std::string{
            std::scoped_lock guard(lock);
            if(!ready||!session||!gun||!equipped()||!hazeModRuntime::rowOf(gun))return {};
            const auto a=std::atomic_load(&hazeModRuntime::published);
            const bool mine=a&&a->id&&a->weapon==gun->GetFormID();
            const auto* in=mine?hazeModRuntime::find(a->id):nullptr;
            const bool laser=in&&hazeModRuntime::lookHas(gun,*in,true),flash=in&&hazeModRuntime::lookHas(gun,*in,false);
            const auto mode=selectorState();   // modeKey picks the selector card's icon (never translated)
            const char* modeKey=mode==hazeAttach::safe?"safe":mode==hazeAttach::automatic?"auto":mode==hazeAttach::semi?"semi":mode==hazeAttach::pump?"pump":"bolt";
            // the held item's own name (tier, [Mod N]) like the mod window; the base WEAP name only without one.
            // a held instance shows the name of its current state (tier, [Mod N], class tag).
            std::string shownName=gun->GetName();
            if(in&&in->weapon==gun->GetFormID())shownName=hazeModRuntime::currentName(gun,*in);
            else if(auto x=hazeModRuntime::wornList(gun))if(auto t=x->GetByType<RE::ExtraTextDisplayData>();t&&t->displayName.c_str()&&*t->displayName.c_str())shownName=t->displayName.c_str();
            std::string s="\"gun\":\""+hazeModUI::esc(shownName)+"\",\"mode\":\""+hazeModUI::esc(modeText(mode))+"\",\"modeKey\":\""+modeKey+"\"";
            std::uint32_t rgb=0xFF2A2A;   // the laser card's beam in the shown laser's colour (same as the centre dot)
            if(laser)if(const auto* e=hazeModRuntime::extOf(gun)){
                const auto c=hazePack::laserDotColour(*e,a->visual);
                auto byte=[](float x){return static_cast<std::uint32_t>(std::clamp(x,0.f,1.f)*255.f+.5f);};
                rgb=byte(c[0])<<16|byte(c[1])<<8|byte(c[2]);
            }
            char hex[8];std::snprintf(hex,sizeof hex,"#%06X",static_cast<unsigned>(rgb&0xFFFFFF));
            s+=std::string(",\"laser\":{\"has\":")+(laser?"true":"false")+",\"on\":"+(laser&&a->laser?"true":"false")+",\"color\":\""+hex+"\""+
               ",\"fx\":\""+hazeModUI::esc(laser&&a->laser&&in&&in->weapon==gun->GetFormID()?hazeWorkbenchStats::laserOnText(gun,in->looks,in->loadout):std::string{})+"\"}";   // what it adds while on (only while on)
            s+=std::string(",\"flash\":{\"has\":")+(flash?"true":"false")+",\"on\":"+(flash&&a->flash?"true":"false")+"}";
            // bipod / stock cards only while such a look is installed; on = open
            hazeModRuntime::Instance blank{};blank.weapon=gun->GetFormID();const auto& fin=in?*in:blank;   // unmodified gun: its MODDEFAULT looks
            const std::uint8_t folded=a&&(in||a->probe==gun->GetFormID())?a->folded:hazeModRuntime::shownFold(gun,fin.loadout,fin.looks,fin.folded);   // an unmodified gun's form state
            const bool bipod=hazeModRuntime::foldHas(gun,fin,0),stock=hazeModRuntime::foldHas(gun,fin,1);
            s+=std::string(",\"bipod\":{\"has\":")+(bipod?"true":"false")+",\"on\":"+(bipod&&!(folded&1u)?"true":"false")+
               ",\"change\":\""+hazeModUI::esc(bipod?hazeWorkbenchStats::foldStateText(gun,fin.looks,0,(folded&1u)!=0):std::string{})+"\"}";   // what pressing changes
            s+=std::string(",\"stock\":{\"has\":")+(stock?"true":"false")+",\"on\":"+(stock&&!(folded&2u)?"true":"false")+
               ",\"change\":\""+hazeModUI::esc(stock?hazeWorkbenchStats::foldStateText(gun,fin.looks,1,(folded&2u)!=0):std::string{})+"\"}";
            {const bool sight=hazeModRuntime::foldHas(gun,fin,hazePack::foldSight);   // one card for every sight-fold look
             s+=std::string(",\"sight\":{\"has\":")+(sight?"true":"false")+",\"on\":"+(sight&&!(folded&4u)?"true":"false")+
                ",\"change\":\""+hazeModUI::esc(sight?hazeWorkbenchStats::foldStateText(gun,fin.looks,hazePack::foldSight,(folded&4u)!=0):std::string{})+"\"}";}
            // the scope reticle card - an instance whose parts give the scope overlay; n = shown style 0..5,
            // custom = chosen in the Y menu (else the MCM style)
            // the parts decide (a dot sight in use keeps the card; the overlay itself is off then)
            const bool scopeCard=in&&hazeModRuntime::modifiersOf(*in).sniperScope&&hazeScope::settings.enabled&&hazeScope::bridgeCompatible;
            const unsigned rn=in&&in->reticle&&in->reticle<=hazeScope::styleCount?in->reticle-1u:std::min(hazeScope::settings.style,hazeScope::styleCount-1);
            s+=std::string(",\"reticle\":{\"has\":")+(scopeCard?"true":"false")+",\"n\":"+std::to_string(rn)+",\"custom\":"+(in&&in->reticle?"true":"false")+"}";
            // the aim switch card - a shown look with a second sight; zoom = the look's own sight (parts), altZoom
            {const auto* e=in?hazeModRuntime::extOf(gun):nullptr;const auto* al=e?hazePack::altLook(*e,hazePack::sightLooks(e,a->visual,a->folded)):nullptr;
             const float mainZoom=al?hazeMods::adsMagnification(ballistics::adsZoomOf(gun,profileRow(activeIndex).id),hazeModRuntime::modifiersOf(*in)):0.f;
             char z[96];std::snprintf(z,sizeof z,",\"zoom\":%.2f,\"altZoom\":%.2f",mainZoom,al?al->alt->zoom:0.f);
             s+=std::string(",\"aim\":{\"has\":")+(al?"true":"false")+",\"alt\":"+(al&&a->altWant?"true":"false")+
                ",\"pending\":"+(al&&a->altWant!=a->altAim?"true":"false")+z+"}";}
            return s;
        };
        // opening the Y wheel ends 1P ADS and the 3P shoulder / ADS mix (as another menu opening does)
        hazeModUI::wheelOpening=[]{
            std::scoped_lock guard(lock);
            const bool was=ads.active||adsMix.kind!=hazeADS::ShoulderMix::Kind::none;
            hazeScopeHide::restore();cancelAds();discardReleasedAim();adsGestures.clear();
            hazeModRuntime::adsHeld.store(false,std::memory_order_relaxed);   // (review B L1): the aim switch applies at once
            if(was)HAZE_DIAG_INFO("Weapon wheel: ADS / shoulder aim ended");
        };
        hazeModUI::wheelAct=[](std::string_view id){
            std::scoped_lock guard(lock);
            if(id=="laser")hazeModRuntime::toggleAttachment(true);
            else if(id=="flash")hazeModRuntime::toggleAttachment(false);
            else if(id=="selector")cycleSelector();
            else if(id=="bipod")hazeModRuntime::toggleFold(0);
            else if(id=="stock")hazeModRuntime::toggleFold(1);
            else if(id=="sight")hazeModRuntime::toggleFold(hazePack::foldSight);
            else if(id=="reticle")hazeModRuntime::cycleReticle(hazeScope::settings.style,hazeScope::styleCount);
            else if(id=="aim")hazeModRuntime::toggleAim();
        };
        // R4: the marksmanship class of the player's held instance (class field), else the form's.
        hazeSkill::instanceType=[](RE::TESObjectWEAP* w)->std::optional<haze::marksmanship::WeaponClass>{
            if(!w)return std::nullopt;
            const auto a=std::atomic_load(&hazeModRuntime::published);
            if(a&&a->id&&a->weapon==w->GetFormID()&&a->mods.cls&&*a->mods.cls<6)return static_cast<haze::marksmanship::WeaponClass>(*a->mods.cls+1);
            return std::nullopt;
        };
        static const auto statsAmmo=[](RE::TESObjectWEAP* weapon)->RE::TESAmmo*{
            // The paused UI may have selected another gun before the working
            // magazine switches. Resolve the cartridge from the same owner as
            // ammoInfo; never show the previously held gun's ammunition.
            const auto slot=hazeRegistry::slotOfEquipped(guns,weapon);
            RE::TESAmmo* bound=nullptr;
            if(slot){
                const auto owner=hazeModRuntime::equippedInstance();
                const bool working=*slot==activeIndex&&owner==activeInstance;
                const auto in=owner?hazeModRuntime::find(owner):nullptr;
                bound=working?ammo:owner?(in?RE::TESForm::LookupByID<RE::TESAmmo>(in->ammo):nullptr):magazineAmmo[*slot];
                if(!bound)bound=standards[effectiveAmmo(*slot)];
            }
            return bound;
        };
        hazeModUI::statsInfo=[](RE::TESObjectWEAP* weapon){return hazeWorkbenchStats::snapshot(weapon,statsAmmo(weapon),rpm);};
        hazeModUI::afterChange=&hazeFavoriteLooks::preloadHeld;   // P8
        hazeNpc::visualEvent=&hazeNpcVisual::onEvent;
        hazeModUI::previewInfo=[](RE::TESObjectWEAP* weapon,const std::string& request)->std::string{   // follow-up 3
            const auto p=hazeModRuntime::preview(weapon,request);
            return p?hazeWorkbenchStats::snapshot(weapon,statsAmmo(weapon),rpm,&*p):std::string{};
        };
        hazeModRuntime::overflowFor=[](const RE::TESForm* w)->int{for(std::size_t i=0;i<guns.size();++i)if(guns[i]&&guns[i]==w)return ledger[i].overflowLimit;return 0;};
        hazeLocation::init();
        // This bridge menu sink is registered even when core ammo bindings are
        // missing, so returning to Main Menu always cancels deferred startup.
        hazeMerchant::startupBoundary=[]{return sessionStartupBoundary.load(std::memory_order_acquire);};
        hazeMerchant::onMainMenu=[](std::uint64_t epoch){cancelSessionStartup(epoch);};
        hazeADS::loot::init();
        registerTestCommand();hazeADS::viewInput::install();hazeADS::sensitivity::install();mcm::recoverSwap();readDodgeKey();hazeCarry::init();hazeFavoriteLooks::init();hazeAimDiag::init();hazeAimLock::readSettings();hazeIEDVisuals::init();hazeLocation::onCifHit=ballistics::locationHit;mcm::inputBegin=beginGunInput;mcm::inputOverride=routeGunInput;mcm::calibrationInput=sightCalibrationActive;mcm::calibrationKey=sightCalibrationKey;mcm::calibrationRoute=routeSightCalibrationLocked;hazeStory::init();hazeSupply::init();due.bridges=true;hazeNpc::init();ballistics::npcLaunchGate=hazeNpc::allowLaunch;ballistics::npcSpreadScale=hazeNpc::npcSpread;ballistics::npcAimPoint=hazeNpc::npcAim;ballistics::npcFlashCallback=hazeMuzzleFx::npcFlash;combat::npcAmmoOwned=hazeNpc::ownsAmmo;hazePrices::apply(1.f,1.f);hazeEffectsVolume::apply(hazeEffectsVolume::percent);
        drySound=RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSSoundDescriptorForm>(0x2210,"Haze_Arsenal.esp");
        if(!drySound)SKSE::log::error("Dry-fire sound missing: install matching 0.19.0 ESP/assets");
        mcm::gameplayInputAllowed=[] {std::scoped_lock guard(lock);return ready&&session&&!blockingMenu();};
        mcm::pausedTick=&hazeFavoriteLooks::pausedTick;
        mcm::claimReload=[](RE::ButtonEvent*){
            std::scoped_lock guard(lock);auto p=player();auto mapping=mcm::drawMapping();
            if(!ready||!session||!p||paused()||blockingMenu()||!p->IsWeaponDrawn()||!equipped()||
               !mapping||mapping->inputKey!=mcm::originalDraw.load()||mcm::reserved(mcm::reloadKey.load(),true))return false;
            manualReloadPress();return true;
        };
        auto d=RE::TESDataHandler::GetSingleton();
        for(std::size_t i=0;i<hazeRegistry::originals;++i)guns[i]=hazeRegistry::originalForms[i];
        for(std::size_t k=0;k<hazeRegistry::extraCount;++k)guns[hazeRegistry::originals+k]=hazeRegistry::extraForms[k];
        std::ifstream zoomSettings("Data/SKSE/Plugins/HazeADS.ini");
        auto rejected=adsZoomProfiles.load(zoomSettings,[](std::uint32_t id){
            for(std::size_t i=0;i<variants.size();++i)if(guns[i]&&hazeADS::supported(variants[i].cal)&&variants[i].id==id)return true;
            return false;
        });
        SKSE::log::info("ADS settings zoomDefault={} zoomGuns={} legacySpreadDefault={} legacySpreadGuns={} ADSbaseGuns={} ADSmaxGuns={} rejected={}",adsZoomProfiles.fallback,adsZoomProfiles.weapons.size(),adsZoomProfiles.spreadFallback,adsZoomProfiles.aimedSpread.size(),adsZoomProfiles.aimedBaseSpread.size(),adsZoomProfiles.aimedMaxSpread.size(),rejected);
        // r7: a gun record may be absent (deleted variant, outdated patch); the first present gun is the default.
        gun=nullptr;for(std::size_t i=0;i<hazeRegistry::originals&&!gun;++i)gun=guns[i];
        ammo=normalAmmo=standards[0]=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(0),plugin);
        activeSilver=silvers[0]=d->LookupForm<RE::TESAmmo>(hazeAmmo::silver(0),plugin);
        calibers[0]=d->LookupForm<RE::BGSKeyword>(hazeAmmo::keyword(0),plugin);
        for(unsigned c=1;c<caliberCount;++c){standards[c]=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(c),"Haze_Arsenal.esp");silvers[c]=d->LookupForm<RE::TESAmmo>(hazeAmmo::silver(c),"Haze_Arsenal.esp");calibers[c]=d->LookupForm<RE::BGSKeyword>(hazeAmmo::keyword(c),"Haze_Arsenal.esp");}
        // the NPC round tables were filled only by
        // refreshCoreRequiredForms (the late-startup retry), never on this normal data-load path - roundsOf() returned nothing,
        // so class matching, companion rounds and the / hidden companion rounds never ran.
        for(unsigned c=0;c<caliberCount&&c<hazeNpc::standardRounds.size();++c){hazeNpc::standardRounds[c]=standards[c];hazeNpc::silverRounds[c]=silvers[c];}
        for(std::size_t i=0;i<guns.size();++i){magazineAmmo[i]=standards[effectiveAmmo(i)];ledger[i].capacity=leftLedger[i].capacity=hazeModRuntime::formCapacity(guns[i],profileRow(i).capacity);ledger[i].chamberLimit=leftLedger[i].chamberLimit=hazeChamber::rounds(chamberTraits(i));}
        mag.capacity=variants[0].capacity;
        caliber=d->LookupForm<RE::BGSKeyword>(hazeAmmo::keyword(0),plugin);reloadGlobal=d->LookupForm<RE::TESGlobal>(0x802,plugin);
        akimboActionGlobal=d->LookupForm<RE::TESGlobal>(hazeAkimbo::actionLocal,plugin);
        sound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x831,plugin);
        roundInsertSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x3341,plugin);
        chargeHandleSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x3717,plugin);slideSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x3718,plugin);
        magazineInsertSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x3719,plugin);magazineRemoveSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x371A,plugin);
        if(!chargeHandleSound||!slideSound||!magazineInsertSound||!magazineRemoveSound)SKSE::log::warn("Reload action sounds 003717..00371A missing in the core plugin; those actions stay silent");
        if(!roundInsertSound)SKSE::log::warn("Round insertion sound missing: install matching 0.99.4 feedback ESP");
        boltSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x2840,plugin);
        hazeAmmoDisplay::init();hazeCrosshairBridge::init();
        dmrPoseGlobal=d->LookupForm<RE::TESGlobal>(0x2841,plugin);clearDmrPose();
        if(!dmrPoseGlobal)SKSE::log::warn("DMR pose disabled: 0.20.0 ESP global absent");
        dataBindingsLoaded=true;
        if(d->LookupModByName("UFG_HK416_Prototype.esp")){startupPrototypeConflict=true;SKSE::log::error("Disable old prototype ESP before using native build");return;}
        // r7: guns are not all-or-nothing. A missing gun is logged and simply never matches (every
        // per-gun path already skips null forms); only the shared ammo/keyword/global/sound records are required.
        {std::size_t present=0,expected=0;for(std::size_t i=0;i<hazeRegistry::originals;++i){
          if(hazeRegistry::retired(variants[i].id)||hazeRegistry::removed(variants[i].id))continue;
          ++expected;if(guns[i])++present;else SKSE::log::warn("Haze weapon {:06X} absent; skipped",variants[i].id);}
         SKSE::log::info("Haze weapons present={}/{} (active forms)",present,expected);}
        ready=coreRequiredFormsReady();
        if(!ready){SKSE::log::error("Required forms missing");return;}
        completeDataSetup(due);
    }
    if(m->type==SKSE::MessagingInterface::kPreLoadGame) {cancelSessionStartup();hazeCameraHold::releaseZoom();hazeCinemacam::giveBack();hazeCameraHold::reset(); hazeHitMarker::clear();hazeSuppressor::restore();hazeModUI::preLoad();hazeFlashlight::clear("load");hazeLocation::suspend();hazeSupply::suspend();hazeScope::session();hazeScopeHide::restore();adsView.reset();hazeADS::viewInput::reset();++fireSession;fireCompletions.clear();hazeActionHUD::release();overheatAudioTestRequested=false;hazeStory::running=false;hazeMerchant::suspend();hazeNpc::running=false;session=false;publishSession();autoAmmoRequest=0;vanillaAmmo::requested=false;hud::hide();hudStockDirty=true;cancel("loading");hazeSkill::audio::clear();hazeSkill::movement::clear();shotTx.clear();}   // (C12-F01): no shot of the old session stays launchable
    if(m->type==SKSE::MessagingInterface::kPostLoadGame||m->type==SKSE::MessagingInterface::kNewGame) {
        hazeEffects::suspend();hazeHit::newSession(); // failure/deferred startup also invalidates every previous effect task
        if(!hazeSession::loadCompleted(m->type==SKSE::MessagingInterface::kPostLoadGame,reinterpret_cast<std::uintptr_t>(m->data))){
            cancelSessionStartup();hazeMerchant::suspend();session=false;publishSession();shotTx.clear();hazeSkill::reset();
            SKSE::log::warn("Save load failed: gameplay, quest and vendor startup remain suspended");return;
        }
        if(m->type==SKSE::MessagingInterface::kNewGame)hazeMerchant::reset();else hazeMerchant::suspend();
        session=false;publishSession();
        const auto boundary=sessionStartupBoundary.fetch_add(1)+1;
        sessionStartup.request(boundary,m->type==SKSE::MessagingInterface::kNewGame,sessionStartupSeconds());
    }
    }();
    registerStartupSinks(due);   // outside the main lock
    onMain([]{pumpSessionStartup();}); // off-main message dispatch only queues the gameplay startup pump
}
