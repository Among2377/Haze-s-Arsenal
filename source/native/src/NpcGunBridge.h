#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "HookGuard.h"   // S2
// N1: NPC gun AI for every NPC holding a Haze gun (PLAN_KO.md N1, approach A).
// Vanilla AI keeps movement, targeting, aim and line of sight. Haze owns only: may this shot leave (engagement range,
// facing, line of sight, cadence / bursts), the magazine of the gun table row, reloads (rules 1-5 of NpcGunPolicy.h) and
// the ammunition spent (counted, removed in one batch; MCM [NpcGun] iAmmoMode 1 = infinite).
// Eligibility: a Haze gun + its Haze ammunition + the book "Haze's Gun Guide" (or the hidden token Haze gives her own
// NPCs). Without it the equip request is refused (ActorEquipManager::EquipObject hook) and the vanilla launch is blocked.
// Cost: registration by combat / equip events only (at most 16 actors), one 20 Hz update, line of sight cached .3 s,
// inventory read at registration and reload only, no AI tree hooks, no Papyrus.
#include "GunTraits.h"
#include "NpcGunPolicy.h"
#include <chrono>
#include <random>
#include <unordered_set>
namespace hazeNpc {
inline constexpr unsigned record=0x48414E50;   // pre-N1 cosave record (HK416 magazine): read nothing, the magazine restarts full
inline constexpr RE::FormID guideId=0x3720,tokenId=0x3721,reloadFactionId=0x3722,aimFactionId=0x3723,userKeywordId=0x3724,infiniteKeywordId=0x3725;   // KYWD HazeNpcGunUser / HazeNpcGunInfinite   // 3723 FACT HazeNpcGunAim   // Haze_Arsenal.esp BOOK / non-playable ARMO
inline std::recursive_mutex mutex;
inline std::atomic_bool enabled=true;
inline std::atomic<AmmoMode> ammoMode=AmmoMode::real;
inline std::atomic<float> spreadScale=2.f;   // MCM fSpread: NPC cone x this (1 = the gun's own spread)
inline std::atomic<float> followerSpreadScale=2.f;   // MCM fSpreadFollower - the player's teammates
struct State {
    RE::TESObjectWEAP* weapon=nullptr;RE::TESAmmo* ammo=nullptr;Spec spec{};Magazine mag;Ledger ledger;Lull lull;
    bool inCombat=false,los=false;float losAge=1.f,idle=0;const char* reason="registered";RE::BSSoundHandle sound;
    std::uint32_t shots=0,reloads=0,tactical=0,cancels=0;std::int8_t rank=0,aim=0;float aimHold=0;std::uint8_t graphRefusals=0;Settle settle;   // sniper aim time   // rank = HazeNpcGunReload rank this bridge set
};
inline std::unordered_map<RE::FormID,State> states;
inline std::atomic_uint maxActors{maxActorsDefault};   // MCM [NpcGun] iMaxActors (8-64, default 24)
// NPC visuals (NpcVisuals.h, MCM default off), main thread: kind 0 = a released shot, 1 = a reload whose graph event
// was accepted (fired = rounds missing from the magazine). Set once at data load; nullptr = nothing is sent.
inline void(*visualEvent)(RE::Actor*,const RE::TESObjectWEAP*,const Spec&,int kind,int fired)=nullptr;   // kind 0 shot, 1 reload start, 2 reload complete
inline std::unordered_set<RE::FormID> inbox;   // combat / equip events, handled on the next update (main thread)
inline std::mutex inboxMutex,blockMutex;
inline std::unordered_map<RE::FormID,std::uint32_t> refused;   // equip refusals per actor (report)
// the magazine of a gun the NPC put away for another weapon (AI melee switch at close range) - it comes back with the
// same rounds, not a free full magazine. Dropped when combat ends (rule 4 refills then) or the NPC dies / unloads.
struct Parked{RE::TESObjectWEAP* weapon=nullptr;RE::TESAmmo* ammo=nullptr;int loaded=0;};
inline std::unordered_map<RE::FormID,Parked> parked;
// the equip guard is asked about once a second while AI retries the gun; answer from a short cache.
struct Entitlement{bool ok=false;std::chrono::steady_clock::time_point at{};};
inline std::unordered_map<RE::FormID,Entitlement> entitledCache;
inline thread_local RE::Actor* authorized=nullptr;
// (test): the NPC launch had the engine's crossbow angles (no camera,
// no muzzle correction: the aim pose of a crossbow the FO4 stance never takes). The authorized shot now aims from its
// origin at the combat target's chest; the gun's cone (x MCM fSpread) is applied after, as for the player.
inline thread_local RE::NiPoint3 aimPoint{};
inline thread_local bool aimSet=false;
// review C-L2: the third-person skeleton (the body that is hit), also for a first-person player
inline RE::NiPoint3 chestOf(RE::Actor* t){
    if(auto root=t->Get3D(false))for(const char* n:{"NPC Spine2 [Spn2]","NPC Spine1 [Spn1]"})
        if(auto node=root->GetObjectByName(RE::BSFixedString(n)))return node->world.translate;
    auto p=t->GetPosition();p.z+=80.f*t->GetScale();return p;
}
inline std::optional<RE::NiPoint3> npcAim(RE::Actor* a){if(a&&authorized==a&&aimSet)return aimPoint;return std::nullopt;}
// review C-L8: running is read from the launch / equip hooks
inline std::atomic_bool running=false;inline float clock=0;inline std::atomic_uint64_t generation=0;
inline std::atomic_uint64_t launchesBlocked=0,equipsRefused=0;
// (test: 3-4 rounds per magazine more than fired): the vanilla crossbow cycle still takes a round when its launch
// is blocked (not through the UseAmmo guard). Blocked vanilla launches are counted per NPC; at the next inventory read the
// missing rounds come back, at most that many (rounds the player took from the NPC are never returned).
inline std::unordered_map<RE::FormID,std::uint32_t> vanillaShots;
inline RE::BGSSoundDescriptorForm* reloadSound=nullptr;
inline RE::TESNPC *merchantBase=nullptr,*enemyBase=nullptr;
inline RE::TESBoundObject *guide=nullptr,*token=nullptr;
inline RE::BGSKeyword *userKeyword=nullptr,*infiniteKeyword=nullptr;   //
// NPC motions: the NPC OAR reload submods (project/npc_gun/build_npc_oar.py) play the gun's reload only while the
// NPC has HazeNpcGunReload rank 1 (empty) / 2 (tactical); rank 0 the rest of the time, so the vanilla crossbow attack cycle
// plays the filler clip (no reload motion). Per NPC, so one NPC's reload never moves another. Main thread only.
inline RE::TESFaction* reloadFaction=nullptr;
inline RE::TESFaction* aimFaction=nullptr;
inline void markReload(RE::Actor* a,std::int8_t& current,std::int8_t rank){
    if(!reloadFaction||!a||current==rank)return;a->AddToFaction(reloadFaction,rank);current=rank;
}
// the NPC copies of the player's shared OAR
// sets (ADS stable aim / release / idle transition, pose adjust, crouch, DMR crouched aim; build_npc_oar.py --shared) read the
// NPC's aim state from FACT 003723 HazeNpcGunAim the way the player's read GLOB 002841: rank 2 = aiming (the player's ADS layer),
// 0 = not. The gun AI aims while the target is in range, in sight and in front, not while reloading or cycling; .6 s hold.
inline void markAim(RE::Actor* a,std::int8_t& current,std::int8_t rank){
    if(!aimFaction||!a||current==rank)return;a->AddToFaction(aimFaction,rank);current=rank;
}
// A rank saved mid-reload (or left by a gun swap) would replay the reload on every attack: clear it at registration.
inline void clearStaleReload(RE::Actor* a){
    if(reloadFaction&&a&&a->GetFactionRank(reloadFaction,false)>0)a->AddToFaction(reloadFaction,0);
    if(aimFaction&&a&&a->GetFactionRank(aimFaction,false)>0)a->AddToFaction(aimFaction,0);
}

inline bool isPlayer(const RE::Actor* a){return a==RE::PlayerCharacter::GetSingleton();}
//
// the Haze companion rules belong to NPC (base) keywords, not to Haze's record - docs/NPC_GUN_COMPANION_API_KO.md.
//   KYWD 003724 HazeNpcGunUser     : may use Haze guns without the book / token; rounds are real items (MCM iAmmoMode).
//   KYWD 003725 HazeNpcGunInfinite : HazeNpcGunUser + the companion ammunition: never used up, hidden (no Haze rounds out of
//                                    combat, one of each needed class in combat, any gun given works, rounds put in go back).
// Haze (NPC_ 002200) carries both in Haze_Arsenal.esp; her base is also checked so a DLL newer than the ESP keeps her rules.
// Another mod gives them by its own NPC record (Haze_Arsenal.esp as master) or by SPID (editor IDs). Base keywords: read on
// any thread (record data, never changed after data load).
inline bool baseKeyword(const RE::Actor* a,const RE::BGSKeyword* k){auto b=a?a->GetActorBase():nullptr;return k&&b&&b->HasKeyword(k);}
inline bool infiniteCompanion(const RE::Actor* a){return a&&!isPlayer(a)&&((merchantBase&&a->GetActorBase()==merchantBase)||baseKeyword(a,infiniteKeyword));}
inline bool gunUser(const RE::Actor* a){return infiniteCompanion(a)||(a&&!isPlayer(a)&&baseKeyword(a,userKeyword));}
// Haze's own NPCs (merchant 0x2200, hostile 0x2201) and the infinite companions: MerchantBridge prepares them on load.
inline bool eligible(RE::Actor* a){return a&&!isPlayer(a)&&(a->GetActorBase()==merchantBase||a->GetActorBase()==enemyBase||infiniteCompanion(a));}
inline int count(RE::Actor* a,const RE::TESBoundObject* o){
    if(!a||!o)return 0;
    if(auto c=a->GetInventoryChanges())return std::max(0,c->GetCount(o,[](const RE::InventoryEntryData*){return true;}));
    auto k=a->GetContainer();return k?std::max(0,k->GetObjectCount(o)):0;
}
// record + changes (GetInventoryCounts). Haze's record lost its 100 rounds; a save that already removed them keeps a
// -100 change, so her count can be below zero - companion rounds are topped up to one from this count.
inline int ownCount(RE::Actor* a,const RE::TESBoundObject* o){
    if(!a||!o)return 0;
    for(const auto& [obj,n]:a->GetInventoryCounts())if(obj==o)return n;
    return 0;
}
// L2: through the corpse-round guard (a plain add within 60 s of a hit by the same round was refused).
inline void topUp(RE::Actor* a,RE::TESAmmo* m,int target=1){const int have=ownCount(a,m);if(have<target)ballistics::corpse::give(a,m,target-have);}
// (12-17 log: "Haze NPC gun refused (no Haze's Gun Guide) actor=00002208" before her token was given): Haze always may.
// every NPC with HazeNpcGunUser / HazeNpcGunInfinite always may.
inline bool entitled(RE::Actor* a){return gunUser(a)||count(a,guide)>0||count(a,token)>0;}
// Haze never runs out, whatever the MCM ammunition mode. HazeNpcGunInfinite.
inline AmmoMode modeOf(const RE::Actor* a){return infiniteCompanion(a)?AmmoMode::infinite:ammoMode.load();}
inline bool entitledCached(RE::Actor* a){
    const auto now=std::chrono::steady_clock::now();
    {std::scoped_lock g(blockMutex);auto i=entitledCache.find(a->GetFormID());if(i!=entitledCache.end()&&now-i->second.at<std::chrono::seconds(3))return i->second.ok;}
    const bool ok=entitled(a);std::scoped_lock g(blockMutex);if(entitledCache.size()>256)entitledCache.clear();entitledCache[a->GetFormID()]={ok,now};return ok;
}
inline RE::TESObjectWEAP* held(RE::Actor* a){auto f=a?a->GetEquippedObject(false):nullptr;return f?f->As<RE::TESObjectWEAP>():nullptr;}
inline bool hazeGunForm(const RE::TESForm* f){return f&&f->IsWeapon()&&hazeRegistry::slotOf(f).has_value();}
// The gun table row of a weapon: capacity (pack MODDEFAULT looks applied), cadence, action, class, reload length.
inline std::optional<Spec> specOf(const RE::TESObjectWEAP* w){
    auto slot=hazeRegistry::slotOf(w);if(!slot)return std::nullopt;
    const auto profile=hazeRegistry::profileOfSlot(*slot);if(profile>=variants.size())return std::nullopt;
    const Variant* row=hazePacks::row(*slot);const bool pack=row!=nullptr;if(!row)row=&variants[profile];
    Spec s;s.capacity=std::max(1,hazeModRuntime::formCapacity(w,row->capacity));
    s.interval=static_cast<float>(shotInterval(*row,600));
    s.action=row->mode==ufg::FireMode::automatic?Action::automatic:row->mode==ufg::FireMode::semi?Action::semi:Action::bolt;
    s.ammoClass=row->cal;   // the rounds this gun fires (the player's profileRow(slot).cal)
    const unsigned cls=hazePacks::classOf(*slot,variants[profile].cal);
    s.cls=cls<=5?static_cast<Class>(cls):Class::assault;
    if(s.cls==Class::assault&&hazeGun::machineGun(variants[profile].id))s.cls=Class::machineGun;
    // (pack request): the pack's third-person reload clip first (TIME reloadThird of a pack gun or of a
    // REPLACE gun - a REPLACE row copies the core row, so its thirdLength stayed the core value: rifle 2.5 s, shotgun .8 s).
    const auto* pt=hazePacks::traitsOf(*slot);
    if(pt&&pt->reloadThird.length>0)s.reload=clampPackReload(pt->reloadThird.length);
    else s.reload=clampReload(pack?row->thirdLength:reloadTiming(static_cast<unsigned>(profile),false,false).length);
    // the player's split rules (pack CHAMBER / CLIP lines, else the core table), third person standing lengths.
    const auto* own=hazePacks::chamberOf(*slot);const auto t=own?*own:hazeChamber::traits(row->id);
    const auto phase=[own](double len){return own?clampPackPhase(len):clampPhase(len);};   // pack clips timed whole
    if(t.clipSplit)s.charge=phase(hazeChamber::chargeLength(t,false,false).longest);
    if(hazeChamber::insertOnly(t,hazeChamber::Reload::tactical))s.tacticalClip=phase(hazeChamber::tacticalLength(t,false,false).longest);
    // bolt / lever (bolt mode) and pump guns cycle after each shot - the player's cycle length (pack TIME cycle line,
    // else the core table; pump .7 s, the player's pump time). a pack TIME cycle line times the pump too (Cy clips .83-1 s).
    const bool pump=hazeShotgun::pumpAction(hazePacks::shotgunOf(*slot,row->id));
    {const auto sg=hazeGun::of(row->id).shotgun;s.unloadAtReload=ufg::revolver(row->id)||sg==hazeGun::Shotgun::sawed||sg==hazeGun::Shotgun::doubleBarrel;}
    if(row->mode==ufg::FireMode::bolt||pump){
        if(pt&&pt->cycleThird.length>0)s.cycle=clampPackPhase(pt->cycleThird.length);
        else s.cycle=clampPhase(pump?.7:cycleTiming(false,false,static_cast<unsigned>(profile)).length);
    }
    return s;
}
inline float roll(){thread_local std::mt19937 r(std::random_device{}());return std::uniform_real_distribution<float>(0.f,1.f)(r);}
inline void playAt(RE::Actor* a,RE::BGSSoundDescriptorForm* d,RE::BSSoundHandle& handle){
    if(!d||!a)return;auto audio=RE::BSAudioManager::GetSingleton();
    if(audio&&audio->GetSoundHandle(handle,d->soundDescriptor)){handle.SetPosition(a->GetPosition());handle.SetObjectToFollow(a->Get3D());handle.Play();}
}
// Remove the counted rounds now (main thread). Infinite mode never counted any.
inline void flush(RE::Actor* a,State& s,const char* why){
    const int n=s.ledger.flush();
    if(n>0&&a&&s.ammo){a->RemoveItem(s.ammo,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
        if(hazeDiagOn())SKSE::log::info("Haze NPC ammo removed actor={:08X} rounds={} why={}",a->GetFormID(),n,why);}
}
inline void restock(RE::Actor* a,State& s){
    int have=count(a,s.ammo);std::uint32_t blocked=0;
    {std::scoped_lock g(blockMutex);if(auto i=vanillaShots.find(a->GetFormID());i!=vanillaShots.end()){blocked=i->second;vanillaShots.erase(i);}}
    const int missing=s.ledger.stock-s.ledger.owed-have;
    if(missing>0&&blocked>0&&s.ammo){
        const int back=std::min(missing,static_cast<int>(blocked));ballistics::corpse::give(a,s.ammo,back);have+=back;   // past the corpse-round guard
        if(hazeDiagOn())SKSE::log::info("Haze NPC vanilla rounds returned actor={:08X} rounds={} blocked={} missing={}",a->GetFormID(),back,blocked,missing);
    }
    s.ledger.reread(have);
}
inline void stopSound(State& s){if(s.sound.IsValid())s.sound.Stop();}

// the standard / silver rounds of each ammunition class (filled at data load from the plugin's tables).
inline std::array<RE::TESAmmo*,8> standardRounds{},silverRounds{};
inline std::unordered_map<RE::FormID,std::chrono::steady_clock::time_point> ammoFixAt;   // throttle per NPC (guarded by mutex)
inline std::unordered_set<RE::FormID> dryHeld;   // held aside because every Haze gun of this NPC is dry (not the book rule)
inline std::uint32_t ammoFixes=0,gunSwitches=0,dryFallbacks=0;
inline std::pair<RE::TESAmmo*,RE::TESAmmo*> roundsOf(unsigned cls){return cls<standardRounds.size()?std::pair{standardRounds[cls],silverRounds[cls]}:std::pair<RE::TESAmmo*,RE::TESAmmo*>{nullptr,nullptr};}
inline bool throttled(RE::FormID id){
    const auto now=std::chrono::steady_clock::now();auto& at=ammoFixAt[id];
    if(now-at<std::chrono::milliseconds(1500))return true;
    if(ammoFixAt.size()>256)ammoFixAt.clear();ammoFixAt[id]=now;return false;
}
inline void holdAmmo(RE::Actor* a,bool dry);
inline void post(RE::FormID id);
// Main thread (task): the held gun's own rounds, else another Haze gun with its rounds, else no gun - the combat AI picks
// its melee weapon (all Haze rounds held aside for this fight, as a bow without arrows is never chosen).
inline void fallback(RE::FormID id){
    std::scoped_lock guard(mutex);
    auto a=RE::TESForm::LookupByID<RE::Actor>(id);auto em=RE::ActorEquipManager::GetSingleton();
    if(!running||!enabled.load()||!a||!em||a->IsDead()||!a->Is3DLoaded()||isPlayer(a)||!entitled(a))return;
    auto w=held(a);if(!hazeGunForm(w))return;
    auto spec=specOf(w);if(!spec)return;
    const auto pick=[a](unsigned cls)->RE::TESAmmo*{auto [n,s]=roundsOf(cls);return n&&count(a,n)>0?n:s&&count(a,s)>0?s:nullptr;};
    if(auto r=pick(spec->ammoClass)){
        if(a->GetCurrentAmmo()!=r){em->EquipObject(a,r,nullptr,static_cast<std::uint32_t>(count(a,r)),nullptr,false,false,false,true);++ammoFixes;
            HAZE_DIAG_INFO("Haze NPC ammo matched actor={:08X} gun={:08X} rounds={:08X} (class {})",id,w->GetFormID(),r->GetFormID(),spec->ammoClass);}
        return;
    }
    const auto inv=a->GetInventory([](RE::TESBoundObject& b){return hazeGunForm(&b);});
    for(const auto& [obj,data]:inv){
        auto ow=obj?obj->As<RE::TESObjectWEAP>():nullptr;if(!ow||ow==w||data.first<=0)continue;
        auto other=specOf(ow);if(!other)continue;auto r=pick(other->ammoClass);if(!r)continue;
        em->EquipObject(a,ow,nullptr,1,nullptr,false,false,true,true);
        em->EquipObject(a,r,nullptr,static_cast<std::uint32_t>(count(a,r)),nullptr,false,false,false,true);
        ++gunSwitches;post(id);
        HAZE_DIAG_INFO("Haze NPC gun switched (rounds of {:08X} gone) actor={:08X} to gun={:08X} rounds={:08X} (class {})",w->GetFormID(),id,ow->GetFormID(),r->GetFormID(),other->ammoClass);
        return;
    }
    a->NotifyAnimationGraph("attackStop");
    em->UnequipObject(a,w,nullptr,1,nullptr,false,false,true,true,nullptr);
    holdAmmo(a,true);++dryFallbacks;
    HAZE_DIAG_INFO("Haze NPC guns dry actor={:08X} gun={:08X}: no Haze gun has its rounds - the combat AI takes another weapon",id,w->GetFormID());
}
inline void queueFallback(RE::FormID id){
    {std::scoped_lock guard(mutex);if(throttled(id))return;}
    SKSE::GetTaskInterface()->AddTask([id]{fallback(id);});
}
inline std::unordered_set<RE::FormID> waiting;   // V8: NPCs refused at the limit; queued again when a slot frees or the MCM limit rises (guarded by mutex)
// Registration: the NPC must be loaded, hold a Haze gun with Haze ammunition and own the book / token. Main thread.
inline bool track(RE::Actor* a){
    if(!running||!enabled.load()||!a||isPlayer(a)||a->IsDead()||!a->Is3DLoaded())return false;
    auto w=held(a);auto am=a->GetCurrentAmmo();
    if(!hazeGunForm(w)||(am&&!combat::bullets.contains(am)))return false;   // a vanilla arrow on a gun: not the gun AI's
    std::scoped_lock guard(mutex);
    auto found=states.find(a->GetFormID());
    if(found!=states.end()&&found->second.weapon==w&&found->second.ammo==am)return true;
    // 1.0 final review: an untracked NPC owns no live rank, so a reload / aim rank still on it came from a save
    // made mid-reload - cleared before the entitlement / cap / ammo returns below (an NPC over the cap kept replaying it).
    if(found==states.end())clearStaleReload(a);
    if(!entitled(a))return false;
    auto spec=specOf(w);if(!spec)return false;
    // only the gun's own rounds (standard, then silver); other Haze rounds or none -> fix / another gun / melee
    if(auto [n,sv]=roundsOf(spec->ammoClass);n||sv){
        // Haze with a gun the player gave her and none of its rounds gets one (infinite: it is never used up)
        if(infiniteCompanion(a)&&n&&ownCount(a,n)<1&&!(sv&&ownCount(a,sv)>0)){   // every infinite companion; ownCount
            topUp(a,n);HAZE_DIAG_INFO("Haze companion ammo: one {:08X} for gun {:08X} (infinite)",n->GetFormID(),w->GetFormID());}
        if(fixAmmo(am&&am==n,am&&am==sv,n?count(a,n):0,sv?count(a,sv):0)!=AmmoFix::keep){
            if(found!=states.end()){flush(a,found->second,"ammo fix");stopSound(found->second);states.erase(found);}
            queueFallback(a->GetFormID());return false;
        }
    }else if(!am)return false;
    if(found==states.end()&&states.size()>=maxActors.load(std::memory_order_relaxed)){   // MCM limit; logged without diag (rate-limited)
        static unsigned capLogs=0;if(hazeDiagOn()||capLogs++<8)SKSE::log::info("Haze NPC cap {} reached; actor={:08X} waits for a free slot (vanilla launches stay blocked)",maxActors.load(),a->GetFormID());
        waiting.insert(a->GetFormID());return false;}
    if(found!=states.end()){flush(a,found->second,"weapon change");stopSound(found->second);}
    waiting.erase(a->GetFormID());
    clearStaleReload(a);
    State s;s.weapon=w;s.ammo=am;s.spec=*spec;s.ledger.reread(count(a,am));s.mag.init(s.spec,s.ledger.available(modeOf(a)));
    if(auto pk=parked.find(a->GetFormID());pk!=parked.end()){
        if(pk->second.weapon==w&&pk->second.ammo==am)s.mag.loaded=std::clamp(pk->second.loaded,0,std::min(s.spec.capacity,s.ledger.available(modeOf(a))));
        parked.erase(pk);
    }
    s.inCombat=a->IsInCombat();
    HAZE_DIAG_INFO("Haze NPC gun AI actor={:08X} gun={:08X} cap={} gap={:.2f} action={} class={} reload={:.2f} charge={:.2f} tactical={:.2f} cycle={:.2f} stock={}",a->GetFormID(),w->GetFormID(),
        s.spec.capacity,shotGap(s.spec),static_cast<int>(s.spec.action),static_cast<int>(s.spec.cls),s.spec.reload,s.spec.charge,s.spec.tacticalClip,s.spec.cycle,s.ledger.stock);
    states[a->GetFormID()]=std::move(s);return true;
}
inline void post(RE::FormID id){if(!running)return;std::scoped_lock g(inboxMutex);if(inbox.size()<64)inbox.insert(id);}

// (wootest 22 2: a bandit without the book swung its sword at the air out of reach): a refused
// equip leaves the gun as the combat AI's ranged weapon (it keeps choosing it, Haze keeps refusing, the ranged attack plays
// with the melee weapon). While such an NPC is in combat its Haze ammunition is held aside - a ranged weapon without ammunition
// is never chosen, as a bow without arrows - and given back (past the corpse-round guard, counted legit) when combat ends, it
// dies, unloads, gets the book, before a save, or when the AI is switched off. The gun itself is never moved (its instance data
// stays). Main thread only.
struct HeldRound{RE::TESAmmo* ammo=nullptr;int count=0;};
inline std::unordered_map<RE::FormID,std::vector<HeldRound>> heldAmmo;
inline void holdAmmo(RE::Actor* a,bool dry){
    if(!a||isPlayer(a)||a->IsDead()||!a->IsInCombat()||(!dry&&entitled(a))||heldAmmo.contains(a->GetFormID()))return;
    const auto counts=a->GetInventoryCounts([](RE::TESBoundObject& b){auto m=b.As<RE::TESAmmo>();return m&&combat::bullets.contains(m);},true);
    std::vector<HeldRound> rows;
    for(const auto& [o,n]:counts)if(auto m=o?o->As<RE::TESAmmo>():nullptr;m&&n>0){rows.push_back({m,n});a->RemoveItem(m,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);}
    if(rows.empty())return;
    int total=0;for(auto& r:rows)total+=r.count;
    HAZE_DIAG_INFO("Haze NPC {}: {} Haze round(s) held aside during combat actor={:08X}",dry?"guns dry":"without the book",total,a->GetFormID());
    heldAmmo[a->GetFormID()]=std::move(rows);if(dry)dryHeld.insert(a->GetFormID());
}
inline void returnAmmo(RE::FormID id,const char* why){
    auto it=heldAmmo.find(id);if(it==heldAmmo.end())return;
    auto rows=std::move(it->second);heldAmmo.erase(it);const bool dry=dryHeld.erase(id)>0;
    auto a=RE::TESForm::LookupByID<RE::Actor>(id);if(!a)return;
    int total=0;for(auto& r:rows){ballistics::corpse::give(a,r.ammo,r.count);total+=r.count;}
    HAZE_DIAG_INFO("Haze NPC {}: {} Haze round(s) given back actor={:08X} why={}",dry?"guns dry":"without the book",total,id,why);
}
inline void returnAllAmmo(const char* why){std::vector<RE::FormID> ids;for(auto& [id,r]:heldAmmo)ids.push_back(id);for(auto id:ids)returnAmmo(id,why);}
inline void queueHold(RE::FormID id){
    SKSE::GetTaskInterface()->AddTask([id]{if(!running||!enabled.load())return;std::scoped_lock guard(mutex);holdAmmo(RE::TESForm::LookupByID<RE::Actor>(id),false);});
}
// No book / token: a Haze gun is not equipped by NPC AI (the player is never touched). An NPC that already holds one
// (an older save, a scripted equip) is unequipped once per combat; its vanilla launches are blocked either way.
using EquipFn=void(*)(RE::ActorEquipManager*,RE::Actor*,RE::TESBoundObject*,RE::ExtraDataList*,std::uint32_t,const RE::BGSEquipSlot*,bool,bool,bool,bool);
inline EquipFn originalEquip=nullptr;
inline void noteRefusal(RE::Actor* a){
    ++equipsRefused;std::uint32_t n=0;{std::scoped_lock g(blockMutex);n=++refused[a->GetFormID()];}
    if(n<=3||hazeDiagOn() &&n%20==0)SKSE::log::info("Haze NPC gun refused (no Haze's Gun Guide) actor={:08X} times={}",a->GetFormID(),n);
}
// (1.0, S2): equipObject - no exception leaves the hook (HookGuard.h); calls the game function on through forwardEquipObject
inline thread_local hazeHook::Done* equipObjectGuard=nullptr;
inline void forwardEquipObject(RE::ActorEquipManager* m,RE::Actor* a,RE::TESBoundObject* o,RE::ExtraDataList* x,std::uint32_t n,const RE::BGSEquipSlot* slot,bool queue,bool force,bool sounds,bool now){hazeHook::mark(equipObjectGuard);originalEquip(m,a,o,x,n,slot,queue,force,sounds,now);}
inline void equipObjectBody(RE::ActorEquipManager* m,RE::Actor* a,RE::TESBoundObject* o,RE::ExtraDataList* x,std::uint32_t n,const RE::BGSEquipSlot* slot,bool queue,bool force,bool sounds,bool now){
    if(a&&o&&!isPlayer(a)&&enabled.load(std::memory_order_relaxed)&&guide&&hazeGunForm(o)&&!entitledCached(a)){noteRefusal(a);if(a->IsInCombat())queueHold(a->GetFormID());return;}
    forwardEquipObject(m,a,o,x,n,slot,queue,force,sounds,now);
}
inline void equipObject(RE::ActorEquipManager* m,RE::Actor* a,RE::TESBoundObject* o,RE::ExtraDataList* x,std::uint32_t n,const RE::BGSEquipSlot* slot,bool queue,bool force,bool sounds,bool now){hazeHook::runVoid("equipObject",equipObjectGuard,[&]{equipObjectBody(m,a,o,x,n,slot,queue,force,sounds,now);},[&]{originalEquip(m,a,o,x,n,slot,queue,force,sounds,now);});}
inline bool installEquipHook(){
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED){SKSE::log::error("Haze NPC equip guard unavailable: MinHook {}",static_cast<int>(status));return false;}
    REL::Relocation<std::uintptr_t> entry{RELOCATION_ID(37938,38894)};   // ActorEquipManager::EquipObject (CommonLib)
    status=MH_CreateHook(reinterpret_cast<void*>(entry.address()),reinterpret_cast<void*>(&equipObject),reinterpret_cast<void**>(&originalEquip));
    if(status!=MH_OK){SKSE::log::error("Haze NPC equip guard unavailable: create {}",static_cast<int>(status));return false;}
    status=MH_EnableHook(reinterpret_cast<void*>(entry.address()));
    if(status!=MH_OK){MH_RemoveHook(reinterpret_cast<void*>(entry.address()));originalEquip=nullptr;SKSE::log::error("Haze NPC equip guard unavailable: enable {}",static_cast<int>(status));return false;}
    SKSE::log::info("Haze NPC equip guard installed (Haze guns need Haze's Gun Guide)");return true;
}

// Vanilla launches of a Haze gun by any NPC are ours: only the shot released below (authorized) leaves.
inline bool allowLaunch(RE::Actor* a,RE::TESObjectWEAP* w,RE::TESAmmo*){
    if(!a||isPlayer(a)||!enabled.load(std::memory_order_relaxed)||!w||!hazeRegistry::slotOf(w))return true;
    if(authorized==a)return true;
    ++launchesBlocked;{std::scoped_lock g(blockMutex);if(vanillaShots.size()>256)vanillaShots.clear();++vanillaShots[a->GetFormID()];}
    post(a->GetFormID());   // review C-M1: an NPC missed at registration (cap, late 3D, 3D reload) is queued again here
    return false;
}
inline float npcSpread(RE::Actor* a){
    const bool teammate=a&&a->IsPlayerTeammate();
    const float v=spreadFor(teammate,spreadScale.load(std::memory_order_relaxed),followerSpreadScale.load(std::memory_order_relaxed));
    static std::atomic_uint logs{0};
    if(hazeDiagOn() &&teammate&&logs.fetch_add(1,std::memory_order_relaxed)<8)SKSE::log::info("Haze NPC spread (test): teammate actor={:08X} x{:.2f}",a->GetFormID(),v);
    return v;
}
// rounds of an NPC holding a Haze gun leave only through the AI's batch removal (CombatBridge useAmmo guard).
inline bool ownsAmmo(const RE::Actor* a){
    if(!a||isPlayer(a)||!running||!enabled.load(std::memory_order_relaxed))return false;
    auto f=a->GetEquippedObject(false);return f&&hazeGunForm(f);
}

//
// Haze's rounds are never items for the player. Out of combat she carries no Haze rounds (the trade window shows none);
// at her combat start she gets one round of the class of every Haze gun she carries (infinite: never used up), the gun she
// holds - or else the first Haze gun she carries - is equipped with its round, and at her combat end they are taken away.
// Rounds the player puts in her inventory go back to the player when the menu closes; her record's 100 rounds are removed.
// the same for every HazeNpcGunInfinite companion (infiniteCompanion), not only Haze.
inline bool hazeRound(const RE::TESAmmo* m){
    if(!m)return false;
    for(std::size_t i=0;i<standardRounds.size();++i)if(standardRounds[i]==m||silverRounds[i]==m)return true;
    return false;
}
inline std::uint32_t hazeRoundLogs=0;
// arm: combat rounds; !arm: none. toPlayer: rounds found are moved to the player (else removed).
// recover (load / prepare): rounds up to the NPC record's own count are removed, any more (put in by the player - the
// 12-18 save: Haze kept the player's shotgun shells while / never ran) go back to the player.
inline void hazeRounds(RE::Actor* a,bool arm,bool toPlayer,bool recover=false){
    std::scoped_lock guard(mutex);
    auto em=RE::ActorEquipManager::GetSingleton();auto player=RE::PlayerCharacter::GetSingleton();
    if(!infiniteCompanion(a)||a->IsDead()||!em)return;
    std::vector<RE::TESAmmo*> want;RE::TESObjectWEAP* firstGun=nullptr;
    if(arm){
        const auto inv=a->GetInventory([](RE::TESBoundObject& b){return hazeGunForm(&b);});
        for(const auto& [obj,data]:inv){
            auto w=obj?obj->As<RE::TESObjectWEAP>():nullptr;if(!w||data.first<=0)continue;
            auto s=specOf(w);if(!s)continue;auto n=roundsOf(s->ammoClass).first;if(!n)continue;
            if(!firstGun)firstGun=w;if(std::find(want.begin(),want.end(),n)==want.end())want.push_back(n);
        }
    }
    RE::TESAmmo* heldRound=nullptr;
    if(!arm)if(auto w=held(a);hazeGunForm(w))if(auto s=specOf(w))heldRound=roundsOf(s->ammoClass).first;
    // L3: with the NPC gun AI off she fires the vanilla crossbow way and nothing restocks her in combat -
    // a combat stock instead of the one round (the out-of-combat path below takes it back as before).
    const int stock=enabled.load()?1:100;
    int moved=0,removed=0,added=0;
    for(const auto& [obj,n]:a->GetInventoryCounts()){
        auto m=obj?obj->As<RE::TESAmmo>():nullptr;if(!m||n<=0||!hazeRound(m))continue;
        // (12-18 log: every trade window close gave the player 1 round - the round track() grants for the held gun,
        // granted again 1 s later): out of combat that one round of the held gun stays with her (never given, never removed).
        const int keep=std::find(want.begin(),want.end(),m)!=want.end()?stock:!arm&&m==heldRound?1:0;if(n<=keep)continue;
        if(keep==0&&a->GetCurrentAmmo()==m)em->UnequipObject(a,m,nullptr,n,nullptr,false,false,false,true,nullptr);
        int give=toPlayer?n-keep:0;
        if(recover&&player){auto base=a->GetActorBase();const int own=base?std::max(0,base->GetObjectCount(m)):0;give=std::max(0,n-keep-own);}
        if(give>0&&player){a->RemoveItem(m,give,RE::ITEM_REMOVE_REASON::kStoreInContainer,nullptr,player);moved+=give;}
        if(n-keep-give>0){a->RemoveItem(m,n-keep-give,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);removed+=n-keep-give;}
    }
    for(auto* m:want)if(ownCount(a,m)<stock){topUp(a,m,stock);++added;}
    if(arm){
        auto w=held(a);if(!hazeGunForm(w)&&firstGun){em->EquipObject(a,firstGun,nullptr,1,nullptr,false,false,false,true);w=firstGun;}
        if(hazeGunForm(w))if(auto s=specOf(w))if(auto n=roundsOf(s->ammoClass).first;n&&count(a,n)>0&&a->GetCurrentAmmo()!=n)
            em->EquipObject(a,n,nullptr,1,nullptr,false,false,false,true);
        post(a->GetFormID());
    }
    if((moved||removed||added)&&hazeRoundLogs++<24)
        SKSE::log::info("Haze rounds ({}) actor={:08X}: {} to the player, {} removed, {} combat round(s) added",arm?"combat":"out of combat",a->GetFormID(),moved,removed,added);
}
// one companion (combat start / end) ...
inline void queueCompanionRounds(RE::FormID id,bool arm){
    SKSE::GetTaskInterface()->AddTask([id,arm]{
        if(!running)return;auto a=RE::TESForm::LookupByID<RE::Actor>(id);
        if(a&&a->Is3DLoaded())hazeRounds(a,arm&&a->IsInCombat(),false);
    });
}
// ... or, after a container menu closes, every loaded infinite companion of the player (the gift / trade window of a
// follower): rounds the player put in go back to the player.
inline void queueTeammateRounds(){
    SKSE::GetTaskInterface()->AddTask([]{
        if(!running)return;auto list=RE::ProcessLists::GetSingleton();if(!list)return;
        list->ForEachHighActor([](RE::Actor* a){
            if(a&&a->Is3DLoaded()&&!a->IsDead()&&a->IsPlayerTeammate()&&infiniteCompanion(a))hazeRounds(a,a->IsInCombat(),true);
            return RE::BSContainer::ForEachResult::kContinue;});
    });
}
struct Events:RE::BSTEventSink<RE::TESCombatEvent>,RE::BSTEventSink<RE::TESEquipEvent>{
    RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* e,RE::BSTEventSource<RE::TESCombatEvent>*)override{
        if(e&&e->actor&&e->actor->Is(RE::FormType::ActorCharacter)&&!e->actor->IsPlayerRef())post(e->actor->GetFormID());
        if(e&&e->actor&&infiniteCompanion(e->actor->As<RE::Actor>()))queueCompanionRounds(e->actor->GetFormID(),e->newState!=RE::ACTOR_COMBAT_STATE::kNone);
        return RE::BSEventNotifyControl::kContinue;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e,RE::BSTEventSource<RE::TESEquipEvent>*)override{
        if(e&&e->actor&&!e->actor->IsPlayerRef()){auto f=RE::TESForm::LookupByID(e->baseObject);if(f&&(f->IsWeapon()||f->IsAmmo()))post(e->actor->GetFormID());}
        return RE::BSEventNotifyControl::kContinue;
    }
};
inline Events events;
inline void init(){
    auto d=RE::TESDataHandler::GetSingleton();
    merchantBase=d->LookupForm<RE::TESNPC>(0x2200,"Haze_Arsenal.esp");enemyBase=d->LookupForm<RE::TESNPC>(0x2201,"Haze_Arsenal.esp");
    guide=d->LookupForm<RE::TESObjectBOOK>(guideId,"Haze_Arsenal.esp");token=d->LookupForm<RE::TESObjectARMO>(tokenId,"Haze_Arsenal.esp");
    reloadFaction=d->LookupForm<RE::TESFaction>(reloadFactionId,"Haze_Arsenal.esp");
    aimFaction=d->LookupForm<RE::TESFaction>(aimFactionId,"Haze_Arsenal.esp");
    userKeyword=d->LookupForm<RE::BGSKeyword>(userKeywordId,"Haze_Arsenal.esp");infiniteKeyword=d->LookupForm<RE::BGSKeyword>(infiniteKeywordId,"Haze_Arsenal.esp");
    if(!userKeyword||!infiniteKeyword)SKSE::log::warn("Haze NPC gun companions: keyword {:X} / {:X} missing in Haze_Arsenal.esp - only Haze herself keeps the companion rules",userKeywordId,infiniteKeywordId);
    if(!aimFaction)SKSE::log::warn("Haze NPC gun motions: aim faction {:X} missing in Haze_Arsenal.esp - NPCs keep the plain stance",aimFactionId);
    if(!reloadFaction)SKSE::log::warn("Haze NPC gun motions: reload faction {:X} missing in Haze_Arsenal.esp - NPC reloads keep the class motion",reloadFactionId);
    if(!guide||!token){SKSE::log::error("Haze NPC gun AI off: Haze's Gun Guide {:X} / token {:X} missing in Haze_Arsenal.esp",guideId,tokenId);enabled=false;return;}
    if(auto src=RE::ScriptEventSourceHolder::GetSingleton()){src->AddEventSink<RE::TESCombatEvent>(&events);src->AddEventSink<RE::TESEquipEvent>(&events);}
    installEquipHook();
}
// MCM [NpcGun]: bEnabled, iAmmoMode (0 real / 1 infinite), fSpread (0 - 5, default 2).
inline void settings(bool on,int mode,float spread,float followerSpread){
    if(on!=enabled.load()||static_cast<int>(ammoMode.load())!=mode||spread!=spreadScale.load()||followerSpread!=followerSpreadScale.load())
        SKSE::log::info("Haze NPC gun AI settings enabled={} ammo={} spread={:.2f} followerSpread={:.2f}",on,mode==1?"infinite":"real",spread,followerSpread);
    followerSpreadScale=std::clamp(followerSpread,0.f,5.f);
    enabled=on&&guide&&token;ammoMode=mode==1?AmmoMode::infinite:AmmoMode::real;spreadScale=std::clamp(spread,0.f,5.f);
}
// Haze's own NPCs carry the hidden token (they never needed the book).
inline void giveToken(RE::Actor* a){
    if(!a||!token)return;
    if(count(a,token)==0)a->AddObjectToContainer(token,nullptr,1,nullptr);
    std::scoped_lock g(blockMutex);entitledCache.erase(a->GetFormID());   // review C-L1: no stale "not entitled" answer
}
inline void begin(){
    running=true;
    auto epoch=generation.load();SKSE::GetTaskInterface()->AddTask([epoch]{
        if(!running||epoch!=generation.load())return;
        if(auto processes=RE::ProcessLists::GetSingleton())processes->ForEachHighActor([](RE::Actor* a){if(a&&!isPlayer(a)&&a->IsInCombat())post(a->GetFormID());return RE::BSContainer::ForEachResult::kContinue;});
    });
}

