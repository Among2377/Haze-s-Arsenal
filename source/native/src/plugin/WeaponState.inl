bool validAmmo() {
    // R5: a class-changed instance uses its class caliber (the form keeps its own keyword, D4).
    return ammo&&caliber&&player()->GetCurrentAmmo()==ammo&&(gun->HasKeyword(caliber)||effectiveAmmo(activeIndex)!=profileRow(activeIndex).cal)&&ammo->HasKeyword(caliber);
}
hazeShotgun::Context shotgunContext() {
    return {fireSession,gun?gun->GetFormID():0,
        camera()==0?hazeShotgun::View::FirstPerson:hazeShotgun::View::ThirdPerson,
        session&&equipped()};
}
// the held gun's selector. nativeMode: the gun's own mode (table / row), hazeAttach numbering.
std::uint8_t nativeMode(){
    if(const auto* sg=shotgunOfSlot(activeIndex);sg&&!hazePacks::leverShotgun(activeIndex))return sg->action==hazeShotgun::ActionType::Pump?hazeAttach::pump:sg->action==hazeShotgun::ActionType::SemiAutomatic?hazeAttach::semi:hazeAttach::automatic;
    const auto m=profileRow(activeIndex).mode;return m==ufg::FireMode::bolt?hazeAttach::bolt:m==ufg::FireMode::automatic?hazeAttach::automatic:hazeAttach::semi;
}
// The mode without the selector: the instance action or the native mode.
std::uint8_t ownMode(const hazeMods::Modifiers& m){
    const auto u=hazeMods::usableAction(m,profileRow(activeIndex).mode==ufg::FireMode::bolt,shotgunOfSlot(activeIndex)!=nullptr);
    return u?*u:nativeMode();
}
// follow-up 2: the hip-shot ADS pose of the held instance = its effective class and
// its own action without the selector; Minigun idle / akimbo stay with the base id. POSE ready is checked by the callers.
hazePose::Profile poseProfile(){
    auto p=hazePose::profileOf(profileRow(activeIndex).id);
    if(hazePacks::replacedSlot(activeIndex))p.keepsIdle=false;   // R2: a replaced Minigun has its own idle / motion
    if(!gun)return p;
    p.cls=postureClass(activeIndex);   // the posture class
    p.automatic=ownMode(hazeModRuntime::activeFor(gun))==hazeAttach::automatic;
    p.owned=mcm::autoPressOwned.load()&&mcm::adsEnabled&&(p.cls==0||p.cls==1)&&!heldShotgun();   // (MCM [AutoPressOwned])
    return p;
}
// (relay): a POSE-ready pack gun keeps its own idle in its views - except a
// third-person, sneaking, moving, non-ADS shot, which takes the core hip-shot ADS pose (its sneak-move idle lowered the
// muzzle). POSE|..|sneakmove|own keeps the idle there too.
bool packOwnIdle(){
    if(camera()==0)if(const auto* v=hazeCoreView::of(gun);v&&v->hipReady)return true;
    if(!hazePacks::readyIdle(activeIndex,camera()))return false;
    const auto p=player();
    const bool sneakMoveHip=camera()==9&&!ads.active&&p&&p->IsSneaking()&&p->IsMoving();
    return !sneakMoveHip||hazePacks::sneakMoveOwn(activeIndex);
}
hazeAttach::Ring selectorRing(const hazeMods::Modifiers& m){
    // the receiver look's list, else the pack's BASE selector, else the own mode (hazeAttach::ring).
    return hazeAttach::ring(ownMode(m),m.selector?*m.selector:hazePacks::baseSelector(activeIndex),profileRow(activeIndex).mode==ufg::FireMode::bolt,shotgunOfSlot(activeIndex)!=nullptr);
}
// Safe, or the selected mode (old saves / never changed: the own mode).
std::uint8_t selectorState(){
    if(!gun)return hazeAttach::unset;
    const auto m=hazeModRuntime::activeFor(gun);
    return hazeAttach::current(selectorRing(m),hazeModRuntime::storedSelector(gun,activeInstance),ownMode(m));
}
bool safeSelected(){return gun&&selectorState()==hazeAttach::safe;}
const char* modeText(std::uint8_t m){return m==hazeAttach::safe?HZT("안전"):m==hazeAttach::automatic?HZT("자동"):m==hazeAttach::semi?HZT("반자동"):m==hazeAttach::pump?HZT("펌프"):HZT("볼트");}
// R3: the held instance's action (part / look `action set`), nullopt = the gun's own. Not on bolt / lever guns
// (G2: not switchable); pump only on a shotgun base. NPCs and the registry keep the base (RegistryPolicy).
// a selector mode other than the own mode wins (safe keeps the own mode; the shot is blocked elsewhere).
std::optional<std::uint8_t> heldAction(){
    if(!gun||akimboWeapon())return std::nullopt;
    const auto& row=profileRow(activeIndex);
    const auto m=hazeModRuntime::activeFor(gun);
    const auto usable=hazeMods::usableAction(m,row.mode==ufg::FireMode::bolt,shotgunOfSlot(activeIndex)!=nullptr);
    const auto own=usable?*usable:nativeMode();
    const auto s=hazeAttach::current(selectorRing(m),hazeModRuntime::storedSelector(gun,activeInstance),own);
    if(s==hazeAttach::safe||s==own||s==hazeAttach::bolt)return usable;
    return s;
}
bool pumpWeapon(){const auto a=heldAction();return a?*a==2:hazeShotgun::pumpAction(shotgunOfSlot(activeIndex));}
// R10: a pack SHOTGUN line decides shells / magazine; revolvers and pack tube rifles as before.
bool shellWeapon(){
    if(ufg::revolver(profileRow(activeIndex).id))return true;
    if(const auto* sg=shotgunOfSlot(activeIndex))return sg->reload==hazeShotgun::ReloadType::ShellByShell;
    return hazePacks::tubeFeed(activeIndex);   // P4a: pack tube rifle
}
// (Shotgun P1): a charge cycle (CHAMBER open|shotgun) completes with the ordinary proof, also on a pump gun.
bool dedicatedShotgunReload(){return (mag.cycling&&pumpWeapon()&&!reloadCharge)||shellReload.active();}
bool automaticWeapon(){if(const auto a=heldAction())return *a==0;const auto sg=heldShotgun();return sg?hazeShotgun::automaticAction(sg):profileRow(activeIndex).mode==ufg::FireMode::automatic;}
ufg::FireMode fireMode(){if(const auto a=heldAction())return *a==0?ufg::FireMode::automatic:ufg::FireMode::semi;const auto sg=hazePacks::leverShotgun(activeIndex)?nullptr:heldShotgun();return sg?(hazeShotgun::automaticAction(sg)?ufg::FireMode::automatic:ufg::FireMode::semi):profileRow(activeIndex).mode;}
bool cyclingWeapon(){return profileRow(activeIndex).mode==ufg::FireMode::bolt||pumpWeapon()||
    (mag.needsCycle&&hazeChamber::chargeAction(chamberTraits(activeIndex)));}   // an owed charging handle
