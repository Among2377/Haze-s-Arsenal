constexpr auto plugin="Haze_Arsenal.esp";
static_assert(static_cast<unsigned>(RE::WEAPON_STATE::kDrawn)==3);
static_assert(static_cast<unsigned>(RE::ATTACK_STATE_ENUM::kBowAttached)==9);
constexpr std::uint32_t recordID=0x5546474D;
// (C step 2): every state variable of this namespace is read and
// written on the game's main thread only. Threads that are not the main thread (animation graph jobs, Papyrus VM,
// script-driven equip/container events) hand their work to the main thread (onMain / AddTask) and never touch this
// state. `lock` therefore only serialises the main thread with itself (recursive: NotifyAnimationGraph may deliver a
// graph event inline) and with the SKSE save/load callbacks; no other thread waits on it.
std::recursive_mutex lock;
hazeThread::MainThreadIdentity mainThreadIdentity;
std::uint32_t engineMainThread(){const auto engine=RE::Main::GetSingleton();return engine?engine->threadID:0u;}
std::uint32_t expectedMainThread(){return mainThreadIdentity.expected(engineMainThread());}
bool onMainThread(){return mainThreadIdentity.accepts(GetCurrentThreadId(),engineMainThread());}
void observePlayerMainThread(){
    const auto current=GetCurrentThreadId();const auto engine=engineMainThread();
    const bool accepted=mainThreadIdentity.observePlayerUpdate(current,engine);
    static std::atomic_bool observed=false;
    if(!observed.load(std::memory_order_relaxed)&&!observed.exchange(true,std::memory_order_relaxed))
        SKSE::log::info("Haze engine main thread: playerUpdate={} engineMain={} owner={} accepted={} fallback={}",current,engine,expectedMainThread(),accepted,!engine);
}
// Run now when already on the main thread (keeps the old synchronous order), else queue the same work for it.
template<class F> void onMain(F&& f){if(onMainThread())f();else SKSE::GetTaskInterface()->AddTask(std::function<void()>(std::forward<F>(f)));}
std::atomic_uint offMainWarnings=0;
void requireMain(const char* where){if(!onMainThread()&&expectedMainThread()&&offMainWarnings.fetch_add(1)<8)SKSE::log::warn("Haze state touched off the main thread: {} current={} expected={} engineMain={}",where,GetCurrentThreadId(),expectedMainThread(),engineMainThread());}
// input batches the engine delivered on another thread (its loading-screen thread pumps input at 15 Hz while the
// main thread loads - 12-13 log: startup and every load). They are counted and left alone; the main update reports the
// count once the screen is gone, so a batch off the main thread during play would show up as repeated report lines.
std::atomic_uint64_t offMainInputSkipped=0;std::atomic_uint32_t offMainInputThread=0;
void reportOffMainInput(){
    static unsigned lines=0;const auto n=offMainInputSkipped.exchange(0,std::memory_order_relaxed);
    if(hazeDiagOn())if(n&&lines<64){++lines;SKSE::log::info("Haze input batches delivered off the main thread skipped={} thread={} (loading screen; nothing applies there)",n,offMainInputThread.load(std::memory_order_relaxed));}   // test builds only
}
// (12-14 log): with a session live, input batches also came on worker threads (one the SKSE task thread) for about
// 3 s after a load - the 8-warning cap hid whether they go on. Test builds count every such batch and report once a
// minute while there are any (and one line when they stop), so a play log tells "only after a load" from "all the time".
std::atomic_uint64_t offMainInputLive=0;std::atomic_uint32_t offMainInputLiveThread=0;
// (review S1, test builds): does an off-main input batch really run while the player update runs? An overlap is
// counted when a batch starts inside the update, or the update starts while a batch is still in its handler.
std::atomic_bool playerUpdateRunning=false;std::atomic_int offMainInputActive=0;std::atomic_uint64_t offMainInputOverlap=0;
struct OffMainInputActive{OffMainInputActive(){offMainInputActive.fetch_add(1,std::memory_order_acq_rel);}~OffMainInputActive(){offMainInputActive.fetch_sub(1,std::memory_order_acq_rel);}};
void reportOffMainLive(){
    if(!hazeDiagOn())return;
    using clock=std::chrono::steady_clock;static auto next=clock::now()+std::chrono::seconds(60);static std::uint64_t total=0;static bool any=false;
    const auto now=clock::now();if(now<next)return;next=now+std::chrono::seconds(60);
    const auto n=offMainInputLive.exchange(0,std::memory_order_relaxed);total+=n;
    const auto overlap=offMainInputOverlap.exchange(0,std::memory_order_relaxed);static std::uint64_t overlapTotal=0;overlapTotal+=overlap;
    if(n){any=true;HAZE_DIAG_INFO("Haze input batches off the main thread during play: last minute={} total={} lastThread={} overlapping the player update: last minute={} total={} (handled under the lock)",n,total,offMainInputLiveThread.load(std::memory_order_relaxed),overlap,overlapTotal);}
    else if(any){any=false;HAZE_DIAG_INFO("Haze input batches off the main thread during play: none in the last minute (total={})",total);}
}
// Bumped synchronously by an off-main equip event, before its deferred handling runs: input edges queued earlier
// must not outlive the equipment transition (the old code invalidated them under the lock on the event thread).
std::atomic<std::uint64_t> equipSerial=0;
// B1: the Papyrus fallback shot is checked on the main thread before dispatch. The VM's AuthorizeShot
// only claims the armed token (low 32 bits; bit 32 = claimed). The main thread revokes an unclaimed token when the shot
// became invalid, and turns a claimed token into mag.authorize() (settleArmed). No engine call on the VM thread.
ufg::ShotHandshake armedShot;   // ShotHandshake.h (tests/shot_handshake.cpp)
// the shot in flight, readable by launch callbacks on any thread (ShotTransaction.h).
ufg::ShotTransaction shotTx;
std::mutex launchLeaseLock;   // leaf lock: guards only the shotgun launch lease (no calls inside)
void settleArmed(bool final=false);   // ReloadFire.inl
// UFGN_Settings.Status is answered from this text; the main thread refreshes it.
std::mutex statusLock;std::string statusText; // empty until the first main-thread refresh; mcmStatus shows the translated pending text
void refreshStatus();
// ---- [Magazine / reload / fire] owner: main thread ----
ufg::Magazine mag;
ufg::ReloadRecovery reloadRecovery;
ufg::MagazineRecoveryQueue magazineRecovery;
void pumpMagazineRecovery(bool menuBlocked);
std::array<ufg::Magazine,hazeRegistry::slots> ledger;
std::array<ufg::Magazine,hazeRegistry::slots> leftLedger;
hazeAkimbo::Hand activeHand=hazeAkimbo::Hand::right;
hazeAkimbo::Presses akimboPresses;
hazeAkimbo::FirePreparation akimboPreparation;
hazeAkimbo::Burst akimboBurst;
hazeAkimbo::Playback akimboPlayback;
hazeAkimbo::ReloadProof akimboReloadProof;
bool akimboReloadChain=false,akimboReloadNext=false;