inline void startReload(RE::Actor* a,State& s,Reload why){
    // Rule 5 + the inventory rule: settle the counted rounds and read the stock again before loading.
    flush(a,s,"reload");restock(a,s);
    const int available=s.ledger.available(modeOf(a));s.mag.clampTo(available);
    if(s.mag.wants(s.spec,available,why==Reload::tactical)==Reload::none||!s.mag.start(s.spec,why))return;
    ++s.reloads;if(why==Reload::tactical)++s.tactical;s.reason=why==Reload::tactical?"tactical reload":"reloading";
    a->NotifyAnimationGraph("attackStop");
    const auto id=a->GetFormID();const auto epoch=generation.load();
    const std::int8_t rank=why==Reload::tactical&&s.spec.tacticalClip>0?2:1;   // rank 2 only when the Tactical clip times this reload
    SKSE::GetTaskInterface()->AddTask([id,epoch,rank]{
        std::scoped_lock guard(mutex);if(epoch!=generation.load())return;
        auto i=states.find(id);auto a=RE::TESForm::LookupByID<RE::Actor>(id);
        if(!running||i==states.end()||!i->second.mag.reloading||!a||!a->Is3DLoaded())return;
        markReload(a,i->second.rank,rank);   // before the event: OAR picks the clip when reloadStart enters the state
        if(!a->NotifyAnimationGraph("reloadStart")){
            markReload(a,i->second.rank,0);
            // review C-L4: after 3 refusals in a row the reload completes on time without the motion (no silent gun)
            if(++i->second.graphRefusals<3){i->second.mag.cancel();i->second.mag.cooldown=2.f;i->second.reason="reload graph refused";return;}
            i->second.reason="reloading (no motion)";
        }else{i->second.graphRefusals=0;if(visualEvent)visualEvent(a,i->second.weapon,i->second.spec,1,std::max(0,i->second.spec.capacity-i->second.mag.loaded));}
        playAt(a,reloadSound,i->second.sound);
    });
    if(hazeDiagOn())SKSE::log::info("Haze NPC reload start actor={:08X} why={} loaded={} available={}",id,why==Reload::tactical?"tactical":"empty",s.mag.loaded,available);
}