// R9: the held instance is converted to the shotgun class (class field) on a gun without a shotgun table.
bool convertedShotgun(){
    if(!gun||shotgunOfSlot(activeIndex))return false;
    const auto c=hazeModRuntime::activeFor(gun).cls;return c&&*c==hazeShotgun::shotgunClass;
}
bool shotgunPayloadSupported(){
    if(!heldShotgun()&&!convertedShotgun())return true;   // R9: converted pellets carry no payload either
    auto p=player();auto entry=p?p->GetEquippedEntryData(false):nullptr;
    return entry&&entry->object==gun&&!entry->IsEnchanted()&&!entry->IsPoisoned();
}
int inventoryCount(RE::TESBoundObject* form) {
    if(!player()||!form) return 0;
    // Count one form without allocating/copying the entire inventory map per shot.
    const int owed=form==owedAmmo?owedCount:0;   // the rounds a repaired shot still owes
    auto changes=player()->GetInventoryChanges();
    if(changes)return std::max(0,changes->GetCount(form,[](const RE::InventoryEntryData*){return true;})-owed);
    auto container=player()->GetContainer();return container?std::max(0,container->GetObjectCount(form)-owed):0;
}
// remove the owed rounds in one call (main thread, under the state lock).
void flushOwedAmmo(){
    if(owedCount>0&&owedAmmo&&player()){player()->RemoveItem(owedAmmo,owedCount,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
        if(owedFlushes++<8||owedFlushes%256==0)HAZE_DIAG_INFO("Shot consumption repaired in one removal: {} round(s) of {:08X} (flush {})",owedCount,owedAmmo->GetFormID(),owedFlushes);}
    owedCount=0;owedAmmo=nullptr;
}
int stock() {return inventoryCount(ammo);}
ufg::HudClock hudClock;
std::atomic_bool hudStockDirty=true;
int hudStock=0;
double hudStockAge=1;
bool blockingMenuNow() {
    // "HUD Menu" interned once as well (this runs several times per update and per input event).
    static const RE::BSFixedString hudMenu("HUD Menu");
    auto ui=RE::UI::GetSingleton();if(!ui||ui->GameIsPaused()||!ui->IsMenuOpen(hudMenu))return true;
    // Retain interned names instead of acquiring/releasing the global string
    // cache for every menu on each input/update query. State stays live.
    static const std::array<RE::BSFixedString,17> names{"Console","InventoryMenu","MagicMenu","ContainerMenu","BarterMenu","Crafting Menu","MapMenu","Journal Menu","Dialogue Menu","FavoritesMenu","Loading Menu","Main Menu","TweenMenu","Book Menu","Lockpicking Menu","Sleep/Wait Menu","RaceSex Menu"};
    for(const auto& name:names)
        if(ui->IsMenuOpen(name))return true;
    return hud::api&&hud::api->HasAnyActiveFocus();
}
// inside one update the menu state is read once (about 22 calls a frame); input events and
// other threads read it live.
bool menuFrameActive=false,menuFrameKnown=false,menuFrameValue=false;
struct MenuFrame{MenuFrame(){menuFrameActive=true;menuFrameKnown=false;}~MenuFrame(){menuFrameActive=false;menuFrameKnown=false;}
 MenuFrame(const MenuFrame&)=delete;MenuFrame& operator=(const MenuFrame&)=delete;};
bool blockingMenu() {
    if(menuFrameActive&&onMainThread()){if(!menuFrameKnown){menuFrameValue=blockingMenuNow();menuFrameKnown=true;}return menuFrameValue;}
    return blockingMenuNow();
}
void routeSneak(RE::SneakHandler* handler,RE::ButtonEvent* event,RE::PlayerControlsData* data) {
    std::scoped_lock guard(lock);
    if(!event)return;
    auto device=event->GetDevice();auto key=event->GetIDCode();
    auto identity=(std::uint64_t(static_cast<unsigned>(device))<<32)|key;
    bool defer=ready&&valid()&&(mag.reloading||deferredPosture.ready);
    if(defer&&event->IsDown()) {
        swallowedSneak.insert(identity);postureDevice=device;postureKey=key;
        deferredPosture.press(player()->IsSneaking());
        HAZE_DIAG_INFO("Reload posture queued targetSneak={} loaded={}",*deferredPosture.target,mag.loaded);
        return;
    }
    if(swallowedSneak.contains(identity)) {
        if(event->IsDown())swallowedSneak.erase(identity); // Fresh press also clears a missed up during menus.
        else {if(event->IsUp())swallowedSneak.erase(identity);return;}
    }
    originalSneak(handler,event,data);
}
void applyDeferredPosture() {
    if(!deferredPosture.ready)return;
    auto controls=RE::PlayerControls::GetSingleton();auto map=RE::ControlMap::GetSingleton();
    if(!valid()||mag.reloading||!controls||!controls->sneakHandler||!map||!map->IsSneakingControlsEnabled()) {
        deferredPosture.cancel();HAZE_DIAG_INFO("Reload posture discarded: context unavailable");return;
    }
    auto target=deferredPosture.take(player()->IsSneaking());if(!target)return;
    auto down=RE::ButtonEvent::Create(postureDevice,RE::BSFixedString("Sneak"),postureKey,1.f,0.f);
    auto up=RE::ButtonEvent::Create(postureDevice,RE::BSFixedString("Sneak"),postureKey,0.f,.01f);
    // Deliver one completed toggle through the original engine sneak handler.
    // No stance flag writes or animation shortcuts; normal engine gates apply.
    bool accepted=down&&up&&controls->sneakHandler->CanProcess(down);
    if(accepted){originalSneak(controls->sneakHandler,down,&controls->data);originalSneak(controls->sneakHandler,up,&controls->data);}
    if(down){down->~ButtonEvent();RE::free(down);}if(up){up->~ButtonEvent();RE::free(up);}
    HAZE_DIAG_INFO("Reload posture dispatched accepted={} targetSneak={} observedSneak={} loaded={}",accepted,*target,player()->IsSneaking(),mag.loaded);
}
void installDeferredPosture() {
    // SE/AE SneakHandler ProcessButton slot 4, verified for both supported profiles.
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_SneakHandler[0]};originalSneak=table.write_vfunc(hazeRuntime::slot::sneakProcess,routeSneak);
    SKSE::log::info("Reload deferred posture input hook installed");
}
void updateReticleGap(float dt,bool visible) {
    using SetGap=void(*)(unsigned);
    static const auto setGap=[]()->SetGap{
        const auto patch=GetModuleHandleW(L"HazeSmoothCamCrosshair.dll");
        return patch?reinterpret_cast<SetGap>(GetProcAddress(patch,"HazeSetCrosshairGap")):nullptr;
    }();
    static ufg::HudClock clock;
    static RE::TESObjectWEAP* sampledGun=nullptr;
    static decltype(fireSession) sampledSession{};
    static bool sampledAds=false,sampledFixed=false;
    auto publish=[](unsigned gap){
        if(hazeActionHUD::reticleGap==gap)return;
        hazeActionHUD::reticleGap=gap;
        if(setGap)setGap(gap);
    };
    const bool renderer=hazeActionHUD::externalReticle?setGap!=nullptr:
        hazeActionHUD::api&&hazeActionHUD::domReady.load();
    if(!visible||!adsReticles.dynamicSpread||!renderer){
        sampledGun=nullptr;clock.elapsed=0;
        publish(0);return;
    }
    // (MCM [FixedAdsReticle1P]): first-person ADS keeps the base size; shoulder ADS and hip fire follow the spread.
    const bool fixed=mcm::fixedAdsReticle1P.load()&&ads.active&&camera()==0;
    const bool changed=sampledGun!=gun||sampledSession!=fireSession||sampledAds!=ads.active||sampledFixed!=fixed;
    if(!clock.advance(dt)&&!changed)return;
    clock.elapsed=0;
    sampledGun=gun;sampledSession=fireSession;sampledAds=ads.active;sampledFixed=fixed;
    if(fixed){publish(ufg::reticleGap(adsReticles.baseGap,0.f,adsReticles.spreadDisplayScale));return;}
    const auto cone=ballistics::previewSpread(player(),gun);
    if(cone||changed)publish(ufg::reticleGap(adsReticles.baseGap,cone.value_or(0.f),adsReticles.spreadDisplayScale));
}
// N2: the ammo HUD names the held instance like the Y wheel
// (tier, [Mod N], class tag). Re-read on a gun change and every 10 HUD ticks (0.5 s), not per tick.
const std::string& hudGunName(RE::TESObjectWEAP* g,std::string_view fallback){
    static std::uint32_t form=0;static unsigned ticks=0;static std::string cached;
    const auto id=g?g->GetFormID():0;
    if(id==form&&++ticks<10&&!cached.empty())return cached;
    form=id;ticks=0;
    std::string s=g&&g->GetName()?g->GetName():"";
    const auto a=std::atomic_load(&hazeModRuntime::published);
    const auto* in=g&&a&&a->id&&a->weapon==id?hazeModRuntime::find(a->id):nullptr;
    if(in&&in->weapon==id)s=hazeModRuntime::currentName(g,*in);
    else if(auto x=g?hazeModRuntime::wornList(g):nullptr)if(auto t=x->GetByType<RE::ExtraTextDisplayData>();t&&t->displayName.c_str()&&*t->displayName.c_str())s=t->displayName.c_str();
    cached=s.empty()?std::string(fallback):std::move(s);
    return cached;
}
void updateHud(float dt,float realDt) {
    const bool allowed=ready&&session&&!paused()&&!blockingMenu()&&equipped()&&!player()->IsDead();
    hazeSkillHUD::update(allowed);
    const bool cameraOwned=combat::foreignCamera();
    const bool shellProgress=shellWeapon()&&!mag.cycling&&(shellReload.active()||(shellExit.active()&&shellHudCompleting));
    const bool scopeAllowed=hazeScope::eligible(allowed&&!cameraOwned,allowed&&player()->IsWeaponDrawn()&&!player()->IsOnMount(),camera()==0,ads.active&&adsView.ready(camera())&&!shoulderAim(),mag.reloading||mag.cycling||shellReload.active()||shellExit.active(),hazeScope::supported(profileRow(activeIndex),hazeModRuntime::overlayFor(gun)));   // no overlay on a second sight
    // an owed but not started bolt / lever cycle (Need Cycling) keeps the scope overlay.
    {   // the held instance's Y menu reticle, else the MCM style
        const auto held=std::atomic_load(&hazeModRuntime::published);
        hazeScope::styleOverride.store(held&&gun&&held->id&&held->weapon==gun->GetFormID()&&held->reticle?static_cast<int>(held->reticle)-1:-1,std::memory_order_relaxed);
        // the sight switch waits for the end of ADS, then applies the wanted one
        hazeModRuntime::adsHeld.store(ads.active,std::memory_order_relaxed);
        if(!ads.active&&held&&held->id&&held->altWant!=held->altAim)hazeModRuntime::refresh();
    }
    hazeScope::update(scopeAllowed,gun?gun->GetFormID():0);
    const bool hudAllowed=allowed&&player()->IsWeaponDrawn()&&!player()->IsOnMount()&&!cameraOwned&&(camera()==0||camera()==9);
    const bool scoped=hazeScope::active(gun?gun->GetFormID():0);
    // after a first-person scope that began in third person (ADS end, weapon change), the 3D stays hidden until the
    // camera is third person again (at most 1 s: a return the lease must defer, e.g. a reload, shows the 3D) so the 1P gun
    // never flashes in.
    static float returnHold=0;
    const bool returning=hazeScopeHide::on&&adsView.restoring()&&adsView.originalView()==9&&camera()!=9&&!blockingMenu();
    returnHold=returning?returnHold+std::max(0.f,realDt):0.f;
    hazeScopeHide::update(player(),(scoped&&allowed)||(returning&&returnHold<1.f));   // the player 3D never covers the scope
    updateReticleGap(realDt,hudAllowed&&!scoped);
    hazeActionHUD::update(dt,hudAllowed,mag.reloading||shellProgress,mag.cycling,startPending,mag.elapsed,mag.minimum+.12,shellProgress,mag.loaded,mag.capacity,scoped);
    hazeHitMarker::update(scoped);
    vanillaAmmo::requested.store(hud::available()&&ready&&session&&equipped());
    if(!hud::available())return;
    if(!ready||!session||!equipped()||player()->IsDead()){hud::activity.clear();hud::hide();return;}
    if(paused()){hud::hide();return;}
    bool recent=hud::activity.advance(dt,held||mag.pending||mag.reloading);
    if(!ufg::showGunHud(hud::visibilityMode,player()->IsWeaponDrawn(),player()->IsInCombat(),recent)){hud::hide();return;}
    if(!hudClock.advance(dt))return;
    if(blockingMenu()){hud::hide();return;}
    hudStockAge+=.05;
    if(hudStockDirty.exchange(false)||hudStockAge>=1){hudStock=stock();hudStockAge=0;}
    const int totalLoaded=mag.loaded+akimboOtherLoaded();
    auto status=ufg::hudStatus(totalLoaded,hudStock,validAmmo(),mag.reloading,mag.fault||(akimboWeapon()&&otherMagazine().fault),mag.needsCycle&&(pumpWeapon()||mag.cycleBlocked));
    auto ammoName=ufg::ammoMaterialLabel(ammo==activeSilver);
    if(akimboWeapon())hud::publish(totalLoaded,ufg::reserveAmmo(totalLoaded,hudStock),profileIndex(),static_cast<int>(status),ammoName&&ammoName[0]?ammoName:"Ammo",mag.capacity,hudGunName(gun,profileRow(activeIndex).name),mag.cycling,mag.overflowLimit+mag.chamber(),loadedRight(),loadedLeft());
    else hud::publish(ufg::hudRounds(mag.loaded,hudStock,mag.capacity,mag.overflowLimit+mag.chamber()),ufg::reserveAmmo(mag.loaded,hudStock),profileIndex(),static_cast<int>(status),ammoName&&ammoName[0]?ammoName:"Ammo",mag.capacity,hudGunName(gun,profileRow(activeIndex).name),mag.cycling,mag.overflowLimit+mag.chamber());
}
void updateDmrPose(float dt) {
    {   // H01: the DRAWSETTLE gun's draw completion (ADS waits for it)
        const auto* pg=gun?hazeRegistry::packModel(gun):nullptr;const bool was=drawSettle.blocks();
        drawSettle.observe(gun?gun->GetFormID():0,equipSerial.load(std::memory_order_acquire),pg&&pg->drawSettle>0&&session,fullyDrawn(),dt,pg?pg->drawSettle:0);
        if(was&&!drawSettle.blocks()){static unsigned logs=0;if(logs++<16)HAZE_DIAG_INFO("Draw settle: {} after the draw (weapon={:08X} view={} waited={:.3f}s)",   // R01
            drawSettle.timedOut?"timeout (no HazeDrawSettled marker)":drawSettle.weapon?"marker":"ended (holster / weapon / session)",gun?gun->GetFormID():0,camera(),drawSettle.waited);}
    }
    const auto pose=poseProfile();   // follow-up 2: effective class / own action
    bool allowed=ready&&session&&valid()&&!blockingMenu()&&hazePose::holdView(camera(),pose)&&!mag.reloading&&!mag.cycling&&!bashPending&&!dodging()&&player()->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash;
    const auto local=profileRow(activeIndex).id;
    const bool adsPose=ads.active&&!hazePose::keepsIdlePose(pose);   // R2: the profile
    const bool active=dmrPose.advance(dt,local,pose,allowed,held);
    // R01: the POSE-ready pack facing (no OAR layer value; the ADS facing below owns aiming).
    const bool packTurn=packFacing.advance(dt,gun?gun->GetFormID():0,activeInstance,fireSession,allowed&&!ads.active&&camera()==9&&packOwnIdle());
    // The pump's held aim is a preparation pose, independent of a prior shot.
    // Native release fencing still owns the trigger; this only chooses OAR clips.
    const bool pumpAim=hazeShotgun::pumpHeldAim(pumpWeapon(),
        ready&&session&&valid()&&!blockingMenu()&&!bashPending&&!dodging()&&(camera()==0||camera()==9)&&
        !player()->IsSprinting()&&player()->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash,
        held,mag.loaded,mag.reloading||shellExit.active(),mag.pending!=0,mag.needsCycle);
    // OAR can distinguish the ADS locomotion layer without introducing an
    // undeclared Havok graph variable or changing any ESP/FormID.
    // the post-shot hold uses the ADS layer (2) in both stances; only the pump held aim keeps 1.
    float value=((hazePose::adsReadyView(camera(),pose)&&ads.active)||active)?2.f:pumpAim?1.f:0.f;
    if(dmrPoseGlobal&&dmrPoseGlobal->value!=value)dmrPoseGlobal->value=value;
    const bool cameraOwned=combat::foreignCamera();
    // The braced Minigun clips use the shared yaw path while firing in
    // either aiming mode and stance, independently of the raised OAR layer.
    const bool bracedFacing=allowed&&!mag.fault&&hazePose::bracedFiringFacing(pose,
        mag.pending!=0||(((held&&armed)||trigger.tap)&&mag.loaded>0))&&validAmmo();
    hazeShotgunFacing::update(camera()==9&&allowed&&(bracedFacing||adsPose||pumpAim||(active&&hazePose::hipPose(pose))||packTurn||(active&&hazeShotgun::automaticAction(heldShotgun())&&
        (held||postShotWait>0)))&&!cameraOwned&&!player()->IsSprinting()&&!player()->IsSwimming()&&!player()->IsStaggered());
}
struct HudAfterTick {float dt,realDt;~HudAfterTick(){updateDmrPose(dt);updateHud(dt,realDt);}};