RE::TESGlobal* akimboActionGlobal=nullptr;
RE::SpellItem* akimboAbility=nullptr;
hazeAkimbo::AbilityState akimboAbilityState;
std::uint64_t akimboAbilityEquipRevision=0;
bool akimboWeapon();
void clearAkimboAction(){if(akimboActionGlobal)akimboActionGlobal->value=0;akimboPlayback.clear();}
void publishAkimboMask(unsigned mask){if(akimboActionGlobal)akimboActionGlobal->value=static_cast<float>(hazeAkimbo::visualAction(mask,mcm::akimboCanted.load(std::memory_order_relaxed),akimboPlayback.holding()));}
void publishAkimboAction(bool reload){
 if(reload){akimboPlayback.clear();if(akimboActionGlobal)akimboActionGlobal->value=static_cast<float>(hazeAkimbo::action(activeHand,true));}
 else publishAkimboMask(akimboBurst.active?akimboBurst.visual:hazeAkimbo::bit(activeHand));
}

std::array<RE::TESObjectWEAP*,hazeRegistry::slots> guns{}; // originals [0,46), registered extras after
std::size_t activeIndex=0; // slot; behaviour comes from its profile row
std::uint32_t activeInstance=0; // magazine owner: 0 = the slot's shared ledger, >0 = modified instance
const Variant& profileRow(std::size_t slot){if(auto pack=hazePacks::row(slot))return *pack;return variants[hazeRegistry::profileOfSlot(slot)];}   // pack row
// P3: the 0.99.9 chamber / charging-handle / insert-only rules of a slot (a pack gun: its CHAMBER / CLIP).
// R1: the two meanings of the old `cal`. effectiveClass = the gun class (perks, ADS, reticle, press-to-fire,
// recoil, AR +1, two hands); effectiveAmmo = the ammunition class (standard / silver ammo, caliber, casings, saved rounds).
// Phase 1: the gun's own values (core: cal; pack: perkClass / ammo). The instance `class` field applies from phase 3.
// Phase 3: an owner's instance class (class field) - the held one from the published state, else computed.
std::optional<std::uint8_t> instanceClass(std::uint32_t instance){
    if(!instance)return std::nullopt;
    if(const auto a=std::atomic_load(&hazeModRuntime::published);a&&a->id==instance)return a->mods.cls;
    if(auto in=hazeModRuntime::find(instance))return hazeModRuntime::modifiersOf(*in).cls;
    return std::nullopt;
}
// pose|set|long of the instance
bool instanceLongPose(std::uint32_t instance){
    if(!instance)return false;
    if(const auto a=std::atomic_load(&hazeModRuntime::published);a&&a->id==instance)return a->mods.pose&&*a->mods.pose==hazeMods::poseLong;
    if(auto in=hazeModRuntime::find(instance)){const auto p=hazeModRuntime::modifiersOf(*in).pose;return p&&*p==hazeMods::poseLong;}
    return false;
}
// (Glock 18C): ammo|set|<class> of the instance - its ammunition class wins over the instance class
std::optional<std::uint8_t> instanceAmmo(std::uint32_t instance){
    if(!instance)return std::nullopt;
    if(const auto a=std::atomic_load(&hazeModRuntime::published);a&&a->id==instance)return a->mods.ammo;
    if(auto in=hazeModRuntime::find(instance))return hazeModRuntime::modifiersOf(*in).ammo;
    return std::nullopt;
}
unsigned postureClass(std::size_t slot,std::uint32_t instance){return hazeInstance::postureClass(instanceClass(instance),hazePacks::classOf(slot,profileRow(slot).cal),instanceLongPose(instance));}
unsigned postureClass(std::size_t slot){return postureClass(slot,slot==activeIndex?activeInstance:0u);}
unsigned effectiveClass(std::size_t slot,std::uint32_t instance){return hazeInstance::effectiveClass(instanceClass(instance),hazePacks::classOf(slot,profileRow(slot).cal));}
unsigned effectiveAmmo(std::size_t slot,std::uint32_t instance){const auto a=instanceAmmo(instance);return hazeInstance::effectiveClass(a?a:instanceClass(instance),profileRow(slot).cal);}   // D7; ammo
unsigned effectiveClass(std::size_t slot){return effectiveClass(slot,slot==activeIndex?activeInstance:0u);}   // the held owner of that slot
unsigned effectiveAmmo(std::size_t slot){return effectiveAmmo(slot,slot==activeIndex?activeInstance:0u);}
// R10: a slot's shotgun table (pack SHOTGUN line, else the core table of its profile id).
const hazeShotgun::ShotgunSpec* shotgunOfSlot(std::size_t slot){return hazePacks::shotgunOf(slot,profileRow(slot).id);}
std::optional<std::uint8_t> heldAction();
hazePose::Profile poseProfile();   // follow-up 2 (WeaponState.inl)
bool packOwnIdle();   // (WeaponState.inl): POSE ready in this view, except the sneak-move hip shot
bool routeSightCalibration(RE::ButtonEvent* b);   // (ReloadFire.inl): first-person sight-line calibration keys
bool routeSightCalibrationLocked(RE::ButtonEvent* b);   // (ReloadFire.inl): the same under the state lock (input filter)
bool sightCalibrationActive();   // (ReloadFire.inl): the calibration input filter is on
bool sightCalibrationKey(RE::ButtonEvent* b);   // (ReloadFire.inl): the calibration mode key / Tab
void setSightCalibrationMode(bool on,const char* why);
void sightMeasureTick(RE::PlayerCharacter* p,float dt);   // (ReloadFire.inl): measurement log, calibration mode only
// the player's last animation-graph events, printed with each melee fence line.
namespace hazeGraphTrail {
inline std::mutex lock;inline std::array<std::pair<double,std::string>,16> ring;inline std::size_t next=0;
inline double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void record(const std::string& tag){std::scoped_lock guard(lock);ring[next++%ring.size()]={now(),tag};}
inline std::string dump(double window=1.5){
 std::scoped_lock guard(lock);const double t=now();std::string out;
 for(std::size_t i=0;i<ring.size();++i){const auto& e=ring[(next+i)%ring.size()];if(e.second.empty()||t-e.first>window)continue;out+=std::format("{}@-{:.3f} ",e.second,t-e.first);}
 return out;
}
}
// R9 / R3: the held gun's table with the instance action (receiver: pump / semi / auto) - the action, reload, input and
// pose uses read this. Main thread; the copy is valid until the next call.
const hazeShotgun::ShotgunSpec* heldShotgun(){
    const auto* sg=shotgunOfSlot(activeIndex);if(!sg)return nullptr;
    const auto a=heldAction();if(!a)return sg;
    static hazeShotgun::ShotgunSpec held;held=*sg;
    held.action=*a==2?hazeShotgun::ActionType::Pump:*a==1?hazeShotgun::ActionType::SemiAutomatic:hazeShotgun::ActionType::Automatic;
    return &held;
}
hazeChamber::Traits chamberTraits(std::size_t slot){if(auto t=hazePacks::chamberOf(slot))return *t;return hazeChamber::traits(profileRow(slot).id);}
unsigned profileIndex(){return static_cast<unsigned>(hazeRegistry::profileOfSlot(activeIndex));}
bool soundPending=false;
bool overheatAudioTestRequested=false;
bool reloadSneak=false, startPending=false, startRetried=false;
double soundAt=0,postShotWait=0,reloadAttachAt=.666667;
auto lastReport=std::chrono::steady_clock::time_point::min();
// ---- [Session / equipment] owner: main thread ----
RE::TESObjectWEAP* gun=nullptr;
RE::TESAmmo* ammo=nullptr;
RE::TESAmmo *normalAmmo=nullptr,*shotAmmo=nullptr;
std::array<RE::TESAmmo*,hazeRegistry::slots> magazineAmmo{};
RE::BGSKeyword* caliber=nullptr;
RE::TESGlobal* reloadGlobal=nullptr;
RE::TESGlobal* dmrPoseGlobal=nullptr;
// ---- [ADS / pose] owner: main thread (graph callbacks no longer write here) ----
hazePose::Hold dmrPose;
hazePose::ShotFacing packFacing;   // R01: POSE-ready pack hip-shot facing
ufg::DrawSettle drawSettle;        // H01: DRAWSETTLE pack draw completion
hazePose::PreparationGate shotPosePreparation;
std::uint64_t poseUpdateSerial=0;
hazeADS::State ads;
unsigned deadEyeAdsExits=0; // last ads.userExits seen by the Dead Eye charge input
hazeADS::CycleReturn adsCycleReturn;
hazeADS::ViewLease adsView;
hazeADS::ShoulderMix adsMix;   // 견착/ADS 혼용 gesture (third person)
hazeADS::ZoomLease adsZoom;
using ADSZoomController=bool(*)();
std::atomic<ADSZoomController> adsZoomController=nullptr;
std::atomic<float> publishedADSZoom=1.f;
auto& adsZoomProfiles=hazeADS::profiles;
hazeADS::SprintEntry adsSprintEntry;
hazeADS::Reticles adsReticles;
hazeADS::Reticle adsLastReticle;
bool adsReticleApplied=false,adsSprintFence=false;
std::unordered_set<std::uint64_t> adsGestures;
bool adsBashHeld=false,adsBlockedBatch=false;
RE::FormID adsReadyPoseWeapon=0;
bool adsReadyPoseOwned=false;
void cancelAds(bool reset=false);
// (G21-F05): animation graph callbacks may run off the main thread. They change Haze state only;
// the pose global (read by OAR) is written from the main update (updateDmrPose recomputes it every update).
thread_local bool graphCallback=false;
void clearPoseGlobal(){if(dmrPoseGlobal&&!graphCallback)dmrPoseGlobal->value=0;}
void clearDmrPose(){cancelAds();dmrPose.clear();packFacing.clear();shotPosePreparation.clear();clearPoseGlobal();}
// ---- [Sound] owner: main thread ----
RE::BGSSoundDescriptorForm* sound=nullptr;
RE::BGSSoundDescriptorForm* boltSound=nullptr;
RE::BSSoundHandle reloadSound;
RE::BGSSoundDescriptorForm* roundInsertSound=nullptr;
// 5f: reload action sounds (Haze_Arsenal.esp 003717 handle, 003718 slide, 003719 insert, 00371A removal)
RE::BGSSoundDescriptorForm *chargeHandleSound=nullptr,*slideSound=nullptr,*magazineInsertSound=nullptr,*magazineRemoveSound=nullptr;
void playActionSound(RE::BGSSoundDescriptorForm* descriptor);
// 5g: Akimbo slide sound after the insert of a hand that started its reload empty (-1 = none pending)
bool reloadChamberEmpty=false; double akimboSlideIn=-1; bool akimboSlideClosed=false;   /* V5: this hand's slide has run forward in the running reload */
inline constexpr double akimboSlideDelay=.2;
// ---- [Input] owner: main thread ----
ufg::Trigger trigger;
ufg::GunInputContext gunInputContext;
ufg::DrawReadyRecovery drawReadyRecovery;
ufg::NativePrimaryGesture nativePrimary;
ufg::PhysicalPrimary physicalPrimary;
ufg::ReleasedAimCleanup releasedAimCleanup;
// the owned Release left the crossbow graph lowered (IdleHeld, slow walk) - age < 0 = nothing owed
struct OwnedShotRecovery{std::uint32_t weapon=0;float age=-1.f;unsigned tries=0;} ownedShotRecovery;
bool primaryBlockedBatch=false;
bool offhandHeld=false;
ufg::DeferredPosture deferredPosture;
std::unordered_set<std::uint64_t> swallowedSneak;
RE::INPUT_DEVICE postureDevice=RE::INPUT_DEVICE::kKeyboard;
std::uint32_t postureKey=0;
using SneakFn=void(*)(RE::SneakHandler*,RE::ButtonEvent*,RE::PlayerControlsData*);
REL::Relocation<SneakFn> originalSneak;
// ---- [Ammo forms] owner: main thread (written at data load) ----
std::array<RE::TESAmmo*,caliberCount> standards{},silvers{};
std::array<RE::BGSKeyword*,caliberCount> calibers{};
static_assert(caliberCount==hazeAmmo::count);
void repairAmmoMaterials(const char* phase){
    auto data=RE::TESDataHandler::GetSingleton();
    if(!data){SKSE::log::warn("Haze ammo material repair skipped: data handler unavailable; phase={}",phase);return;}
    auto standardMaterial=data->LookupForm<RE::BGSKeyword>(0x80b,plugin);
    auto silverMaterial=data->LookupForm<RE::BGSKeyword>(0x80a,plugin);
    const auto result=hazeAmmoMaterialRepair::ensure(standards,silvers,standardMaterial,silverMaterial,
        [phase](RE::TESAmmo* target,RE::BGSKeyword* keyword,std::size_t c,bool silver,hazeAmmoMaterialRepair::Event event){
            if(event!=hazeAmmoMaterialRepair::Event::restored)
                SKSE::log::warn("Haze ammo material repair incomplete: phase={} class={} silver={} ammo={:08X} keyword={:08X} unavailable={}",phase,c,silver,target?target->GetFormID():0,keyword?keyword->GetFormID():0,event==hazeAmmoMaterialRepair::Event::unavailable);
        });
    SKSE::log::info("Haze ammo materials phase={} checked={} missing={} restored={} failed={} unavailable={}",phase,result.checked,result.missing,result.restored,result.failed,result.unavailable);
}
RE::TESAmmo* activeSilver=nullptr;
bool ready=false, session=false, held=false, armed=false, reloadRequested=false;
// Session startup retries are independent of merchant restock retries. No quest
// or firing initialization is replayed after this once-only intent completes.
bool dataBindingsLoaded=false,dataSetupComplete=false,startupPrototypeConflict=false;
hazeSession::StartupRetry sessionStartup;
std::atomic_uint64_t sessionStartupBoundary=1;
void pumpSessionStartup();
void cancelSessionStartup(std::uint64_t expected=0);