inline void tick(float dt){
    if(!running||!std::isfinite(dt)||dt<=0)return;
    clock+=std::min(dt,.1f);if(clock<.05f)return;const float elapsed=clock;clock=0;
    // review C-M2: switching the AI off settles every tracked NPC, clears its reload rank and forgets the state - a rank
    // left at 1-4 would play the reload / cycle on every vanilla attack (and stay in the save)
    static bool wasOn=true;
    if(!enabled.load()){
        if(wasOn){
            wasOn=false;std::scoped_lock guard(mutex);
            for(auto& [id,s]:states){auto a=RE::TESForm::LookupByID<RE::Actor>(id);flush(a,s,"AI off");stopSound(s);markReload(a,s.rank,0);markAim(a,s.aim,0);}
            states.clear();parked.clear();waiting.clear();{std::scoped_lock g(inboxMutex);inbox.clear();}returnAllAmmo("AI off");
            SKSE::log::info("Haze NPC gun AI off: tracked NPCs settled and released");
        }
        return;
    }
    wasOn=true;
    std::unordered_set<RE::FormID> queued;{std::scoped_lock g(inboxMutex);queued.swap(inbox);}
    for(auto id:queued){
        auto a=RE::TESForm::LookupByID<RE::Actor>(id);if(!a||isPlayer(a)||a->IsDead())continue;
        if(!a->IsInCombat()){std::scoped_lock guard(mutex);parked.erase(id);}   // combat over: the next fight starts full (rule 4)
        if(!track(a)&&a->IsInCombat()&&!eligible(a)&&hazeGunForm(held(a))&&!entitled(a)){
            // An NPC that already holds a Haze gun without the book: drop it to the hand slot once, AI picks another weapon.
            noteRefusal(a);if(auto em=RE::ActorEquipManager::GetSingleton())em->UnequipObject(a,held(a),nullptr,1,nullptr,true,false,false);
            std::scoped_lock guard(mutex);holdAmmo(a,false);
        }
    }
    std::scoped_lock guard(mutex);
    // V8: a slot is free (an NPC died, left or ran dry; or the MCM limit was raised) - the waiting NPCs register on the next update
    for(std::size_t n=retrySlots(waiting.size(),states.size(),maxActors.load(std::memory_order_relaxed));n>0;--n){const auto id=*waiting.begin();waiting.erase(waiting.begin());post(id);}
    // held Haze rounds of NPCs without the book go back when the fight is over for them
    if(!heldAmmo.empty()){
        std::vector<std::pair<RE::FormID,const char*>> back;
        for(auto& [id,rows]:heldAmmo){auto a=RE::TESForm::LookupByID<RE::Actor>(id);
            if(!a){back.emplace_back(id,"gone");continue;}
            const char* why=a->IsDead()?"death":!a->Is3DLoaded()?"unload":!a->IsInCombat()?"combat end":(!dryHeld.contains(id)&&entitled(a))?"book":nullptr;
            if(why)back.emplace_back(id,why);}
        for(auto& [id,why]:back)returnAmmo(id,why);
    }
    int launches=0;   // the ammunition mode is per actor (modeOf)
    struct Ready{RE::FormID id;State* s;RE::Actor* a;RE::NiPointer<RE::Actor> target;float range;};
    std::vector<Ready> ready;
    for(auto it=states.begin();it!=states.end();){
        const auto id=it->first;auto& s=it->second;auto a=RE::TESForm::LookupByID<RE::Actor>(id);
        if(!a){parked.erase(id);it=states.erase(it);continue;}
        if(a->IsDead()||!a->Is3DLoaded()||held(a)!=s.weapon||a->GetCurrentAmmo()!=s.ammo){
            const bool swap=!a->IsDead()&&a->Is3DLoaded();
            if(swap&&s.mag.initialized)parked[id]={s.weapon,s.ammo,s.mag.loaded};else parked.erase(id);
            flush(a,s,a->IsDead()?"death":!a->Is3DLoaded()?"unload":"weapon change");stopSound(s);markReload(a,s.rank,0);markAim(a,s.aim,0);it=states.erase(it);
            if(!a->IsDead()&&a->Is3DLoaded())post(id);   // a new gun / ammunition registers again
            continue;
        }
        ++it;
        const auto mode=modeOf(a);
        s.mag.tick(elapsed);s.losAge+=elapsed;
        if(!a->IsInCombat()){
            markReload(a,s.rank,0);markAim(a,s.aim,0);s.aimHold=0;
            if(s.inCombat){flush(a,s,"combat end");restock(a,s);s.mag.refill(s.spec,s.ledger.available(mode));stopSound(s);s.inCombat=false;}
            s.reason="not in combat";continue;
        }
        s.inCombat=true;
        if(!a->IsWeaponDrawn()){if(s.ledger.owed)flush(a,s,"sheathe");if(s.mag.reloading){s.mag.cancel();stopSound(s);}markReload(a,s.rank,0);markAim(a,s.aim,0);s.aimHold=0;s.reason="weapon sheathed";continue;}
        const auto state=a->AsActorState();
        if(a->IsStaggering()||a->IsInKillMove()||(state&&state->GetKnockState()!=RE::KNOCK_STATE_ENUM::kNormal)){
            if(s.mag.reloading){s.mag.cancel();++s.cancels;stopSound(s);}markReload(a,s.rank,0);markAim(a,s.aim,0);s.aimHold=0;s.reason="stagger/killmove/knockdown";continue;   // rule 3
        }
        const int available=s.ledger.available(mode);
        if(s.mag.cycleDue()){   // the bolt / pump after a shot (OAR rank 4 = the gun's Cycle / Pump set)
            const auto epoch=generation.load();
            SKSE::GetTaskInterface()->AddTask([id,epoch]{
                std::scoped_lock guard(mutex);if(epoch!=generation.load())return;
                auto i=states.find(id);auto a=RE::TESForm::LookupByID<RE::Actor>(id);
                if(!running||i==states.end()||!i->second.mag.cycling()||!a||!a->Is3DLoaded())return;
                markReload(a,i->second.rank,4);if(!a->NotifyAnimationGraph("reloadStart"))markReload(a,i->second.rank,0);
            });
            static unsigned cycleLogs=0;if(hazeDiagOn() &&cycleLogs<24){++cycleLogs;SKSE::log::info("Haze NPC cycle actor={:08X} length={:.2f}",id,s.spec.cycle);}
        }
        if(s.mag.cycleDone())markReload(a,s.rank,0);
        if(s.mag.reloading){
            if(s.mag.chargeDue()){   // the handle / slide after an empty reload (OAR rank 3 = the gun's Charge set)
                const auto epoch=generation.load();
                SKSE::GetTaskInterface()->AddTask([id,epoch]{
                    std::scoped_lock guard(mutex);if(epoch!=generation.load())return;
                    auto i=states.find(id);auto a=RE::TESForm::LookupByID<RE::Actor>(id);
                    if(!running||i==states.end()||!i->second.mag.reloading||!a||!a->Is3DLoaded())return;
                    markReload(a,i->second.rank,3);a->NotifyAnimationGraph("reloadStart");
                });
                if(hazeDiagOn())SKSE::log::info("Haze NPC charge actor={:08X} after {:.2f} s",id,s.mag.elapsed);
            }
            if(!s.mag.complete(s.spec,available)){s.reason="reloading";continue;}
            markReload(a,s.rank,0);
            if(visualEvent)visualEvent(a,s.weapon,s.spec,2,0);   // the NPC's gun shows its magazine again
            if(hazeDiagOn())SKSE::log::info("Haze NPC reload complete actor={:08X} loaded={}/{}",id,s.mag.loaded,s.spec.capacity);
        }
        auto controller=a->GetActorRuntimeData().combatController;
        auto target=controller?controller->targetHandle.get():RE::NiPointer<RE::Actor>{};
        const bool gone=!target||target->IsDead()||!target->Is3DLoaded();
        float range=0,angle=0;bool inRange=false;
        if(!gone){
            const auto delta=target->GetPosition()-a->GetPosition();range=delta.Length();
            angle=std::remainder(std::atan2(delta.x,delta.y)-a->GetAimHeading(),6.2831853f);
            const auto r=engagement(s.spec.cls);inRange=range>=r.min&&range<=r.max;
            if(s.losAge>=.3f){bool unused=false;s.los=a->HasLineOfSight(target.get(),unused);s.losAge=0;}
        }else s.los=false;
        s.lull.see(!gone&&s.los,elapsed);
        {   // aim state for the NPC copies of the player's ADS / pose sets
            const bool fleeing=controller&&controller->state&&controller->state->isFleeing;
            if(!gone&&!fleeing&&inRange&&s.los&&std::abs(angle)<=.6f)s.aimHold=.6f;else s.aimHold=std::max(0.f,s.aimHold-elapsed);
            const bool busy=s.mag.reloading||s.mag.cycling();
            markAim(a,s.aim,s.aimHold>0&&!busy?2:0);
            static unsigned aimLogs=0;if(hazeDiagOn() &&s.aim==2&&aimLogs<12){++aimLogs;SKSE::log::info("Haze NPC aim pose (test): actor={:08X} range={:.0f} angle={:.2f}",id,range,angle);}
        }
        if(const auto why=s.mag.wants(s.spec,available,s.lull.now(gone,!gone&&!inRange));why!=Reload::none&&s.mag.cooldown<=0){startReload(a,s,why);continue;}
        if(s.mag.loaded==0){s.reason="no ammunition";if(s.ledger.owed)flush(a,s,"magazine empty");
            if(mode==AmmoMode::real&&available==0&&!s.mag.reloading)queueFallback(id);   // silver / another gun / melee
            continue;}
        if(!s.mag.canFire()){s.reason="cadence";continue;}
        // the sniper's aim settles again after the target, range, facing or line of sight is lost
        if(gone||!inRange||std::abs(angle)>.35f||!s.los)s.settle.ready(s.spec.cls,0,false,elapsed,0);
        if(gone||(controller->state&&controller->state->isFleeing)){s.reason="no target";continue;}
        if(!inRange){s.reason="outside engagement range";continue;}
        if(std::abs(angle)>.35f){s.reason="turning to target";continue;}
        if(!s.los){s.reason="line of sight blocked";continue;}
        if(!s.settle.ready(s.spec.cls,target->GetFormID(),true,elapsed,roll())){s.reason="settling aim";continue;}
        ready.push_back({id,&s,a,target,range});
    }
    // review C-L9: the per-update launch cap starts at a different ready NPC each update, so no NPC is always last
    static std::size_t rotation=0;
    const std::size_t n=ready.size();if(n)rotation=(rotation+1)%n;
    for(std::size_t k=0;k<n;++k){
        auto& [id,sp,a,target,range]=ready[(rotation+k)%n];auto& s=*sp;const auto mode=modeOf(a);
        if(launches>=launchesPerTick){s.reason="launch cap";continue;}
        RE::ProjectileHandle projectile;aimPoint=chestOf(target.get());aimSet=true;authorized=a;RE::Projectile::LaunchArrow(&projectile,a,s.ammo,s.weapon);authorized=nullptr;aimSet=false;
        if(!projectile.get()){s.reason="launch failed";s.mag.cooldown=.5f;continue;}
        ++launches;++s.shots;s.ledger.shot(mode);s.mag.fired(s.spec,roll(),roll());s.reason="firing";
        if(visualEvent)visualEvent(a,s.weapon,s.spec,0,0);   // NPC casings / part motion (MCM, default off)
        RE::BSSoundHandle shot;playAt(a,s.weapon->attackSound,shot);
        if(mode==AmmoMode::real&&s.ledger.available(mode)==0)flush(a,s,"exhausted");
        if(hazePerf::sample(hazePerf::npcShots))HAZE_DIAG_INFO("Haze NPC shot actor={:08X} target={:08X} loaded={} range={:.0f}",id,target->GetFormID(),s.mag.loaded,range);
    }
}
// kSaveGame: counted rounds leave the inventory before the save is written.
inline void flushAll(){
    std::scoped_lock guard(mutex);
    for(auto& [id,s]:states)if(s.ledger.owed)if(auto a=RE::TESForm::LookupByID<RE::Actor>(id))flush(a,s,"save");
    returnAllAmmo("save");   // the save keeps every round in the NPC's inventory
}
inline void reset(){
    std::scoped_lock guard(mutex);running=false;++generation;clock=0;
    for(auto& [id,s]:states)stopSound(s);states.clear();
    parked.clear();waiting.clear();heldAmmo.clear();dryHeld.clear();ammoFixAt.clear();{std::scoped_lock g(inboxMutex);inbox.clear();}{std::scoped_lock g(blockMutex);refused.clear();entitledCache.clear();vanillaShots.clear();}
}
inline void report(){
    std::scoped_lock guard(mutex);auto c=RE::ConsoleLog::GetSingleton();
    if(c)c->Print("Haze NPC gun AI: %s, ammo %s, spread x%.2f; tracked %u/%u; vanilla launches blocked %llu; equips refused %llu",
        enabled.load()?"ON":"OFF",ammoMode.load()==AmmoMode::infinite?"infinite":"real",spreadScale.load(),static_cast<unsigned>(states.size()),maxActors.load(),
        static_cast<unsigned long long>(launchesBlocked.load()),static_cast<unsigned long long>(equipsRefused.load()));
    for(auto& [id,s]:states){
        if(c)c->Print("%08X gun %08X: %d/%d stock %d owed %d reload=%d shots=%u reloads=%u (tactical %u, cancelled %u) - %s",id,s.weapon?s.weapon->GetFormID():0,
            s.mag.loaded,s.spec.capacity,s.ledger.stock,s.ledger.owed,s.mag.reloading,s.shots,s.reloads,s.tactical,s.cancels,s.reason);
        SKSE::log::info("Haze NPC status actor={:08X} loaded={}/{} stock={} owed={} reload={} shots={} reloads={} tactical={} cancels={} reason={}",id,s.mag.loaded,
            s.spec.capacity,s.ledger.stock,s.ledger.owed,s.mag.reloading,s.shots,s.reloads,s.tactical,s.cancels,s.reason);
    }
    std::scoped_lock g(blockMutex);for(auto& [id,n]:refused)if(c)c->Print("%08X: Haze gun refused %u time(s) - no Haze's Gun Guide",id,n);
}
// N1 keeps no cosave record: counted rounds are flushed before every save, the magazine restarts full after a load.
inline void save(SKSE::SerializationInterface*){}
inline void load(SKSE::SerializationInterface*,unsigned,unsigned){}
}
