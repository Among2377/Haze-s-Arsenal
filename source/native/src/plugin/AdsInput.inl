bool valid() {
    auto p=player(); auto c=RE::ControlMap::GetSingleton();
    return session&&equipped()&&!paused()&&!blockingMenu()&&fullyDrawn()&&!p->IsDead()&&!p->IsOnMount()&&!p->IsSwimming()&&!p->IsStaggering()&&c&&c->IsFightingControlsEnabled();
}
bool adsContext(){return !akimboWeapon()&&ready&&session&&mcm::adsEnabled&&equipped()&&hazeADS::ordinaryView(camera())&&hazeADS::supported(postureClass(activeIndex));}   // R1,: the posture class
bool calibratingSight();   // S5
bool adsEligible(bool stoppingSprint=false){
    return adsContext()&&!adsView.restoring()&&valid()&&!drawSettle.blocks()&&(calibratingSight()||player()->GetActorValue(RE::ActorValue::kStamina)>0)&&!mag.reloading&&!mag.cycling&&!mag.fault&&
        !bashPending&&!adsBashHeld&&!dodging()&&(stoppingSprint||!player()->IsSprinting())&&!player()->IsInKillMove()&&
        player()->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash&&
        !combat::foreignCamera();
}
// entering ADS needs stamina >= 10% of its maximum; staying needs only > 0 (the drain ends it at 0).
inline constexpr float adsEntryStaminaRatio=.10f;
// the sight calibration mode (first person, pack gun) needs no stamina to enter, hold or keep ADS.
bool calibratingSight(){return mcm::sightCalibration.load()&&mcm::sightCalibrationMode.load()&&camera()==0&&gun&&(hazeRegistry::packModel(gun)||hazeCoreView::of(gun));}
bool adsStaminaEntry(){
    auto p=player();if(!p)return false;
    if(calibratingSight())return true;
    const float cur=p->GetActorValue(RE::ActorValue::kStamina),max=std::max(cur,p->GetActorValueMax(RE::ActorValue::kStamina));
    const bool ok=max<=0.f||cur>=adsEntryStaminaRatio*max;
    static unsigned logs=0;if(!ok&&logs++<16)HAZE_DIAG_INFO("Haze ADS entry refused: stamina {:.1f} / {:.1f} below {:.0f}%",cur,max,adsEntryStaminaRatio*100.f);
    return ok;
}
bool adsEntryAllowed(bool stoppingSprint=false){return adsEligible(stoppingSprint)&&adsStaminaEntry();}
// (견착/ADS 혼용): the gesture kind decides hold/toggle; no gesture keeps the MCM mode.
hazeADS::Mode adsMode(){return adsMix.mode(mcm::adsToggle?hazeADS::Mode::toggle:hazeADS::Mode::hold);}
bool scopeOverlayGun(){
    return hazeScope::settings.enabled&&hazeScope::bridgeCompatible&&gun&&
        hazeScope::supported([&]{auto v=profileRow(activeIndex);v.cal=postureClass(activeIndex);return v;}(),hazeModRuntime::overlayFor(gun));   // R4, 
}
bool shoulderAim(){return adsMix.kind==hazeADS::ShoulderMix::Kind::shoulder;}
// A third-person press of the ADS key waits for the tap / hold decision instead of entering ADS at once.
bool shoulderMixPress(){return mcm::shoulderMix&&camera()==9&&!ads.active&&!adsCycleReturn.weapon;}
// MCM [FixedAdsReticle1P] bEnabled (default off) - first-person ADS keeps the reticle at its base size.
void readFixedAdsReticle1P(){
    bool on=true;   // default on (user MCM 수정안)
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[FixedAdsReticle1P]","bEnabled",on);
    }
    if(on!=mcm::fixedAdsReticle1P.load())SKSE::log::info("Haze 1P ADS reticle spread size {}",on?"fixed":"follows the spread");
    mcm::fixedAdsReticle1P.store(on);
}
// first-person ADS eye relief and recoil recovery. the ADS spread share is per gun (HazeADS.ini).
void readFpsAds(){
    bool eye=true;float dist=12.f,sightDist=12.f,recovery=0.f;   // eye relief default on
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {auto in=hazeIni::open(path);if(in)eye=hazeADS::sectionFlag(in,"[AdsEyeRelief]","bEnabled",eye);}
        {auto in=hazeIni::open(path);if(in)dist=hazeADS::sectionNumber(in,"[AdsEyeRelief]","fDistance",dist,3.f,40.f);}
        {auto in=hazeIni::open(path);if(in)sightDist=hazeADS::sectionNumber(in,"[AdsEyeRelief]","fSightDistance",sightDist,3.f,40.f);}
        {auto in=hazeIni::open(path);if(in)recovery=hazeADS::sectionNumber(in,"[Recoil]","fRecovery",recovery,0.f,100.f);}
    }
    const bool changed=eye!=mcm::adsEyeRelief.load()||dist!=mcm::adsEyeDistance.load()||sightDist!=mcm::adsSightDistance.load()||recovery/100.f!=mcm::recoilRecovery.load();
    mcm::adsEyeRelief.store(eye);mcm::adsEyeDistance.store(dist);mcm::adsSightDistance.store(sightDist);mcm::recoilRecovery.store(recovery/100.f);
    if(changed)SKSE::log::info("Haze FPS ADS: eye relief {} ({:.1f} units, sights {:.1f}), recoil recovery {:.0f}%",eye?"on":"off",dist,sightDist,recovery);
}
// (trial): MCM [SightCalibration] bEnabled (default off); the calibration file is (re)read whenever the MCM closes.
// superseded by: the stored lines apply with the mode off too;
// the mode enables the calibration keys, the input filter (only those keys and the ADS button) and the measurement log.
void readSightCalibration(){
    bool on=false;float key=37;   // iModeKey (K; 0 = none)
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[SightCalibration]","bEnabled",on);}
        {auto in=hazeIni::open(path);if(in)key=hazeADS::sectionNumber(in,"[SightCalibration]","iModeKey",key,0,281);}
    }
    if(on!=mcm::sightCalibration.load()||static_cast<int>(key)!=mcm::sightCalibrationKey.load())
        SKSE::log::info("Haze sight calibration option {} (mode key {})",on?"on":"off",static_cast<int>(key));
    mcm::sightCalibration.store(on);mcm::sightCalibrationKey.store(static_cast<int>(key));
    if(!on)mcm::sightCalibrationMode.store(false);
    hazeSightCal::load();
    static unsigned logs=0;if(logs++<8)SKSE::log::info("Haze sight calibration file: entries={} rejected={}",hazeSightCal::store.entries.size(),hazeSightCal::store.rejected);
}
// MCM [AutoPressOwned] bEnabled (default on after the game test) - Haze owns the AR / SMG press like a DMR.
void readAutoPressOwned(){
    bool on=true;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[AutoPressOwned]","bEnabled",on);
    }
    bool motion=false;   // default 0 - only SHOTMOTION guns
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)motion=hazeADS::sectionFlag(in,"[AutoPressOwned]","bShotMotion",motion);
    }
    if(motion!=mcm::autoPressMotion.load())SKSE::log::info("Haze owned AR / SMG shot motion {}",motion?"on (every gun)":"off (SHOTMOTION guns only)");
    mcm::autoPressMotion.store(motion);
    if(on!=mcm::autoPressOwned.load())SKSE::log::info("Haze AR / SMG press owned {}",on?"on":"off");
    mcm::autoPressOwned.store(on);
}
// MCM [EquipMove] bEnabled (default on) - the equipped gun's base movement change.
// N1: MCM [NpcGun] bEnabled (on), iAmmoMode 0 real / 1 infinite, fSpread 0-5 (2; was .5-2 (1)).
void readNpcGun(){
    bool on=true;float mode=0,spread=2,followerSpread=2;   // fSpreadFollower (player's teammates) 0-5, default 2
    float actors=static_cast<float>(hazeNpc::maxActorsDefault);bool casings=false,magazines=false,partMotion=false;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[NpcGun]","bEnabled",on);}
        {auto in=hazeIni::open(path);if(in)mode=hazeADS::sectionNumber(in,"[NpcGun]","iAmmoMode",mode,0,1);}
        {auto in=hazeIni::open(path);if(in)spread=hazeADS::sectionNumber(in,"[NpcGun]","fSpread",spread,0.f,5.f);}
        {auto in=hazeIni::open(path);if(in)followerSpread=hazeADS::sectionNumber(in,"[NpcGun]","fSpreadFollower",followerSpread,0.f,5.f);}
        {auto in=hazeIni::open(path);if(in)actors=hazeADS::sectionNumber(in,"[NpcGun]","iMaxActors",actors,8.f,64.f);}
        {auto in=hazeIni::open(path);if(in)partMotion=hazeADS::sectionFlag(in,"[NpcGun]","bPartMotion",partMotion);}
        {auto in=hazeIni::open(path);if(in)magazines=hazeADS::sectionFlag(in,"[NpcGun]","bMagazines",magazines);}
        {auto in=hazeIni::open(path);if(in)casings=hazeADS::sectionFlag(in,"[NpcGun]","bCasings",casings);}
    }
    hazeNpc::settings(on,mode>=.5f?1:0,spread,followerSpread);
    // the actor limit 8-64 (24) and the NPC visuals (each off by default)
    if(const auto n=hazeNpc::clampActors(actors);n!=hazeNpc::maxActors.load()){hazeNpc::maxActors=n;SKSE::log::info("Haze NPC gun AI actor limit {}",n);}
    hazeNpcVisual::settings(casings,magazines,partMotion);
}
void readEquipMove(){
    bool on=true;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[EquipMove]","bEnabled",on);
    }
    if(on!=hazeModRuntime::equipMoveOn.load())SKSE::log::info("Haze equip movement change {}",on?"on":"off");
    hazeModRuntime::equipMoveOn.store(on);
}
// MCM [WeaponRest] bEnabled (default on) - a foreign motion turning a Haze gun over gets the gun's rest pose back.
void readWeaponRest(){
    bool on=true;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[WeaponRest]","bEnabled",on);
    }
    hazeWeaponRest::settings(on);
}
// V6: MCM [Akimbo] bCantedFire (V9, default on).
void readAkimboCanted(){
    bool on=true;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[Akimbo]","bCantedFire",on);
    }
    if(on!=mcm::akimboCanted.load())SKSE::log::info("Haze akimbo canted fire {}",on?"on":"off");
    mcm::akimboCanted.store(on);
}
// MCM [Cycle] bAutoAfterShot - bolt / pump / lever cycles right after an aimed shot. 1.0: default on.
void readAutoCycle(){
    bool on=true;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[Cycle]","bAutoAfterShot",on);
    }
    if(on!=autoCycleAfterShot.load())SKSE::log::info("Haze auto cycle after shot {}",on?"on":"off");
    autoCycleAfterShot.store(on);
}
// 1.0: MCM [Diagnostics] bLogs (default off) - the bounded diagnostic logs (DiagLog.h hazeDiagOn).
void readDiagLogs(){
    bool on=false;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[Diagnostics]","bLogs",on);
    }
    if(on!=hazeDiag::logs.load())SKSE::log::info("Haze diagnostic logs {}",on?"on":"off");
    hazeDiag::logs.store(on);
}
// MCM [AimPredict] bEnabled (default off). A fresh pair is pre-rolled when it turns on.
void readAimPredict(){
    bool on=true;   // default on (user MCM 수정안)
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::sectionFlag(in,"[AimPredict]","bEnabled",on);
    }
    if(on!=hazeAimPredict::enabled.load())SKSE::log::info("Haze ADS predicted aim point {}",on?"on":"off");
    if(on&&!hazeAimPredict::seeded.load()){static std::mt19937 rng(std::random_device{}());std::uniform_real_distribution<float> unit(0.f,1.f);hazeAimPredict::reroll(unit(rng),unit(rng));}
    hazeAimPredict::enabled.store(on);
    if(!on)hazeAimPredict::idle();
}
// where the next shot goes on screen (1P ADS or the scope overlay; not shoulder aim, not akimbo). Main thread.
void publishAimPrediction(float dt){
    auto p=player();
    if(!hazeAimPredict::enabled.load()||!p||!gun||akimboWeapon()||!ads.active||shoulderAim()||p->IsDead()){hazeAimPredict::idle();return;}
    const auto form=gun->GetFormID();
    if(!(camera()==0&&adsView.ready(0))&&!hazeScope::active(form)){hazeAimPredict::idle();return;}
    const auto cone=ballistics::previewSpread(p,gun,false);if(!cone)return;   // busy: keep the last value one frame
    auto pc=RE::PlayerCamera::GetSingleton();RE::NiCamera* cam=nullptr;
    if(pc&&pc->cameraRoot)for(auto& c:pc->cameraRoot->GetChildren())if((cam=netimmerse_cast<RE::NiCamera*>(c.get())))break;
    RE::NiPoint3 eye,fwd;
    if(!cam||!cam->WindowPointToRay(1,1,eye,fwd,2.f,2.f)||fwd.Unitize()<.5f){hazeAimPredict::idle();return;}
    const float pitch=-std::atan2(fwd.z,std::hypot(fwd.x,fwd.y)),yaw=std::atan2(fwd.x,fwd.y);
    const auto [sp,sy]=ufg::spreadAngles(pitch,yaw,*cone,hazeAimPredict::u.load(),hazeAimPredict::v.load());
    float yo=sy-yaw;if(yo>3.14159265f)yo-=6.2831853f;else if(yo<-3.14159265f)yo+=6.2831853f;
    const float po=sp-pitch;
    if(!std::isfinite(po)||!std::isfinite(yo)){hazeAimPredict::idle();return;}
    // no view move of its own any more - the vertical / horizontal recoil
    // (CombatBridge) moves the view for every shot; this option keeps the first-person ADS / scope spread share only.
    (void)po;(void)yo;(void)dt;
    hazeAimPredict::dx.store(0.f);hazeAimPredict::dy.store(0.f);
    hazeAimPredict::weapon.store(form);   // the next player shot of this gun flies along the screen centre (Ballistics)
}
// (v14 A5): the zoom offsets of the third-person state, written for 3 updates once the view is third person again
// (the switch itself puts the camera at its closest zoom).
RE::ThirdPersonState* thirdState(RE::PlayerCamera* c){
    if(!c)return nullptr;auto& st=c->GetRuntimeData().cameraStates[RE::CameraStates::kThirdPerson];
    return st?static_cast<RE::ThirdPersonState*>(st.get()):nullptr;
}
void restoreAdsZoom(){
    static int recheck=0;static float put=0;   // V9: half a second later, is the distance still ours? (log only)
    if(recheck>0&&--recheck==0&&camera()==9)if(auto tp=thirdState(RE::PlayerCamera::GetSingleton())){
        static unsigned checks=0;if(checks++<40)HAZE_DIAG_INFO("Haze ADS: third-person zoom put {:.3f}, 30 updates later target {:.3f} current {:.3f}",put,tp->targetZoomOffset,tp->currentZoomOffset);}
    if(!adsZoomReturn.tick(camera(),ads.active||adsView.active()))return;
    const float zoom=adsZoomReturn.zoom();
    if(auto tp=thirdState(RE::PlayerCamera::GetSingleton())){tp->targetZoomOffset=tp->currentZoomOffset=tp->savedZoomOffset=zoom;
        static unsigned logs=0;if(!adsZoomReturn.kept()&&logs++<40)HAZE_DIAG_INFO("Haze ADS: third-person zoom {:.3f} restored",zoom);}
    if(!adsZoomReturn.kept()){recheck=30;put=zoom;}
}
// MCM [AdsSensitivity] - the four look multipliers (default 1.00).
hazeADS::Sensitivity adsSensitivity;
// (peer request "btw: 게임 감도 수정", user approved): MCM [AdsSensitivity] fVerticalRatio (final vertical / horizontal turn
// speed, 0.5..2.0, default 1.0). Read at load and on MCM changes only. (bNoMouseAcceleration removed in.)
RE::Setting* gameSetting(std::string_view name){
    if(auto c=RE::INIPrefSettingCollection::GetSingleton())if(auto s=c->GetSetting(name))return s;
    if(auto c=RE::INISettingCollection::GetSingleton())if(auto s=c->GetSetting(name))return s;
    return nullptr;
}
void readLookSettings(){
    float ratio=1.f;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {auto in=hazeIni::open(path);if(in)ratio=hazeADS::sectionNumber(in,"[AdsSensitivity]","fVerticalRatio",ratio,.5f,2.f);}
    }
    const auto* y=gameSetting("fMouseHeadingYScale:Controls");
    const float engine=y&&y->GetType()==RE::Setting::Type::kFloat?y->GetFloat():1.f;
    const float c=hazeADS::verticalCorrection(ratio,engine);
    static float lastC=-1.f;
    if(c!=lastC)SKSE::log::info("Haze look: vertical ratio {:.2f} (engine fMouseHeadingYScale {:.3f}{}) -> vertical input x{:.3f}",hazeADS::verticalWanted(ratio),engine,y?"":" not found, 1.0 used",c);
    lastC=c;hazeADS::sensitivity::vertical.store(c,std::memory_order_relaxed);
    // the bNoMouseAcceleration option is gone - Skyrim 1.6.1170 has no
    // bMouseAcceleration:Controls setting (log "not found"), so the option never changed anything.
}
void readAdsSensitivity(){
    hazeADS::Sensitivity v;
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {auto in=hazeIni::open(path);if(in)v.thirdNormal=hazeADS::sectionNumber(in,"[AdsSensitivity]","fThirdNormal",v.thirdNormal,.05f,2.f);}
        {auto in=hazeIni::open(path);if(in)v.thirdHigh=hazeADS::sectionNumber(in,"[AdsSensitivity]","fThirdHigh",v.thirdHigh,.05f,2.f);}
        {auto in=hazeIni::open(path);if(in)v.firstNormal=hazeADS::sectionNumber(in,"[AdsSensitivity]","fFirstNormal",v.firstNormal,.05f,2.f);}
        {auto in=hazeIni::open(path);if(in)v.firstHigh=hazeADS::sectionNumber(in,"[AdsSensitivity]","fFirstHigh",v.firstHigh,.05f,2.f);}
    }
    if(v.thirdNormal!=adsSensitivity.thirdNormal||v.thirdHigh!=adsSensitivity.thirdHigh||v.firstNormal!=adsSensitivity.firstNormal||v.firstHigh!=adsSensitivity.firstHigh)
        SKSE::log::info("Haze ADS sensitivity: third person {:.2f} / 4x+ {:.2f}, first person {:.2f} / 4x+ {:.2f}",v.thirdNormal,v.thirdHigh,v.firstNormal,v.firstHigh);
    adsSensitivity=v;
    readLookSettings();
}
void readShoulderMix(){
    bool on=true;   // default on (user MCM 수정안)
    for(const char* path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);if(in)on=hazeADS::shoulderMixSetting(in,on);
    }
    if(on!=mcm::shoulderMix)SKSE::log::info("Haze shoulder/ADS mix (third-person tap = ADS, hold = shoulder) {}",on?"on":"off");
    mcm::shoulderMix=on;
    if(!on&&adsMix.pending())adsMix.clear();
}
void publishAds(){
    hazeADS::aimedWeapon.store(ads.active?ads.weapon:0,std::memory_order_release);
    hazeADS::loot::publish(ads.active||adsCycleReturn.weapon!=0);
    hazeADS::viewInput::locked.store(ads.active||adsCycleReturn.weapon!=0||adsView.blocksPOV(),std::memory_order_release);
}
// Camera writes belong to the player update/main task queue. Animation graph
// interruption callbacks may originate on a worker; they publish state only.
int adsReadyPoseView=-1;
void syncAdsReadyPose(){
    const auto wanted=ads.active&&gun&&hazePose::adsReadyView(camera(),poseProfile())?gun->GetFormID():0;   // R2
    const int wantedView=wanted?camera():-1;
    if(adsReadyPoseWeapon==wanted&&adsReadyPoseView==wantedView)return;
    // a shotgun ADS shot leaves the drawn-bow state even when its entry BowDraw was refused
    // (graph already drawn from an earlier shot), so leaving ADS always owes the shotgun a graph finish.
    const bool shotgunExit=!wanted&&adsReadyPoseWeapon==gunInputContext.weapon&&heldShotgun();
    if((adsReadyPoseOwned||shotgunExit)&&!wanted&&adsReadyPoseWeapon==gunInputContext.weapon){
        const bool armed=releasedAimCleanup.arm(gunInputContext,camera(),player()&&player()->IsSneaking());
        static unsigned exitLogs=0;
        if(shotgunExit&&exitLogs++<24)HAZE_DIAG_INFO("Haze shotgun ADS exit released-aim lease weapon={:08X} armed={} owned={} attack={}",
            adsReadyPoseWeapon,armed,adsReadyPoseOwned,player()?static_cast<unsigned>(player()->GetAttackState()):0u);
    }
    adsReadyPoseWeapon=wanted;adsReadyPoseView=wantedView;adsReadyPoseOwned=false;
    if(wanted&&player()){
        if(dmrPoseGlobal)dmrPoseGlobal->value=2.f;
        // Graph-only CrossBowDraw -> IdleDrawn preparation; no fake mouse down,
        // attackRelease, projectile or direct ActorState/held-bit write.
        adsReadyPoseOwned=player()->NotifyAnimationGraph("BowDraw");
        SKSE::log::debug("ADS ready pose gun={:08X} BowDraw={}",wanted,adsReadyPoseOwned);
    }
}
void applyAdsCamera(){
    // CINEMACAM gives Haze the camera for the whole aim
    // (first and third person, the tap-ADS view round trip included) and gets it back when the aim ends.
    if(session&&(ads.active||adsCycleReturn.weapon!=0||adsView.active()))hazeCinemacam::borrow();
    else {hazeCameraHold::releaseZoom();hazeCinemacam::giveBack();}   // M5: the zoom off before CINEMACAM takes the camera back
    hazeADS::contextWeapon.store(adsContext()&&gun?gun->GetFormID():0,std::memory_order_release);
    {   // M4 (HazeTest without TDM): the ADS slowdown is read at
        // the player's SpeedMult query, but the engine recomputes movement speed only on its own triggers (attack state,
        // weight); TDM used to recompute every frame. Each ADS start / end nudges carry weight (net zero, as ModRuntime does).
        static std::uint32_t speedAim=0;
        const auto aim=hazeADS::aimedWeapon.load(std::memory_order_acquire);
        if(aim!=speedAim&&player()){
            speedAim=aim;
            auto av=player()->AsActorValueOwner();
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kTemporary,RE::ActorValue::kCarryWeight,0.1f);
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kTemporary,RE::ActorValue::kCarryWeight,-0.1f);
        }
    }
    syncAdsReadyPose();
    hazeADS::loot::sync();
    // Eagle Eye / Argos Eye are Marksmanship perks - a pack gun follows its perkClass, not its ammo class.
    const unsigned perkClass=gun?effectiveClass(activeIndex):6;   // R1
    hazeADS::perks::sync(adsContext(),ads.active,perkClass);
    // (견착/ADS 혼용): a scope-overlay gun aimed from the shoulder zooms a fixed 2x (no scope, part or perk zoom).
    const auto magnification=shoulderAim()&&scopeOverlayGun()?hazeADS::ShoulderMix::shoulderZoom:
        hazeADS::totalZoom(hazeModRuntime::altZoomFor(gun)>0.f?hazeModRuntime::altZoomFor(gun):   // the second sight's exact zoom
            hazeMods::adsMagnification(gun?ballistics::adsZoomOf(gun,profileRow(activeIndex).id):adsZoomProfiles.get(0),hazeModRuntime::activeFor(gun)),
            hazeADS::perks::zoomBonus(perkClass));
    publishedADSZoom.store(ads.active&&adsView.ready(camera())?magnification:1.f,std::memory_order_release);
    {   // the look multiplier of this aim (third person = shoulder aim without the scope overlay)
        const bool aimed=ads.active&&adsView.ready(camera());const bool overlay=gun&&hazeScope::active(gun->GetFormID());
        hazeADS::sensitivity::scale.store(aimed?adsSensitivity.pick(camera()==9&&!overlay,magnification):1.f,std::memory_order_relaxed);
    }
    const auto controller=adsZoomController.load(std::memory_order_acquire);
    const bool externalZoom=camera()==9&&controller&&controller();
    // M4: a third-person aim while Haze holds the CINEMACAM camera zooms in the camera hook (CameraHold.h).
    const bool heldZoom=camera()==9&&hazeCinemacam::held.load(std::memory_order_acquire)&&!externalZoom;
    hazeCameraHold::zoomFactor.store(heldZoom&&ads.active&&adsView.ready(camera())?magnification:1.f,std::memory_order_release);
    if(auto c=RE::PlayerCamera::GetSingleton())adsZoom.update(ads.active&&adsView.ready(camera())&&!externalZoom&&!heldZoom,c->GetRuntimeData2().worldFOV,magnification);
    hazeCameraHold::firstPersonZoom=&adsZoom;
    if(hazeDiagOn()){   // (test): the real first-person FOV a moment into each aim
        static std::chrono::steady_clock::time_point since{};static bool said=false;static unsigned logs=0;
        const bool on=ads.active&&adsView.ready(camera())&&camera()==0;const auto now=std::chrono::steady_clock::now();
        if(!on){since={};said=false;}
        else if(since==std::chrono::steady_clock::time_point{})since=now;
        else if(!said&&now-since>std::chrono::milliseconds(400)&&logs++<64){said=true;auto c=RE::PlayerCamera::GetSingleton();
            HAZE_DIAG_INFO("Haze first-person zoom after 0.4 s: gun={:08X} magnification={:.3f} base={:.2f} written={:.2f} worldFOV={:.2f} owned={} yielded={} putBack={}",
                gun?gun->GetFormID():0u,magnification,adsZoom.before,adsZoom.written,c?c->GetRuntimeData2().worldFOV:0.f,adsZoom.owned,adsZoom.yielded,adsZoom.held);}
    }
    if(hazeDiagOn()){   // M3 (test): what the aim zoom sees each time the ADS / view state changes
        static int lastKey=-1;static unsigned zoomLogs=0;
        const int key=(ads.active?1:0)|(adsView.ready(camera())?2:0)|(externalZoom?4:0)|(shoulderAim()?8:0)|(camera()==9?16:0)|(hazeCinemacam::held.load()?32:0);
        if(key!=lastKey&&zoomLogs++<48){lastKey=key;auto c=RE::PlayerCamera::GetSingleton();
            HAZE_DIAG_INFO("Haze ADS zoom state active={} viewReady={} external={} shoulder={} camera={} cinemacamHeld={} magnification={:.3f} worldFOV={:.2f} aimedWeapon={:08X} speedMult={:.3f}",
                ads.active,adsView.ready(camera()),externalZoom,shoulderAim(),camera(),hazeCinemacam::held.load(),magnification,c?c->GetRuntimeData2().worldFOV:0.f,
                hazeADS::aimedWeapon.load(),player()?player()->GetActorValue(RE::ActorValue::kSpeedMult):0.f);}
    }
    // Both centered crosshair renderers use the same MCM
    // selection. This is a main-thread transition, not a per-frame API write.
    const auto style=adsReticles.select(ads.active,gun?postureClass(activeIndex):6);   // R1,: the posture class
    if(!adsReticleApplied||style!=adsLastReticle){
        hazeActionHUD::crosshairStyle=style.style;hazeActionHUD::reticleScale=style.scale;hazeActionHUD::reticleColor=style.color;
        hazeActionHUD::hasPayload=false;hazeActionHUD::elapsedUpdate=.05;
        if(auto patch=GetModuleHandleW(L"HazeSmoothCamCrosshair.dll")){
            using SetStyle=void(*)(unsigned,float);
            if(auto set=reinterpret_cast<SetStyle>(GetProcAddress(patch,"HazeSetCrosshairAppearance")))set(style.style,style.scale);
            if(auto color=reinterpret_cast<void(*)(unsigned)>(GetProcAddress(patch,"HazeSetCrosshairColor")))color(style.color);
        }
        adsLastReticle=style;adsReticleApplied=true;
    }
}
void refreshReticleSettings(const char* reason){
    const hazeIni::Scope iniOnce;   // P1: each MCM ini read once for the whole refresh
    readDiagLogs();   // 1.0: first, so this refresh's own lines follow the switch
    hazeCasing::settingsChanged();
    hazeScope::readSettings();
    hazeLocation::settings();
    hazeSupply::settings();
    hazeSkill::readGrowthSetting();
    hazeSkill::readNoticeLayout();
    hud::readStyle();   // N2
    readShoulderMix();readAdsSensitivity();readAimPredict();readFixedAdsReticle1P();readAkimboCanted();readAutoPressOwned();readSightCalibration();readFpsAds();readEquipMove();readWeaponRest();readAutoCycle();readNpcGun();
    auto defaults=hazeIni::open("Data/MCM/Config/Haze_Arsenal/settings.ini");
    auto saved=hazeIni::open("Data/MCM/Settings/Haze_Arsenal.ini");
    auto count=hazeADS::readReticles(defaults,adsReticles);
    count+=hazeADS::readReticles(saved,adsReticles);
    adsReticleApplied=false;
    SKSE::log::info("Haze reticle settings sync reason={} fields={} ini files read={} reused={} AR hip={}/{} ADS={}/{} SMG hip={}/{} ADS={}/{}",reason,count,hazeIni::cache().reads,hazeIni::cache().hits,
        adsReticles.hipStyles[0],adsReticles.hipScales[0],adsReticles.aimStyles[0],adsReticles.aimScales[0],
        adsReticles.hipStyles[1],adsReticles.hipScales[1],adsReticles.aimStyles[1],adsReticles.aimScales[1]);
}
void cancelAds(bool reset){
    hazeScope::hide();
    const bool wasActive=ads.active;
    const bool hadCycleReturn=adsCycleReturn.weapon!=0;
    adsCycleReturn.clear();adsSprintEntry.clear();adsMix.clear();adsDrawWaitWeapon=0;if(reset)adsSprintFence=false;
    if(reset)ads.reset();else ads.cancel();
    publishAds();
    if(wasActive){
        dmrPose.clear();clearPoseGlobal();releaseAdsCycleHold("ADS cancelled");
        static unsigned exits=0;
        if(exits++<16&&player())HAZE_DIAG_INFO("Haze ADS exit stamina={:.2f}; ADS drain and regeneration suppression released",player()->GetActorValue(RE::ActorValue::kStamina));
    }
    if(wasActive||hadCycleReturn||reset){
        // Use current state on delivery: a delayed exit cannot undo a newer ADS
        // gesture. Facing ownership is released by updateDmrPose on the main thread.
        SKSE::GetTaskInterface()->AddTask([]{std::scoped_lock guard(lock);applyAdsCamera();});
    }
}
// Only the main update touches the engine camera. The lease is transient and
// observes the actual camera state after Force*; its return value is no receipt.
void syncAdsView(float dt){
 const bool intent=ads.active||adsCycleReturn.weapon!=0;
 if(intent&&!adsView.active()){
  // (견착/ADS 혼용): a third-person tap owes first person (returned to third person afterwards); a scope
  // gun's ADS too (the overlay is first person). A shoulder aim never takes the scope route.
  const bool scope=scopeOverlayGun()&&!shoulderAim();
  adsView.begin(camera(),scope,adsMix.kind==hazeADS::ShoulderMix::Kind::first);
 }
 // the shoulder aim a tap turned into the ADS - first person (a scope gun too; its
 // overlay / scope zoom follow from shoulderAim() being over).
 if(adsMix.switched){
  adsMix.switched=false;
  const bool first=intent&&adsView.acquireFirst();
  static unsigned logs=0;
  if(logs++<24)HAZE_DIAG_INFO("Haze shoulder/ADS mix: tap within {:.2f}s - shoulder aim becomes ADS ({})",hazeADS::ShoulderMix::tapSeconds,
      first?(scopeOverlayGun()?"first person, scope overlay":"first person"):"kept");
 }
 auto p=player();auto c=RE::PlayerCamera::GetSingleton();
 // A user's charged ADS release must launch in the view in which it was
 // aimed. Main consumes this edge below updateAds, then the pending shot owns
 // the camera until its receipt. Returning first here would change its origin.
 const bool releaseShot=ads.userExits!=deadEyeAdsExits&&
     hazeSkill::powers.kind()==haze::marksmanship::Power::deadEye;
 const bool safe=ready&&session&&p&&c&&hazeADS::ordinaryView(camera())&&!paused()&&!blockingMenu()&&
     !p->IsDead()&&!p->IsInKillMove()&&!p->IsOnMount()&&p->GetSitSleepState()==RE::SIT_SLEEP_STATE::kNormal&&
     (!c->cameraTarget||c->cameraTarget.get().get()==p)&&
     !combat::foreignCamera()&&
     !mag.reloading&&!mag.pending&&!shellExit.active()&&!releaseShot;
 const auto step=adsView.advance(camera(),intent,safe,dt);
 if(step.cancel){cancelAds();hazeSkill::cancelCharge();}
 if(step.action!=hazeADS::ViewAction::none&&c){
  adsZoom.update(false,c->GetRuntimeData2().worldFOV); // release the old view's FOV contribution first
  const int before=camera();
  // (v14 A5): remember the third-person zoom this ADS left
  if(step.action!=hazeADS::ViewAction::thirdPerson&&before==9)if(auto tp=thirdState(c))adsZoomReturn.leave(tp->targetZoomOffset);
  if(step.action==hazeADS::ViewAction::thirdPerson)c->ForceThirdPerson();else c->ForceFirstPerson();
  if(step.action==hazeADS::ViewAction::thirdPerson)adsZoomReturn.home();
  HAZE_DIAG_INFO("Haze ADS scope view request before={} target={} observed={}; awaiting actual state",before,
      step.action==hazeADS::ViewAction::thirdPerson?9:0,camera());
 }
 hazeADS::viewInput::locked.store(ads.active||adsCycleReturn.weapon!=0||adsView.blocksPOV(),std::memory_order_release);
}
void updateAds(float dt){
    syncAdsView(dt);
    restoreAdsZoom();   //
    // Only outstanding intent needs menu, graph, stamina and camera-owner
    // queries. Reuse ordinary eligibility within this update; no game state
    // affecting it is changed until the stamina consumption below.
    bool eligibilityKnown=false,eligible=false;
    const auto canAim=[&]{
        if(!eligibilityKnown){eligible=adsEligible();eligibilityKnown=true;}
        return eligible;
    };
    // (견착/ADS 혼용): a waiting third-person press becomes a tap ADS or a shoulder aim.
    if(adsMix.pending()||adsMix.provisional){   // provisional: the tap window of a started shoulder aim
        const auto id=gun?gun->GetFormID():0;
        const bool wasPending=adsMix.pending();
        const auto kind=adsMix.advance(dt,mcm::shoulderMix&&camera()==9&&adsContext(),canAim()&&adsStaminaEntry(),id,drawSettle.blocks());   // entry
        if(hazeDiagOn()&&wasPending&&!adsMix.pending()&&kind==hazeADS::ShoulderMix::Kind::none){   // M3 (test): a 3P press that started nothing
            static unsigned dropLogs=0;auto p=player();
            if(dropLogs++<24)HAZE_DIAG_INFO("Haze shoulder/ADS mix dropped weapon={:08X} camera={} context={} valid={} drawSettle={} stamina={:.1f} reloading={} cycling={} sprint={} foreignCamera={} attack={}",
                id,camera(),adsContext(),valid(),drawSettle.blocks(),p?p->GetActorValue(RE::ActorValue::kStamina):0.f,mag.reloading,mag.cycling,p&&p->IsSprinting(),
                combat::foreignCamera(),p?static_cast<unsigned>(p->GetAttackState()):0u);
        }
        if(kind!=hazeADS::ShoulderMix::Kind::none){
            ads.active=true;ads.weapon=id;ads.idle=0;
            static unsigned mixLogs=0;
            if(mixLogs++<24)HAZE_DIAG_INFO("Haze shoulder/ADS mix weapon={:08X} start={} scopeOverlayGun={}",id,
                kind==hazeADS::ShoulderMix::Kind::first?"tap ADS":"shoulder",scopeOverlayGun());
        }
    }
    // R01: an ADS press made while a DRAWSETTLE draw was still owed enters ADS once that draw settled -
    // only for the same weapon and equip serial, and (hold mode) only while the key is still held.
    if(adsDrawWaitWeapon){
        const auto id=gun?gun->GetFormID():0;
        if(ads.active||id!=adsDrawWaitWeapon||equipSerial.load(std::memory_order_acquire)!=adsDrawWaitSerial||(adsMode()==hazeADS::Mode::hold&&!ads.down))adsDrawWaitWeapon=0;
        else if(!drawSettle.blocks()){
            adsDrawWaitWeapon=0;
            const bool entered=canAim()&&adsStaminaEntry();   // entry
            if(entered){ads.active=true;ads.weapon=id;ads.idle=0;}
            static unsigned logs=0;
            if(logs++<16)HAZE_DIAG_INFO("Draw settle: ADS held during the draw weapon={:08X} entered={}",id,entered);
        }
    }
    const auto mode=adsMode();
    if(adsCycleReturn.weapon){
        const bool restoreContext=adsContext()&&valid()&&!bashPending&&!adsBashHeld&&!dodging()&&!player()->IsSprinting()&&
            !mag.fault&&(calibratingSight()||player()->GetActorValue(RE::ActorValue::kStamina)>0);   // S5
        if(adsCycleReturn.advance(mode,ads.down,restoreContext,gun?gun->GetFormID():0,
            mag.reloading||mag.cycling||mag.needsCycle||shellExit.active())&&canAim()){
            ads.active=true;ads.weapon=gun->GetFormID();ads.idle=0;
        }
    }
    if(adsSprintEntry.weapon&&adsSprintEntry.advance(dt,mode,ads.down,adsEligible(true),
        gun?gun->GetFormID():0,player()&&player()->IsSprinting())&&canAim()&&adsStaminaEntry()){   // entry
        ads.active=true;ads.weapon=gun->GetFormID();ads.idle=0;
    }
    const bool before=ads.active;
    // no toggle timeout while the sight calibration mode is on in first-person ADS with a pack gun.
    const bool calibrating=calibratingSight();   // the mode (one helper)
    const bool eligibleNow=canAim();const auto heldForm=gun?gun->GetFormID():0u;const auto adsForm=ads.weapon;const double idleBefore=ads.idle;
    // no toggle time limit (MCM fTimeout ignored); stamina / eligibility still end it.
    if(before)ads.advance(dt,mode,std::numeric_limits<double>::infinity(),eligibleNow,heldForm);
    static std::array<unsigned,4> endLogs{};
    auto logEnd=[&](unsigned why){if(!hazeDiagOn())return;static constexpr const char* names[]{"timeout","not eligible","weapon changed","stamina"};
        if(endLogs[why]++<24)HAZE_DIAG_INFO("Haze ADS ended: {} (mode={} idle={:.2f}s timeout={:.1f}s calibrating={} weapon={:08X})",names[why],
            mode==hazeADS::Mode::toggle?"toggle":"hold",idleBefore+dt,mcm::adsTimeout,calibrating,heldForm);};
    if(before&&!ads.active)logEnd(!eligibleNow?1u:heldForm!=adsForm?2u:0u);
    if(ads.active&&!calibrating){   // no ADS stamina cost / end while calibrating the sight
        const float stamina=player()->GetActorValue(RE::ActorValue::kStamina);
        // Marksmanship ADS stamina reductions scale the per-second cost.
        // x the held gun's parts / looks ads_stamina (pct).
        const float partScale=gun?std::max(.1f,hazeModRuntime::activeFor(gun).multiplier(hazeMods::Field::adsStamina)):1.f;   // >= x0.1
        const float cost=hazeADS::staminaUse(dt,mcm::adsStaminaPerSecond*hazeSkill::adsStaminaScale.load(std::memory_order_relaxed)*partScale,stamina);
        if(cost>0)player()->DamageActorValue(RE::ActorValue::kStamina,cost);
        if(stamina<=cost||player()->GetActorValue(RE::ActorValue::kStamina)<=0){ads.cancel();adsCycleReturn.clear();logEnd(3);}
    }
    if(before&&!ads.active){dmrPose.clear();if(dmrPoseGlobal)dmrPoseGlobal->value=0;releaseAdsCycleHold("ADS ended");}
    if(!ads.active&&!adsCycleReturn.weapon&&!adsSprintEntry.weapon&&!adsMix.pending())adsMix.clear();
    publishAds();
    // An acquisition is observed on the next player update, after the engine
    // has had an actor/camera update in the new view. Never authorize a shot
    // solely because ForceThirdPerson changed the id in this same call.
    if(!adsView.acquiring())syncAdsView(0);
    applyAdsCamera();
}
void readDodgeKey(){
    // Read through the game's virtual Data directory. Never alter the dodge mod.
    mcm::dodgeKey=0;std::ifstream in("Data/SKSE/Plugins/TK Dodge RE.ini");std::string line;
    while(std::getline(in,line)){
        const auto start=line.find_first_not_of(" \t");if(start==std::string::npos||line[start]==';'||line[start]=='#')continue;
        const auto eq=line.find('=',start);if(eq==std::string::npos)continue;
        auto key=line.substr(start,eq-start);key.erase(key.find_last_not_of(" \t")+1);
        if(key=="DodgeHotkey")try{auto value=std::stoi(line.substr(eq+1));if(value>1&&value<282)mcm::dodgeKey=value;}catch(...){}
    }
}
bool dodgeInput(RE::ButtonEvent* b){
    const auto code=hazeHardware::macro(b);
    return b->QUserEvent()=="Dodge"||(mcm::dodgeKey&&code==mcm::dodgeKey);
}
void discardReleasedAim(){releasedAimCleanup.reset();nativePrimary.abandonReleaseGraph();}
void invalidatePrimaryInput(){clearAkimboPreparation();akimboPlayback.clear();akimboPresses.clear();shotPosePreparation.clear();hazeSkill::movement::fireReady=false;cancelAds();discardReleasedAim();nativePrimary.cancel();physicalPrimary.reset();gunInputContext.invalidate();trigger={};held=armed=false;cycleResumeRequested=false;}
RE::FormID observedHazeWeapon(){
    auto p=player();auto object=p?p->GetEquippedObject(false):nullptr;
    if(!object)return 0;
    for(auto candidate:guns)if(candidate&&object==candidate)return candidate->GetFormID();
    return 0;
}
void observeGunInput(){
    auto p=player();auto id=observedHazeWeapon();
    auto state=p?static_cast<unsigned>(p->GetWeaponState()):0;
    if(gunInputContext.observe(id,state)){clearAkimboPreparation();akimboPresses.clear();shotPosePreparation.clear();cancelAds();discardReleasedAim();nativePrimary.observe(gunInputContext);physicalPrimary.reset();trigger={};held=armed=false;cycleResumeRequested=false;}
    drawReadyRecovery.observe(id,ufg::fullyDrawn(state));
}
void resetGunInput(){akimboPreparation.clear();akimboBurst.clear();clearAkimboAction();adsView.reset();hazeADS::viewInput::reset();shotPosePreparation.clear();cancelAds(true);adsGestures.clear();if(adsBashHeld)dispatchBashInput(false);adsBashHeld=false;releasedAimCleanup.reset();gunInputContext.reset();drawReadyRecovery.reset();nativePrimary.reset();physicalPrimary.reset();primaryBlockedBatch=false;trigger={};held=armed=offhandHeld=false;}
void cancelNativePrimary(){
    if(!nativePrimary.cleanup||!player()||paused()||blockingMenu())return;
    if(offhandHeld||bashPending||bashReleasePending||player()->IsBlocking()||player()->GetAttackState()==RE::ATTACK_STATE_ENUM::kBash){discardReleasedAim();return;}
    auto controls=RE::PlayerControls::GetSingleton();
    if(!controls||!controls->attackBlockHandler)return;
    // Engine vfunc 6 clears its held bits. Do not write CommonLib's AE runtime
    // fields: the actual 1.6.1170 held bits are +42/+43, not its +3E/+3F.
    // This call is owed ONLY by a primary down delivered for our Haze gesture.
    controls->attackBlockHandler->SetHeldStateActive(false);
    const bool ownedRelease=nativePrimary.ownedReleaseCleanup;
    const bool deferredGraph=ownedRelease&&!nativePrimary.ownedReleaseGraphCancelled&&
        gunInputContext.accepts(nativePrimary.epoch,gunInputContext.weapon)&&
        releasedAimCleanup.arm(gunInputContext,camera(),player()->IsSneaking());
    // An owned release always waits for its action and a safe idle window.
    // Held-bit cleanup is consumed now; ONLY the graph debt survives it.
    const bool stopGraph=!ownedRelease&&nativePrimary.mayStopGraph(mag.pending||mag.reloading||postShotWait>0||dodging());
    nativePrimary.cleaned();
    const auto state=player()->GetAttackState();
    const bool stopped=stopGraph&&player()->NotifyAnimationGraph("attackStop");
    HAZE_DIAG_INFO("Haze cancelled native primary gesture attack={} attackStop={} ownedActionPreserved={} deferredReleaseGraph={}; controls unchanged",static_cast<unsigned>(state),stopped,!stopGraph,deferredGraph);
}
void beginGunInput(RE::InputEvent* events){
    std::scoped_lock guard(lock);primaryBlockedBatch=false;adsBlockedBatch=false;
    observeGunInput();
    for(auto e=events;e;e=e->next)if(auto b=e->AsButtonEvent();b&&b->IsDown()&&
       (b->QUserEvent()=="Sprint"||dodgeInput(b)||mcm::readyWeaponInput(b))){
        adsBlockedBatch=true;
        const bool sprint=b->QUserEvent()=="Sprint";
        const bool ownPose=adsReadyPoseOwned||(releasedAimCleanup.pending&&releasedAimCleanup.weapon==gunInputContext.weapon)||
            (dmrPose.weapon==gunInputContext.weapon&&dmrPose.remaining>0);
        auto p=player();
        const bool safe=p&&valid()&&!dodging()&&!p->IsInKillMove()&&!p->IsBlocking();
        const bool busy=held||trigger.down||trigger.tap||mag.pending||mag.reloading||mag.cycling||mag.needsCycle||
            shellExit.active()||shellReload.active()||bashPending||bashReleasePending||adsBashHeld||postShotWait>0;
        const unsigned attack=p?static_cast<unsigned>(p->GetAttackState()):0;
        cancelAds();
        if(sprint){
            // Release our idle BowDraw before the native sprint-down is tested.
            // Previously it waited for the next update + 0.1s, losing that edge.
            dmrPose.clear();if(dmrPoseGlobal)dmrPoseGlobal->value=0;
            if(hazeADS::sprintMayReleasePose(ownPose,safe,busy,attack)){
                const bool stopped=p->NotifyAnimationGraph("attackStop");
                if(stopped){adsReadyPoseOwned=false;adsReadyPoseWeapon=0;discardReleasedAim();}
                HAZE_DIAG_INFO("Haze sprint ready-pose release weapon={:08X} attack={} accepted={}; original Sprint input preserved",gunInputContext.weapon,attack,stopped);
            }
        }
    }
    // Read both physical off-hand edges before deciding whether the native
    // primary can be cancelled. Its engine reset affects both held bits.
    for(auto event=events;event;event=event->next)if(auto b=event->AsButtonEvent()){
        const bool offhand=b->QUserEvent()=="Left Attack/Block";
        const auto key=(static_cast<std::uint64_t>(b->GetDevice())<<32)|b->GetIDCode();
        if(ufg::inputDiscardsReleasedAim(b->QUserEvent()=="Right Attack/Block"&&b->IsDown(),offhand&&b->IsPressed(),
            offhand&&(adsContext()||adsGestures.contains(key))))discardReleasedAim();
        if(!akimboWeapon()&&b->QUserEvent()=="Left Attack/Block"&&(b->IsDown()||b->IsUp()))offhandHeld=!adsContext()&&b->IsPressed();
    }
    if(gunInputContext.weapon&&fullyDrawn()&&mcm::readyWeaponBatch(events)){
        primaryBlockedBatch=true;invalidatePrimaryInput();drawReadyRecovery.pause();
    }
    cancelNativePrimary();
}