bool graphBound=false;
RE::FormID autoAmmoRequest=0;
RE::FormID refillBonusWeapon=0;
std::uint32_t refillBonusInstance=0; // transient owner of Endless refill, never serialized
int refillBonus=0;
bool cycleResumeRequested=false, bashReleasePending=false;
RE::INPUT_DEVICE bashDevice=RE::INPUT_DEVICE::kMouse;
std::uint32_t bashKey=1;
bool dispatchBashInput(bool pressed) {
    auto c=RE::PlayerControls::GetSingleton();
    if(!c||!c->attackBlockHandler)return false;
    auto e=RE::ButtonEvent::Create(bashDevice,RE::BSFixedString("Left Attack/Block"),bashKey,pressed?1.f:0.f,pressed?0.f:.06f);
    if(!e)return false;
    // Native input runs only AFTER the crossbow reload graph has exited.
    // Release a previously delivered down even if current CanProcess rejects it.
    bool accepted=!pressed||c->attackBlockHandler->CanProcess(e);
    if(accepted)c->attackBlockHandler->ProcessButton(e,&c->data);
    e->~ButtonEvent();RE::free(e);return accepted;
}
double bashObserve=0;bool bashStateObserved=false;
bool bashPending=false,bashGraphReady=false;double bashWait=0;std::uint64_t bashEpoch=0;
std::unordered_set<std::uint64_t> swallowedBash,swallowedCycle;
// variable name interned once; this is asked several times per update.
bool dodging(){static const RE::BSFixedString name("bIsDodging");bool value=false;auto p=RE::PlayerCharacter::GetSingleton();return p&&p->GetGraphVariableBool(name,value)&&value;}

ufg::DryFire dryFire;
RE::BGSSoundDescriptorForm* drySound=nullptr;
RE::BSSoundHandle dryHandle;
int stockBefore=0,normalBefore=0,silverBefore=0,reloadCamera=-1;
// rounds a repaired shot owes the inventory (one ammunition form), removed together by flushOwedAmmo().
RE::TESBoundObject* owedAmmo=nullptr;int owedCount=0;std::chrono::steady_clock::time_point owedFirst{},owedLast{};
unsigned owedFlushes=0;
std::uint64_t generation=0;
hazeMagazineVisual::Sequence magazineVisualSequence;
std::uint64_t magDropHandGeneration=0;   // the reload generation whose hand marker came (MAGDROP shows again)
hazeMagazineVisual::OutState magazineOut;   // step 4 (not saved)
// step 5: the running reload (not saved; a needsCycle it leaves behind is).
hazeChamber::Reload reloadKind=hazeChamber::Reload::normal;
double shellProgressAt=0;   // reload clock of the last proven shell (shell reload watchdog)
double shellEndAt=0,shellCycle=0;   // reload clock of the last End and the last cycle length (clip-out detection)
int shellLoadedAtStart=-1;
hazeADS::ZoomReturn adsZoomReturn;   // V9: hazeADS::ZoomReturn (v14 A5): the third-person zoom a first-person ADS left
RE::ThirdPersonState* thirdState(RE::PlayerCamera* c);void restoreAdsZoom();   // (v14 A2): rounds loaded when the tube load started
bool drawCycleWasDrawn=false;   // DRAWCYCLE edge, cleared per session
// the barrel spin-up of the held SPINUP gun (not saved; cleared by revert / weapon change)
hazeSpin::Spin spin;std::uint32_t spinWeapon=0;bool spinGate=false;std::uint64_t spinSerialOwn=0;RE::TESGlobal* spinGlobal=nullptr;
RE::FormID afterLoadCycleActive=0;   // the running cycle is the afterload close of this weapon (kept for a retry)
// cycleAfterLoadWeapon became ufg::Magazine::afterLoadOwed (per gun, saved).
inline constexpr double boltAfterReloadWait=.3;   // 5d: graph exit blend before the owed bolt cycle; upper bound only
bool boltWaitArmed=false;double boltWaitElapsed=0;const char* boltWaitKind="";   // released by the graph's Ready notification
// after a tactical-clip empty reload the owed cycle reuses the reload generator - it starts
// this long after the reload state exit so OAR picks the cycle set (not the still-blending Tactical one).
inline constexpr double sameClipBlendWait=.35;bool boltWaitSameClip=false;
double lastPlayerAttackStop=-1e9;   // steady time (hazeGraphTrail::now) of the player's last attackStop - the reload exit may precede the arming
bool reloadSeated=false,reloadCharged=false,reloadTacticalClip=false,reloadCharge=false,shellChargePending=false;
int seatCommitBefore=-1;   // R02: rounds before a committed seat (-1 = none)
// The count Magazine::complete / the seated-cancel rule expect (they add the seated rounds themselves).
void uncommitSeatedRounds(){if(seatCommitBefore>=0){mag.loaded=seatCommitBefore;seatCommitBefore=-1;}}
std::uint32_t adsDrawWaitWeapon=0;std::uint64_t adsDrawWaitSerial=0;   // R01: ADS pressed during a DRAWSETTLE wait
hazeMagazineVisual::OutOwner magazineOwner();   // ReloadFire.inl
unsigned magazineHand();                        // ReloadFire.inl
// every change of `generation` (a reload/cycle action, cancel, load) also publishes this
// mirror, so a graph event can record on its own thread which action it belongs to without reading Plugin state.
std::atomic<std::uint64_t> generationPub=0;
void bumpGeneration(){++generation;generationPub.store(generation,std::memory_order_release);hazePartMotionBridge::actionGeneration.store(generation,std::memory_order_release);}
std::uint64_t fireSession=0;
// the active firing session as a value any thread may read: fireSession while
// `session` is true, 0 otherwise. Launch callbacks accept a shot transaction only from this session, and off-main
// equip events record it at receipt. The main thread publishes it at every session/fireSession change.
std::atomic<std::uint64_t> sessionPub=0;
void publishSession(){sessionPub.store(session?fireSession:0,std::memory_order_release);}
// ---- [Shotgun shell / pump reload] owner: main thread ----
std::array<hazeShotgun::PumpState,hazeRegistry::slots> shotgunPumps{};
hazeShotgun::ReloadState shellReload;
hazeShotgun::ShellToken shellClip{};
hazeShotgun::FeedProof shellFeed;
hazeShotgun::FeedExit shellExit;
hazeShotgun::PumpToken pumpClip{};
bool shellEndPending=false,pumpEndPending=false,shellInsertPending=false;
bool shellStarting=false,shellStartEndPending=false,shellHudCompleting=false;
bool speedLoaderFill=false;   // this shell reload started empty on a revolver with the speed loader part
bool shellAfterPump=false; // Graph exit blend followed by insertion, not pump completion.
std::atomic_bool autoCycleAfterShot{true};   // MCM [Cycle] bAutoAfterShot (1.0: default on)
bool adsCycleHold=false;   // the owed cycle was held because the shot was fired in ADS (ADS end or a click starts it)
void releaseAdsCycleHold(const char* why);
// ---- [Fire completion / timing] fireCompletions is the only cross-thread mailbox (VM -> main) ----
ufg::FireMailbox fireCompletions;
double rpm=600, tickTotalUs=0, fireLatencyMs=0;
std::uint64_t tickCount=0;
std::chrono::steady_clock::time_point shotStart;
double requestedInterval=0;bool requestedAutomatic=false,requestedNative=false;
RE::PlayerCharacter* player() { return RE::PlayerCharacter::GetSingleton(); }
int camera() { auto c=RE::PlayerCamera::GetSingleton(); return c&&c->currentState ? static_cast<int>(c->currentState->id) : -1; }
bool equipped() { auto p=player(); return p&&gun&&p->GetEquippedObject(false)==gun; }
// Where the working magazine belongs: the slot ledger, or the modified instance.
bool akimboWeapon(){return hazeAkimbo::weapon(profileRow(activeIndex).id);}
ufg::Magazine& handHome(hazeAkimbo::Hand hand){
 if(hand==hazeAkimbo::Hand::left)return activeInstance?hazeModRuntime::leftMagazine(activeInstance):leftLedger[activeIndex];
 return activeInstance?hazeModRuntime::magazine(activeInstance):ledger[activeIndex];
}
ufg::Magazine& magazineHome(){return handHome(activeHand);}
ufg::Magazine& otherMagazine(){return handHome(hazeAkimbo::other(activeHand));}
int akimboOtherLoaded(){return akimboWeapon()?otherMagazine().loaded:0;}
int loadedRight(){return activeHand==hazeAkimbo::Hand::right?mag.loaded:otherMagazine().loaded;}
int loadedLeft(){return activeHand==hazeAkimbo::Hand::left?mag.loaded:otherMagazine().loaded;}
bool selectAkimboHand(hazeAkimbo::Hand hand){
 if(!akimboWeapon()||mag.pending||mag.reloading)return false;
 if(hand==activeHand)return true;
 const auto previous=mag.sequence;magazineHome()=mag;activeHand=hand;mag=magazineHome();mag.sequence=std::max(previous,mag.sequence);return true;
}
bool fullyDrawn();
hazeAkimbo::PreparationContext akimboPreparationContext(){return {fireSession,gunInputContext.epoch,equipSerial.load(std::memory_order_acquire),generation,gun?gun->GetFormID():0,activeInstance,camera(),player()&&player()->IsSneaking()};}
hazeAkimbo::ReloadContext akimboReloadContext(){return {fireSession,generation,akimboAbilityEquipRevision,gun?gun->GetFormID():0,activeInstance,camera(),player()&&player()->IsSneaking()};}
void clearAkimboPreparation(bool stopGraph=true){
 const bool was=akimboPreparation.active||akimboBurst.active;akimboPreparation.clear();akimboBurst.clear();
 if(!was)return;
 clearAkimboAction();bumpGeneration();
 if(stopGraph&&player())player()->NotifyAnimationGraph("attackStop");
}
void syncAkimboAbility(){
 auto p=player();if(!p)return;
 const auto root=p->Get3D(false);const auto rootId=reinterpret_cast<std::uintptr_t>(root);
 const bool wanted=ready&&session&&akimboWeapon()&&equipped()&&fullyDrawn()&&!p->IsDead()&&root;
 // A pointer/revision comparison is the entire steady-state path. Only a
 // session/equip/draw/3D boundary may query/reconnect our visual-only spell.
 if(akimboAbilityState.matches(wanted,rootId,fireSession,akimboAbilityEquipRevision))return;
 if(!akimboAbility){auto d=RE::TESDataHandler::GetSingleton();akimboAbility=d?d->LookupForm<RE::SpellItem>(hazeAkimbo::abilityLocal,plugin):nullptr;}
 if(!akimboAbility)return;
 const bool has=p->HasSpell(akimboAbility);
 if(has)p->RemoveSpell(akimboAbility); // also rebuild a restored HitArt once at the boundary
 if(wanted){
  const bool added=p->AddSpell(akimboAbility);
  static unsigned abilityWarnings=0;if(!added&&abilityWarnings++<8)SKSE::log::warn("Akimbo visual ability reconnect rejected; retry on next draw/equip/3D boundary");
 }
 akimboAbilityState.observe(wanted,rootId,fireSession,akimboAbilityEquipRevision);
}

bool paused() { auto ui=RE::UI::GetSingleton(); return !ui||ui->GameIsPaused(); }
bool blockingMenu();
bool fullyDrawn(){auto p=player();return p&&ufg::fullyDrawn(static_cast<unsigned>(p->GetWeaponState()));}

// G46: monotonic presentation receipt; never serialized or used for firing.
std::uint64_t minigunConfirmedShots=0;
hazeMinigunAudio::Context minigunConfirmedOwner{};
