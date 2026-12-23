#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "PerkValues.h"
#include <optional>
#include "../../shared/AdsState.h"
#include "PowerPolicy.h"
#include "PowerAudioPolicy.h"
#include "PowerTimePolicy.h"
#include "ProcNotices.h"
#include "ProcLabels.h"
#include "NoticePolicy.h"
#include "CenterNotices.h"
#include "CriticalNoticePolicy.h"
#include "../../native/src/CombatNotices.h"
#include "SneakDamagePolicy.h"
#include "WidowmakerPolicy.h"
#include "../references/CustomSkills/include/CustomSkills/Interfaces.h"
#include "XPBalance.h"
#include "ShotgunPelletPerks.h"
#include "ShotgunPerkPolicy.h"
#include "RaceCategoryPolicy.h"
#include "ProjectileCleanupPolicy.h"
#include "../../native/src/ShotAccounting.h"
#include "../../native/src/HitConditions.h"
#include "../../native/src/CastInterrupt.h"
#include "../../native/src/WeaponRegistry.h"
#include <memory>
#include <array>
#include <unordered_map>
#include <unordered_set>
#include <random>
#include <mutex>
#include <fstream>

// Installation/progress survives an unavailable CSF. Only runtime effects are
// gated by a successful registration check after each load.
namespace hazeSkill {
using namespace haze::marksmanship;
inline constexpr auto plugin="Haze_Arsenal_Marksmanship.esp";
inline constexpr unsigned record=0x484D534B;
inline CustomSkills::CustomSkillsInterface* api=nullptr;
inline std::atomic_bool integrationReady=false;
inline std::atomic_int effectsTransition=-1; // consumed by the main update after releasing integration mutex
inline RE::TESGlobal *level=nullptr,*useXP=nullptr,*gate=nullptr,*powerGlobal=nullptr,*resetGlobal=nullptr,*cqcGlobal=nullptr,*slamGlobal=nullptr,*counterGlobal=nullptr;
inline float observedLevel=-1;
inline std::array<std::array<RE::BGSPerk*,5>,shotgun::capacity> forms{};
inline std::array<unsigned,shotgun::capacity> ranks{};
inline std::vector<unsigned> perkFamilies;
inline std::unordered_map<RE::FormID,shotgun::Cooldown> shotgunCooldowns;
inline double quickDue=0,quickUntil=0;
inline bool wasQuickDodge=false;
inline std::function<void(RE::FormID,int,std::uint32_t)> quickRefill;
inline std::array<std::array<RE::SpellItem*,2>,3> spells{};
inline std::array<RE::SpellItem*,3> zoomSpells{};
inline std::unordered_map<RE::TESObjectWEAP*,WeaponClass> weapons;
inline PowerController powers;
inline std::recursive_mutex mutex;
inline double clock=0,cacheDue=0,stationarySince=0;
inline bool previousCombat=false;
inline RE::FormID activeWeapon=0;
inline std::uint32_t activeOwner=0; // modded instance marker; same WEAP is not the same gun
inline unsigned epoch=0,sessionGeneration=0;
inline std::atomic_int requestedPower=0;
inline PowerEnd pendingEnd{};
inline float lastRecoil=1;
inline std::function<int()> loadedRounds;
inline double casketDue=0;
inline WidowmakerWindow widow;
inline FirstRoundAfterReload firstRound;
inline std::uint64_t launchSequence=0,dmrLastSequence=0;
inline RE::FormID dmrTarget=0;
inline unsigned dmrCount=0,tenCount=0;
inline double dmrLast=0,dmrStart=0,tenLast=0;
inline PhotonCounter photonHits;
inline RestartingWindow hitRun;          // each SMG hit restarts 1/1.5/2 s
inline IndependentStacks<2> runGunStacks;
inline NonRefreshingWindow cqb,cqc,doubleTap;
inline DesperadoState desperado;         // pistol drawn 8 s -> next shot empowered
inline bool steadyActive=false;          // AR stance: stationary >= 1 s
inline std::atomic<float> growthPerLevel=.002f; // MCM [Marksmanship] fDamageGrowth (percent per level)
// Read from any thread by the ADS movement/stamina paths; written by update().
inline std::atomic<float> adsStaminaScale=1.f,adsMovementPenaltyScale=1.f;
inline std::unordered_map<RE::TESRace*,RaceCategory> raceCategories;
inline constexpr unsigned steadyStance=15,steadyAim=33;
// the core DLL's bipod brace (hazeModRuntime::braced), written by the core update; update() shows it like Stand Steady.
inline std::atomic_bool bipodActive{false};
inline bool bipodShown=false;
// Counter Blast cooldown marker waiting for its shell.
inline shotgun::CounterMarkQueue<RE::ActorHandle> counterMarks;
void flushCounterMarks(bool finishedOnly);
inline std::unordered_map<RE::FormID,double> dmrTargets;
inline std::unordered_set<RE::FormID> rewarded,endlessRolls;
inline CenterNotices centerNotices;
inline PowerVisualTail visualTail;
NoticeState persistentNoticeState(unsigned id);
inline ProcNotices procNotices;
inline double priorityNoticeUntil=0;
inline std::atomic_int notificationMode=1;
inline unsigned noticeRevision=0;
inline std::function<void()> storyChanged;
inline std::function<void(DeadEyeAudioEvent)> deadEyeAudio;
inline std::function<void(Power,unsigned)> powerTimeChanged;
inline bool moduleInstalled(){return level&&gate;}
inline bool enabled(){return moduleInstalled()&&integrationReady.load(std::memory_order_acquire)&&gate->value>=1;}
inline void syncPowerTime(){if(powerTimeChanged)powerTimeChanged(enabled()?powers.kind():Power::none,enabled()?powers.rank():0);}
inline void endedAudio(const PowerEnd& e){
    visualTail.ended(e,clock);
    syncPowerTime();
    if(deadEyeAudio&&enhancedShotEnd(e)){deadEyeAudio(e.power==Power::curtainCall?DeadEyeAudioEvent::curtainFired:DeadEyeAudioEvent::fired);return;}
    if(deadEyeAudio&&e.power==Power::deadEye)
        deadEyeAudio(e.reason==PowerEndReason::expired?DeadEyeAudioEvent::expired:
                     e.reason==PowerEndReason::shot?DeadEyeAudioEvent::fired:DeadEyeAudioEvent::cancelled);
}
struct Shot {RE::FormID weapon=0;WeaponClass cls=WeaponClass::none;unsigned epoch=0;std::uint64_t sequence=0;bool first=false,last=false;PowerShot power;float covertFraction=0;std::shared_ptr<ufg::ShotXP> shellXP;std::shared_ptr<shotgun::ShellHits> shellHits;bool aimed=false;float criticalDamage=-1;bool desperado=false;RE::ObjectRefHandle source;};
void extraLaunch(Shot&);
void shotgunHit(RE::Actor*,const Shot&,RE::HitData&,float&,float&);
void shotgunDodge(RE::TESObjectWEAP*,bool);
void extraHit(RE::Actor*,const Shot&,bool,float&,float&);
void kill(RE::Actor*,WeaponClass,RE::FormID);
SneakPerkEffect sneakEffectFor(const Shot&,bool head);
inline std::unordered_map<RE::FormID,Shot> projectiles;
inline ProjectileCleanup projectileCleanup;
inline std::unordered_map<RE::FormID,RE::ActorHandle> bleedTargets;
inline unsigned ownedRank(unsigned id){return id<ranks.size()?ranks[id]:0;}
inline unsigned rank(unsigned id){return enabled()?ownedRank(id):0;}
inline unsigned extraShotgunPellets(){
    if constexpr(shotgunPelletPerks.empty())return 0;
    std::scoped_lock guard(mutex);
    if(!enabled())return 0;
    return shotgunPelletBonus(shotgunPelletPerks,[](unsigned id){return rank(id);});
}
template<class... T>float value(unsigned id,T... v){return rankValue(rank(id),std::array<float,sizeof...(T)>{static_cast<float>(v)...});}
// H3: rank tables come from perk_values.json (PerkValues.h).
template<std::size_t N>float value(unsigned id,const std::array<float,N>& table){return rankValue(rank(id),table);}
inline WeaponClass formType(RE::TESObjectWEAP* gun){auto i=weapons.find(gun);return i==weapons.end()?WeaponClass::none:i->second;}
// R4 (phase 3): the player's held instance class (class field, set by the plugin), else the form's class.
inline std::optional<WeaponClass>(*instanceType)(RE::TESObjectWEAP*)=nullptr;
inline WeaponClass type(RE::TESObjectWEAP* gun){if(instanceType)if(const auto t=instanceType(gun))return *t;return formType(gun);}
inline float randomUnit(){thread_local std::mt19937 generator(std::random_device{}());return std::generate_canonical<float,24>(generator);}
inline void setNotificationMode(RE::StaticFunctionTag*,int mode){
    std::scoped_lock guard(mutex);mode=validNoticeMode(mode);
    if(notificationMode.exchange(mode,std::memory_order_relaxed)==mode)return;
    ++noticeRevision;procNotices={};centerNotices.clearTemporary();priorityNoticeUntil=0;
}
inline void notify(const char* text,unsigned persistentId=0){
    std::scoped_lock guard(mutex);
    auto channels=noticeChannels(notificationMode.load(std::memory_order_relaxed));
    if(persistentId)centerNotices.add(persistentId,true,clock,text);
    else if(channels.center)centerNotices.add(175,false,clock,text);
    if(!channels.center&&!channels.engine)return;
    priorityNoticeUntil=clock+1.5;
    if(!channels.engine)return;
    const auto generation=sessionGeneration,revision=noticeRevision;
    SKSE::GetTaskInterface()->AddTask([message=std::string(text),generation,revision]{
        std::scoped_lock guard(mutex);
        if(generation==sessionGeneration&&revision==noticeRevision&&noticeChannels(notificationMode.load(std::memory_order_relaxed)).engine)
            RE::SendHUDMessage::ShowHUDMessage(message.c_str());
    });
}
inline void notifyCritical(){
    // CriticalNoticeReceipt still deduplicates native/custom paths per hit.
    // This display has separate MCM toggles and never enters perk notice rows.
    hazeCombatNotices::post(false,true);
}
inline void notifyProc(unsigned id){
    std::scoped_lock guard(mutex);
    if(id>=procLabels.size()||procLabels[id].empty())return;
    const auto channels=noticeChannels(notificationMode.load(std::memory_order_relaxed));
    if(persistentProc(id))centerNotices.add(id,true,clock);
    if(engineProcNotice(id,channels)||(channels.center&&!persistentProc(id)))procNotices.add(id);
}
inline void flushProcNotices(){
    auto channels=noticeChannels(notificationMode.load(std::memory_order_relaxed));
    if(!channels.center&&!channels.engine){procNotices={};return;}
    if(!procNotices.size||clock<priorityNoticeUntil)return;
    auto batch=procNotices.take(clock);if(!batch[0].count)return;
    std::string text;
    for(auto row:batch)if(row.count){
        if(persistentProc(row.id)&&!persistentNoticeState(row.id).active)continue;
        const unsigned cap=row.id==86?2:0;
        const unsigned stacks=row.id==86?runGunStacks.count(clock):0;
        auto line=procNoticeText(HZT(procLabels[row.id].data()),row.count,stacks,cap);   // H4: translated at output (labels are literals)
        if(line.empty())continue;
        if(!text.empty())text+='\n';
        text+=line;
        if(channels.center&&!persistentProc(row.id))centerNotices.add(row.id,false,clock,line);
    }
    if(text.empty())return;
    if(channels.engine)RE::SendHUDMessage::ShowHUDMessage(text.c_str());
    if(hazePerf::verbose)HAZE_DIAG_INFO("Haze perk notice: {}",text);
}
inline void refreshRanks(){
    const hazePerf::PhaseSample sample{hazePerf::rankPass};
    auto p=RE::PlayerCharacter::GetSingleton();ranks.fill(0);if(!p)return;
    for(auto i:perkFamilies)for(unsigned r=5;r>0;--r)if(forms[i][r-1]&&p->HasPerk(forms[i][r-1])){ranks[i]=r;break;}
    if(slamGlobal)slamGlobal->value=rank(shotgun::slamFire)?1.f:0.f;
    for(unsigned i=0;i<3;++i){
        auto r=enabled()?ranks[std::array<unsigned,3>{49,131,160}[i]]:0;
        for(unsigned j=0;j<2;++j)if(auto spell=spells[i][j]){
            if(r==j+1){if(!p->HasSpell(spell))p->AddSpell(spell);}
            else if(p->HasSpell(spell))p->RemoveSpell(spell);
        }
    }
    constexpr std::array<std::pair<unsigned,unsigned>,3> zoomRanks{{{147,1},{151,1},{151,2}}};
    for(unsigned i=0;i<zoomSpells.size();++i)if(auto spell=zoomSpells[i]){
        auto [family,ordinal]=zoomRanks[i];
        const bool wanted=enabled()&&forms[family][ordinal]&&p->HasPerk(forms[family][ordinal]);
        if(wanted){if(!p->HasSpell(spell))p->AddSpell(spell);}
        else if(p->HasSpell(spell))p->RemoveSpell(spell);
    }
}
inline void clearTransient(bool clearVisual=true){
    centerNotices.clear();procNotices={};if(clearVisual)visualTail.clear();
    stationarySince=clock; // A new equip/combat epoch must earn its own stationary delay.
    ++epoch;quickUntil=0;wasQuickDodge=false;firstRound.clear();dmrTarget=dmrCount=tenCount=0;dmrTargets.clear();
    photonHits.clear();hitRun.clear();runGunStacks.clear();steadyActive=false;   // Desperado follows the drawn pistol in update()
    flushCounterMarks(false); // an epoch change still starts the cooldown of an already-procced target
    cqb.clear();cqc.clear();doubleTap.clear();widow.clear();
    if(cqcGlobal)cqcGlobal->value=0;
}
// CIF authoring category of the target's race; unknown when absent from the table.
inline RaceCategory raceCategory(RE::Actor* actor){
    if(!actor)return RaceCategory::unknown;
    auto found=raceCategories.find(actor->GetRace());return found==raceCategories.end()?RaceCategory::unknown:found->second;
}
// (1.0): the centre notice row - MCM [Marksmanship] fNoticeTop (% from the top, 5-95, default 72),
// fNoticeSize (10-40, default 18) and bNoticePersistent (default 1; 0 = a lasting-effect row shows 2.5 s when it starts).
inline std::atomic<float> noticeTop{72.f},noticeSize{18.f};
inline void readNoticeLayout(){
    float top=72.f,size=18.f,persistent=1.f;
    for(auto path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        {std::ifstream in(path);if(in)readMarksmanshipFloat(in,"fNoticeTop",top,5.f,95.f);}
        {std::ifstream in(path);if(in)readMarksmanshipFloat(in,"fNoticeSize",size,10.f,40.f);}
        {std::ifstream in(path);if(in)readMarksmanshipFloat(in,"bNoticePersistent",persistent,0.f,1.f);}
    }
    std::scoped_lock guard(mutex);
    const bool brief=persistent<.5f;
    if(noticeTop.exchange(top)!=top||noticeSize.exchange(size)!=size||centerNotices.brief!=brief)
        SKSE::log::info("Marksmanship centre notices: top {:.0f}%, size {:.0f}, lasting effects {}",top,size,brief?"shown 2.5 s when they start":"shown while active");
    centerNotices.brief=brief;
}
// Gun Mastery growth (MCM percent per Marksmanship level, default 0.2, 0~1).
inline void readGrowthSetting(){
    float percent=.2f;
    for(auto path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){std::ifstream in(path);if(in)readMarksmanshipFloat(in,"fDamageGrowth",percent,0.f,1.f);}
    const float perLevel=percent*.01f;
    if(growthPerLevel.exchange(perLevel)!=perLevel)SKSE::log::info("Gun Mastery growth {:.3f}% per Marksmanship level",percent);
}
inline void loadRaceCategories(RE::TESDataHandler* d){
    raceCategories.clear();std::ifstream file("Data/SKSE/Plugins/HazeRaceCategory.txt");std::string line;unsigned rows=0,missing=0,invalid=0;
    if(!file){SKSE::log::warn("HazeRaceCategory.txt missing; perk race conditions use keyword rules");return;}
    while(std::getline(file,line)){
        if(line.empty()||line[0]=='#'||line=="\r")continue;
        auto row=parseRaceCategoryRow(line);if(!row){++invalid;continue;}
        if(!d->LookupModByName(row->plugin)){++missing;continue;}
        if(auto race=d->LookupForm<RE::TESRace>(row->local,row->plugin)){raceCategories[race]=row->category;++rows;}else ++missing;
    }
    SKSE::log::info("Perk race categories loaded={} unavailable={} invalid={}",rows,missing,invalid);
}
inline void init(){
    auto d=RE::TESDataHandler::GetSingleton();
    level=d->LookupForm<RE::TESGlobal>(0x800,plugin);gate=d->LookupForm<RE::TESGlobal>(0x803,plugin);
    if(!level||!gate)return;
    gate->value=0;integrationReady=false;
    useXP=d->LookupForm<RE::TESGlobal>(0x804,plugin);powerGlobal=d->LookupForm<RE::TESGlobal>(0x806,plugin);resetGlobal=d->LookupForm<RE::TESGlobal>(0x807,plugin);
    cqcGlobal=d->LookupForm<RE::TESGlobal>(0x808,plugin);
    counterGlobal=d->LookupForm<RE::TESGlobal>(0x80A,plugin);if(counterGlobal)counterGlobal->value=0;
    slamGlobal=d->LookupForm<RE::TESGlobal>(0x809,plugin);if(slamGlobal)slamGlobal->value=0;
    for(unsigned i=0;i<forms.size();++i)for(unsigned r=0;r<5;++r)forms[i][r]=d->LookupForm<RE::BGSPerk>(0x900+i*8+r,plugin);
    perkFamilies.clear();for(unsigned i=0;i<forms.size();++i)if(std::any_of(forms[i].begin(),forms[i].end(),[](auto p){return p!=nullptr;}))perkFamilies.push_back(i);
    for(std::size_t i=0;i<hazeRegistry::originals;++i)if(auto w=hazeRegistry::originalForms[i])weapons.emplace(w,static_cast<WeaponClass>(variants[i].cal+1));
    // Registered extras use their profile's class until the perk rework reads class keywords.
    // a pack gun follows its perkClass (a new gun group gets the perks of the group it names).
    for(std::size_t k=0;k<hazeRegistry::extraCount;++k)weapons.emplace(hazeRegistry::extraForms[k],static_cast<WeaponClass>(hazePacks::classOf(hazeRegistry::originals+k,variants[hazeRegistry::extraProfiles[k]].cal)+1));
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<2;++j)spells[i][j]=d->LookupForm<RE::SpellItem>(0x850+i*2+j,plugin);
    for(unsigned i=0;i<zoomSpells.size();++i)zoomSpells[i]=d->LookupForm<RE::SpellItem>(0x8A0+i,plugin);
    loadRaceCategories(d);
    refreshRanks();
    SKSE::log::info("Marksmanship optional records found, gate={} guns={}; development integration",gate->value,weapons.size());
}
inline void request(RE::StaticFunctionTag*,int power){if(power>=0&&power<=3)requestedPower.store(power+1);}
inline void update(float dt,RE::TESObjectWEAP* equipped,bool drawn,bool aiming,std::uint32_t owner=0){
    std::scoped_lock guard(mutex);
    if(!enabled()){adsStaminaScale.store(1.f);adsMovementPenaltyScale.store(1.f);if(counterGlobal)counterGlobal->value=0;syncPowerTime();return;}
    // BSTimer realTimeDelta is unaffected by global slow time; caller skips pauses.
    auto timer=RE::BSTimer::GetSingleton();
    clock+=unpausedRealDelta(timer?timer->realTimeDelta:dt);
    auto p=RE::PlayerCharacter::GetSingleton();if(!p)return;
    bool combat=p->IsInCombat();auto id=equipped?equipped->GetFormID():0;
    const auto cls=type(equipped);
    bool changed=!sameGunOwner(id,owner,activeWeapon,activeOwner),ended=previousCombat&&!combat;
    if(changed||ended){clearTransient(changed);activeWeapon=id;activeOwner=owner;}
    if(changed)desperado.cancel();   // another gun or modified instance restarts the Desperado count
    if(!drawn)visualTail.clear();
    auto end=powers.update(clock,id,owner,drawn,ended);if(end){pendingEnd=end;endedAudio(end);}
    previousCombat=combat;
    if(resetGlobal&&resetGlobal->value>=1){resetGlobal->value=0;++noticeRevision;procNotices={};centerNotices.clear();visualTail.clear();priorityNoticeUntil=0;clearTransient();auto e=powers.end();if(e){pendingEnd=e;endedAudio(e);}refreshRanks();}
    if(clock>=cacheDue){refreshRanks();cacheDue=clock+1;if(observedLevel!=level->value){observedLevel=level->value;if(storyChanged)storyChanged();}}
    // C.Q.C is a plain damage bonus; the ALD CQC head/neck rule stays off.
    if(cqcGlobal)cqcGlobal->value=0;
    if(powerGlobal)powerGlobal->value=static_cast<float>(powers.kind());
    // (1.0): the rifle must be drawn - sheathed on the back it is neither active nor announced.
    if(cls==WeaponClass::assault&&rank(steadyStance)&&drawn){
        if(p->IsMoving())stationarySince=clock;
    }else stationarySince=clock;
    // Stand Steady: shown while active, removed as soon as the player moves or sheathes.
    const bool steady=cls==WeaponClass::assault&&rank(steadyStance)&&drawn&&clock-stationarySince>=1;
    if(steady&&!steadyActive)notifyProc(steadyStance);
    steadyActive=steady;
    // Desperado: 8 s with this pistol drawn (or since the last empowered shot) activates it; the persistent
    // "적용 중" row follows active() until the empowered shot. Holster/switch restarts the count.
    if(cls==WeaponClass::pistol&&rank(112)){if(desperado.observe(id,clock,drawn))notifyProc(112);}
    else desperado.cancel();
    // Counter Blast stagger gate for the perk entry's owner tab: a Haze shotgun
    // in hand and not bashing. The target tab adds distance and the marker.
    if(counterGlobal)counterGlobal->value=cls==WeaponClass::shotgun&&rank(shotgun::counterBlast)&&p->GetAttackState()!=RE::ATTACK_STATE_ENUM::kBash?1.f:0.f;
    // A missed pellet may never enter hit(). Retire only an invalid generation
    // handle, preserving every live/queued HitData source. Poll only while a
    // Counter Blast marker needs shell completion; no world scan or new hook.
    // a bullet the engine removed without a hit or impact (cell unload) keeps its row until the
    // next load. Bound the table: past 512 rows, drop only rows whose projectile no longer exists.
    // general missed-projectile maintenance at most four times
    // per unpaused second; shell completion remains immediate for Counter Blast.
    projectileCleanup.run(projectiles,clock,!counterMarks.empty(),[](const Shot& shot){return !shot.source.get();});
    flushCounterMarks(true);
    // ADS stamina drain / ADS movement penalty. Reductions from different perks multiply.
    float stamina=1.f,movePenalty=1.f;
    if(cls==WeaponClass::assault&&rank(43)>=3)stamina=reduced(stamina,.5f);
    if(cls==WeaponClass::smg){
        if(rank(86)>=2&&runGunStacks.count(clock)>=2)stamina=reduced(stamina,value(86,hazePerkValues::p86_stamina));
        movePenalty=reduced(movePenalty,value(6,hazePerkValues::p6_movement));
    }
    if(cls==WeaponClass::dmr)stamina=reduced(stamina,value(133,hazePerkValues::p133_stamina));
    if(cls==WeaponClass::sniper)stamina=reduced(stamina,value(151,hazePerkValues::p151_stamina));
    adsStaminaScale.store(stamina);adsMovementPenaltyScale.store(movePenalty);
    if(widow.update(clock,cls==WeaponClass::sniper&&rank(164)&&aiming&&drawn)){
        notifyProc(164);
        HAZE_DIAG_INFO("Widowmaker proc weapon={:08X} rank={} criticalPoints={:.0f} duration=4s noticeMode={}",id,rank(164),100*value(164,hazePerkValues::p164_criticalChance),notificationMode.load());
    }
    {   // bipod brace - one notice (center row + engine message, per the MCM notice mode) when it starts; the center row
        // stays while braced (re-added after a weapon / combat clear, without a second message) and leaves with the brace.
        const bool bipod=bipodActive.load(std::memory_order_relaxed);
        if(bipod&&!bipodShown)notifyProc(bipodNotice);
        else if(bipod)centerNotices.add(bipodNotice,true,clock);
        bipodShown=bipod;
    }
    flushProcNotices();
}
// Cancel a Dead Eye charge without firing (automatic ADS exit, F1).
inline void cancelCharge(){
    std::scoped_lock guard(mutex);if(!powers.charging(clock))return;
    if(deadEyeAudio)deadEyeAudio(DeadEyeAudioEvent::chargeCancel);
    powers.interruptCharge();
}
inline void interrupt(){
    std::scoped_lock guard(mutex);
    if(powers.kind()==Power::deadEye&&deadEyeAudio)deadEyeAudio(DeadEyeAudioEvent::chargeCancel);
    powers.interruptCharge();
    widow.interrupt();
}
inline bool chargeInput(bool pressed,bool allowed,int camera){
    std::scoped_lock guard(mutex);
    const bool was=powers.charging(clock);
    const bool fire=powers.chargeInput(pressed,allowed,clock,camera);
    const bool charging=powers.charging(clock);
    if(deadEyeAudio){
        if(!was&&charging)deadEyeAudio(DeadEyeAudioEvent::chargeStart);
        else if(was&&!charging&&!fire)deadEyeAudio(DeadEyeAudioEvent::chargeCancel);
    }
    // Charged release keeps the sound until confirmed projectile creation.
    return fire;
}
inline void reloadCompleted(RE::TESObjectWEAP* gun,int& loaded,int capacity,int stock,bool wasCycling){
    std::scoped_lock guard(mutex);if(!enabled()||!gun||wasCycling)return;
    firstRound.reloadCompleted(gun->GetFormID(),type(gun),loaded);
    if(type(gun)==WeaponClass::assault&&rank(40)&&!hazeGun::machineGun(gun->GetLocalFormID())){   // no Casket for machine guns
        const bool eligible=clock>=casketDue;
        const float roll=eligible?randomUnit():1.f,chance=value(40,hazePerkValues::p40_chance);
        const bool proc=eligible&&roll<chance;
        const int before=loaded;
        if(proc){
            // Absolute refill target, never loaded += bonus. Each completed
            // reload gets one roll; the magazine has already left reloading.
            loaded=casketReloadTarget(stock,capacity,static_cast<int>(value(40,hazePerkValues::p40_rounds)));casketDue=clock+6;
            if(loaded>before)notifyProc(40);
        }
        HAZE_DIAG_INFO("Casket reload weapon={:08X} rank={} eligible={} roll={:.4f} chance={:.2f} proc={} before={} after={} capacity={} stock={} added={}",
            gun->GetFormID(),rank(40),eligible,roll,chance,proc,before,loaded,capacity,stock,loaded-before);
    }
}
inline float recoil(RE::TESObjectWEAP* gun){
    std::scoped_lock guard(mutex);if(!enabled())return 1;
    float result=type(gun)==WeaponClass::assault?1-value(4,hazePerkValues::p4_recoil):1;
    return result*lastRecoil;
}
inline float movementSpread(RE::TESObjectWEAP* gun,float multiplier){
    // Launch can run on the Papyrus fallback thread while update refreshes ranks.
    std::scoped_lock guard(mutex);
    return enabled()&&type(gun)==WeaponClass::smg?1+(multiplier-1)*(1-value(6,hazePerkValues::p6_movement)):multiplier;
}
inline float pelletSpread(RE::TESObjectWEAP* gun){
    std::scoped_lock guard(mutex);return enabled()&&type(gun)==WeaponClass::shotgun?shotgun::spread(rank(shotgun::mastery)):1.f;
}
// spread perks, split by layer of the authored cone (Bloom::fire):
// base/maximum scale UFGGunTuning before ADS; adsBase/adsMaximum multiply the
// ADS floor/cap factors (ADS shots only); recovery scales degrees/second;
// cone scales the final cone (powers). All reductions multiply.
struct SpreadPerks {float base=1,maximum=1,adsBase=1,adsMaximum=1,recovery=1,cone=1;};
inline SpreadPerks spreadPerks(RE::TESObjectWEAP* gun,bool ads,bool live=true){
    std::scoped_lock guard(mutex);SpreadPerks s;if(!enabled()||!gun)return s;
    switch(type(gun)){
    case WeaponClass::assault:{
        const auto m=assaultMasterySpread(rank(4));s.base=m.base;s.maximum=m.maximum;
        s.adsBase=s.adsMaximum=reduced(1.f,value(steadyAim,hazePerkValues::p33_adsSpread));
        if(live&&gun->GetFormID()==activeWeapon&&steadyActive)s.recovery=1+value(steadyStance,hazePerkValues::p15_recovery);
        break;}
    case WeaponClass::smg:
        if(live&&!ads&&hitRun.active(clock))s.maximum=reduced(s.maximum,value(74,hazePerkValues::p74_spread));
        if(live&&cqb.active(clock))s.maximum=reduced(s.maximum,value(77,hazePerkValues::p77_spread));
        break;
    case WeaponClass::dmr:
        s.adsBase=s.adsMaximum=reduced(1.f,value(133,hazePerkValues::p133_adsSpread));
        break;
    default:break;
    }
    if(live)s.cone=powers.previewShot(gun->GetFormID(),activeOwner,clock).spreadMultiplier;
    s.cone*=desperadoConeMultiplier(live,type(gun),rank(112),desperado.active(clock,gun->GetFormID()));
    return s;
}
inline void launched(RE::Projectile* projectile,RE::TESObjectWEAP* gun,int remaining,std::shared_ptr<ufg::ShotXP> shellXP={},unsigned pelletCount=0,bool aimed=false,float criticalDamage=-1){
    std::scoped_lock guard(mutex);if(!enabled()||!projectile||type(gun)==WeaponClass::none)return;
    ShotScope scope{true,true,true,true,true,false,type(gun)};
    auto power=powers.confirmedShot(gun->GetFormID(),activeOwner,clock);lastRecoil=power.recoilMultiplier;
    if(power.end){pendingEnd=power.end;endedAudio(power.end);}
    projectiles[projectile->GetFormID()]={gun->GetFormID(),type(gun),epoch,++launchSequence,firstRound.consumeOnLaunch(scope,gun->GetFormID()),remaining==0,power};
    projectiles[projectile->GetFormID()].aimed=aimed;
    if(type(gun)==WeaponClass::pistol&&rank(112)){
        // Desperado: the shot fired while active carries the effect and consumes it, hit or miss.
        if(desperado.consumeShot(gun->GetFormID(),clock))projectiles[projectile->GetFormID()].desperado=true;
    }
    // the held instance's critical component belongs to this shot.
    // A later equip/upgrade must not change a bullet already in flight. Siblings
    // copy this snapshot with the rest of the original shell's state.
    projectiles[projectile->GetFormID()].criticalDamage=std::isfinite(criticalDamage)&&criticalDamage>=0?criticalDamage:gun->criticalData.damage*gun->criticalData.prcntMult;
    projectiles[projectile->GetFormID()].source=projectile->GetHandle();
    projectiles[projectile->GetFormID()].shellXP=std::move(shellXP);
    if(pelletCount)projectiles[projectile->GetFormID()].shellHits=std::make_shared<shotgun::ShellHits>(pelletCount);
    extraLaunch(projectiles[projectile->GetFormID()]);
}
inline void siblingLaunched(RE::Projectile* projectile,RE::FormID parent){
    std::scoped_lock guard(mutex);if(!enabled()||!projectile)return;
    auto found=projectiles.find(parent);if(found==projectiles.end()||!found->second.shellXP)return;
    // One shell consumes first-round/power/cadence state once. Child pellets
    // share its snapshot and XP claim, rather than confirming another shot.
    projectiles[projectile->GetFormID()]=found->second;
    projectiles[projectile->GetFormID()].source=projectile->GetHandle();
}
inline void retired(RE::Projectile* projectile){std::scoped_lock guard(mutex);if(projectile)projectiles.erase(projectile->GetFormID());}
inline void retiredShell(RE::FormID projectile,const std::shared_ptr<ufg::ShotXP>& xp){
    std::scoped_lock guard(mutex);auto found=projectiles.find(projectile);
    if(found!=projectiles.end()&&found->second.shellXP==xp)projectiles.erase(found);
}
inline bool keyword(RE::Actor* actor,const char* id){return actor&&actor->HasKeywordString(id);}
// Race conditions use the CIF category; keyword rules only for unlisted races.
inline bool human(RE::Actor* actor){
    const auto c=raceCategory(actor);if(c!=RaceCategory::unknown)return humanoidTarget(c);
    return keyword(actor,"ActorTypeNPC")&&!keyword(actor,"ActorTypeUndead")&&!keyword(actor,"Vampire")&&!keyword(actor,"ActorTypeCreature")&&!keyword(actor,"ActorTypeGiant");
}
inline bool monster(RE::Actor* actor){
    const auto c=raceCategory(actor);if(c!=RaceCategory::unknown)return monsterTarget(c);
    return !keyword(actor,"ActorTypeNPC")&&!keyword(actor,"ActorTypeUndead")&&!keyword(actor,"Vampire");
}
inline bool undeadOrVampire(RE::Actor* actor){
    const auto c=raceCategory(actor);if(c!=RaceCategory::unknown)return restInPeaceTarget(c);
    return keyword(actor,"ActorTypeUndead")||keyword(actor,"Vampire");
}
inline bool animal(RE::Actor* actor){
    const auto c=raceCategory(actor);if(c!=RaceCategory::unknown)return animalTarget(c);
    return keyword(actor,"ActorTypeAnimal");
}
// Ragdoll knockdown shared by Boomstick and Dead Eye. Main thread only; honors
// the race's ragdoll restrictions, dragons and protected movement states.
inline void knockdown(RE::Actor* target){
    auto player=RE::PlayerCharacter::GetSingleton();if(!target||!player)return;
    auto race=target->GetRace();auto process=target->GetActorRuntimeData().currentProcess;
    if(race&&process&&target->Is3DLoaded()&&!target->IsInKillMove()&&!target->IsInRagdollState()&&
       !target->IsSwimming()&&!keyword(target,"ActorTypeDragon")&&
       !race->data.flags.any(RE::RACE_DATA::Flag::kNoKnockdowns,RE::RACE_DATA::Flag::kImmobile,RE::RACE_DATA::Flag::kNotPushable))
        process->KnockExplosion(target,player->GetPosition(),1.f);
}
inline bool bleedExcluded(RE::Actor* actor){
    if(!actor||actor->IsGhost()||keyword(actor,"ActorTypeGhost"))return true;
    const auto c=raceCategory(actor);if(c!=RaceCategory::unknown)return bleedImmune(c);
    return keyword(actor,"ActorTypeUndead")||keyword(actor,"ActorTypeDwarven")||keyword(actor,"Vampire");
}
}
#include "DirectDamage.h"
#include "SkillIntegration.h"
namespace hazeSkill {
inline void hit(RE::Actor* target,RE::HitData& data,RE::Projectile* projectile,bool silver,CriticalNoticeReceiptPtr criticalReceipt={}){
    std::scoped_lock guard(mutex);
    if(!enabled()||!target||!projectile||target->IsDead())return;
    auto found=projectiles.find(projectile->GetFormID());if(found==projectiles.end())return;
    auto shot=found->second;projectiles.erase(found); // at most one eligible hit
    data.skill=RE::ActorValue::kNone; // no later vanilla skill-use award for this hit
    auto player=RE::PlayerCharacter::GetSingleton();if(!player)return;
    const bool transient=shot.epoch==epoch;
    float bonus=value(3,hazePerkValues::p3_damage)+masteryGrowth(rank(3),level->value,growthPerLevel.load(std::memory_order_relaxed))+(rank(56)?.3f:0.f)+shot.power.damageBonus;
    float separate=0,criticalContribution=0;const bool engineCritical=data.flags.any(RE::HitData::Flag::kCritical);const auto id=target->GetFormID();
    // Resolve expensive actor values only in the branch that uses them.
    float cachedHealth=-1,cachedMaximum=-1,cachedDistance=-1;
    auto health=[&]{if(cachedHealth<0)cachedHealth=std::max(0.f,target->GetActorValue(RE::ActorValue::kHealth));return cachedHealth;};
    auto maximum=[&]{if(cachedMaximum<0)cachedMaximum=std::max(health(),target->GetActorValueMax(RE::ActorValue::kHealth));return cachedMaximum;};
    auto distance=[&]{if(cachedDistance<0)cachedDistance=player->GetPosition().GetSquaredDistance(target->GetPosition());return cachedDistance;};
    if(shot.cls==WeaponClass::assault&&rank(31)&&human(target)){bonus+=value(31,hazePerkValues::p31_humanDamage);}
    if(shot.cls==WeaponClass::pistol){
        if(shot.first&&rank(8)){bonus+=value(8,hazePerkValues::p8_firstRound);}
        if(silver&&rank(113)){bonus+=value(113,hazePerkValues::p113_silverDamage);}
        // Desperado: lost health share, no maximum-health cap.
        if(rank(112)&&shot.desperado)separate+=std::max(0.f,maximum()-health())*value(112,hazePerkValues::p112_lostHealth);
        if(transient&&rank(101)&&distance()<=(25*21.333333f)*(25*21.333333f)&&cqc.start(clock,8))notifyProc(101);
        if(transient&&cqc.active(clock))bonus+=value(101,hazePerkValues::p101_damage);
    }
    if(shot.cls==WeaponClass::smg&&transient){
        if(rank(77)&&distance()<=(25*21.333333f)*(25*21.333333f)&&cqb.start(clock,8))notifyProc(77);
        if(cqb.active(clock))bonus+=value(77,hazePerkValues::p77_damage);
    }
    if(shot.cls==WeaponClass::dmr&&transient){
        if(rank(136)||rank(142)){
        auto previous=dmrTargets.find(id);
        if(previous!=dmrTargets.end()){
            double age=clock-previous->second;
            if(age<=3&&rank(136)){bonus+=value(136,hazePerkValues::p136_damage);}
            if(age<=2&&rank(142)&&doubleTap.start(clock,5))notifyProc(142);
        }
        if(doubleTap.active(clock))bonus+=value(142,hazePerkValues::p142_damage);
        if(dmrTargets.size()>=128)std::erase_if(dmrTargets,[](auto& row){return clock-row.second>3;});
        if(dmrTargets.contains(id)||dmrTargets.size()<128)dmrTargets[id]=clock;
        }
        if(rank(10)){
        if(dmrTarget!=id||shot.sequence!=dmrLastSequence+1||clock-dmrStart>5)dmrCount=0;
        if(dmrCount==0)dmrStart=clock;
        dmrTarget=id;dmrLast=clock;dmrLastSequence=shot.sequence;
        if(++dmrCount==3){dmrCount=0;separate+=health()*value(10,hazePerkValues::p10_streakHealth);notifyProc(10);}
        }
        if(rank(139)){
        auto left=target->GetEquippedObject(true),right=target->GetEquippedObject(false);
        auto ranged=[](RE::TESForm* f){
            if(!f)return false;
            if(auto spell=f->As<RE::SpellItem>())return spell->GetSpellType()==RE::MagicSystem::SpellType::kSpell;
            auto w=f->As<RE::TESObjectWEAP>();return w&&(w->IsBow()||w->IsCrossbow());
        };
        if(!animal(target)&&(ranged(left)||ranged(right))){bonus+=value(139,hazePerkValues::p139_damage);}
        }
    }
    bool tenth=false;
    if(transient&&shot.cls==WeaponClass::smg){
        // Fire Net remains every ten hits; Photon has its own twenty-hit
        // counter. Both keep the one-second inter-hit gap and epoch resets.
        if(rank(84)){
            if(clock-tenLast>=1)tenCount=0;tenLast=clock;
            if(++tenCount==10){tenth=true;tenCount=0;}
        }
        if(rank(87)&&photonHits.hit(clock)){
            float photon=health()*value(87,hazePerkValues::p87_health);separate+=photon;
            player->RestoreActorValue(RE::ActorValue::kHealth,photon*.2f);
        }
    }
    bool customCritical=false; // Haze roll only; the engine flag is never set (snapshot)
    if(shot.cls==WeaponClass::sniper){
        if(rank(157)&&distance()>=(35*21.333333f)*(35*21.333333f))bonus+=value(157,hazePerkValues::p157_damage);
        if(rank(162)&&monster(target)){bonus+=value(162,hazePerkValues::p162_damage);}
        float chance=value(12,hazePerkValues::p12_criticalChance)+shot.power.criticalChancePoints*.01f;
        if(transient&&widow.active(clock)){
            // An equip event can precede the next player update. Check the
            // actual equipped class as well, so an in-flight bullet cannot
            // retain Widowmaker after switching to another weapon family.
            auto equipped=player->GetEquippedObject(false);
            if(equipped&&type(equipped->As<RE::TESObjectWEAP>())==WeaponClass::sniper){chance+=value(164,hazePerkValues::p164_criticalChance);bonus+=value(164,hazePerkValues::p164_damage);}
        }
        // Existing external critical result is preserved. Our chance is rolled
        // only when it has not already crit; no foreign perk is removed.
        bool critical=engineCritical;
        if(!critical&&randomUnit()<std::min(1.f,chance)){
            critical=true;
            // Our roll contributes the WEAP critical component exactly once.
            // Keep the engine flag unchanged: external crit calculations and
            // critical spells have already been evaluated on this HitData.
            if(data.weapon){auto damage=std::isfinite(shot.criticalDamage)&&shot.criticalDamage>=0?shot.criticalDamage:data.weapon->criticalData.damage*data.weapon->criticalData.prcntMult;separate+=damage;criticalContribution+=damage;}
        }
        if(critical&&shot.power.criticalMaxHealthFraction>0){auto damage=maximum()*shot.power.criticalMaxHealthFraction;separate+=damage;criticalContribution+=damage;}
        customCritical=critical&&!engineCritical;
    }
    hazeHit::recordCritical(data,customCritical);
    if(shot.cls==WeaponClass::shotgun&&transient)shotgunHit(target,shot,data,bonus,separate);
    extraHit(target,shot,tenth,bonus,separate);
    // Dead Eye's enhanced round knocks the target down (BodyEffects immunities).
    if(transient&&shot.power.enhanced&&shot.power.power==Power::deadEye){
        auto handle=target->GetHandle();auto generation=sessionGeneration;
        SKSE::GetTaskInterface()->AddTask([handle,generation]{
            std::scoped_lock guard(mutex);auto actor=handle.get();
            if(actor&&enabled()&&!actor->IsDead()&&generation==sessionGeneration)knockdown(actor.get());
        });
    }
    if(data.flags.any(RE::HitData::Flag::kSneakAttack)){
        if(const auto conditions=hazeHit::current(data);conditions&&conditions->terminal){
            const bool locationKnown=conditions->locationConfirmed();
            const bool head=locationKnown&&conditions->region==hazeLocation::Region::head;
            const auto effect=sneakEffectFor(shot,head);
            // CIF-first supplies a confirmed location. Haze-first can refine
            // Sicario once when the same open hit joins a CIF callback.
            const float pendingHead=effect.factor>0.f&&!locationKnown&&shot.cls==WeaponClass::pistol?
                sneakEffectFor(shot,true).factor:0.f;
            hazeHit::applySneak(data,effect,pendingHead);
        }
    }
    data.totalDamage*=1+bonus;
    trackDirectDamage(target,shot.cls,shot.weapon);
    // engine hit thread. Only the teammate flag bit and this HitData are read here; the award (CSF
    // AdvanceSkill) runs as a main-thread task. A shotgun shell still earns once (first damaging non-teammate pellet).
    if(std::isfinite(data.totalDamage)&&data.totalDamage>0&&!target->IsPlayerTeammate()&&(!shot.shellXP||shot.shellXP->claim())){
        auto generation=sessionGeneration;auto weapon=data.weapon;
        SKSE::GetTaskInterface()->AddTask([generation,weapon]{
            std::scoped_lock guard(mutex);
            if(generation==sessionGeneration)awardUseXP(RE::PlayerCharacter::GetSingleton(),weapon);
        });
    }
    if(separate>0){
        auto handle=target->GetHandle();auto generation=sessionGeneration;
        auto cls=shot.cls;auto weapon=shot.weapon;
        SKSE::GetTaskInterface()->AddTask([handle,separate,generation,cls,weapon,criticalReceipt,criticalContribution]{
            std::scoped_lock guard(mutex);auto actor=handle.get();
            if(actor&&enabled()&&!actor->IsDead()&&generation==sessionGeneration){
                DirectDamageScope scope;trackDirectDamage(actor.get(),cls,weapon);
                actor->DoDamage(separate,RE::PlayerCharacter::GetSingleton(),false);
                if(criticalCustomNotice(criticalContribution,true)&&claimCriticalNotice(criticalReceipt))notifyCritical();
            }
        });
    }
}
// (G21-F01): called by the CIF location callback for the SAME open hit. Only a callback joined to the
// terminal Haze hit (CIF inside originalHit) may consume the pending Sicario value; it rescales this HitData once.
inline void locationResolved(RE::HitData& data,bool head){
    if(!hazeHit::resolveSneakLocation(data,head))return;
    static std::atomic_uint logs{0};
    if(logs.fetch_add(1,std::memory_order_relaxed)<24)HAZE_DIAG_INFO("Sicario head sneak applied effective multiplier={:.2f}",data.bonusHealthDamageMult);
}
inline void save(SKSE::SerializationInterface* s){
    std::scoped_lock guard(mutex);if(!level)return;
    auto cooldowns=powers.remainingCooldowns(clock);
    auto cancel=powers.cancellationState();
    // (G21-F04): v3 adds the owner instance, so a load clears the original modified gun's magazine.
    if(s->OpenRecord(record,3)){
        s->WriteRecordData(cooldowns.data(),sizeof(cooldowns));
        auto empty=cancel.emptyMagazine?cancel.weapon:0u;
        auto instance=cancel.emptyMagazine?cancel.instance:0u;
        s->WriteRecordData(&empty,sizeof(empty));
        s->WriteRecordData(&instance,sizeof(instance));
    }
}
inline void load(SKSE::SerializationInterface* s,unsigned version,unsigned length){
    std::scoped_lock guard(mutex);std::array<double,4> cooldowns{};
    if((version==1&&length==sizeof(cooldowns))||(version==2&&length==sizeof(cooldowns)+4)||(version==3&&length==sizeof(cooldowns)+8)){
        if(s->ReadRecordData(cooldowns.data(),sizeof(cooldowns))!=sizeof(cooldowns))return;
        powers.restoreCooldowns(cooldowns,clock);
        if(version>=2){
            RE::FormID saved=0,resolved=0;std::uint32_t instance=0;
            const bool read=s->ReadRecordData(&saved,4)==4&&(version<3||s->ReadRecordData(&instance,4)==4);
            if(read&&saved&&s->ResolveFormID(saved,resolved)){pendingEnd={resolved,true};pendingEnd.instance=instance;}   // v2: instance 0 (legacy)
        }
    }
}
inline void reset(){
    std::scoped_lock guard(mutex);counterMarks.clear(); // never cast on actors of the previous session
    stopIntegration();menuRequested=false;menuAwaiting=false;++sessionGeneration;powers={};projectiles.clear();projectileCleanup.reset();rewarded.clear();endlessRolls.clear();clearTransient();desperado.clear();clock=cacheDue=stationarySince=0;observedLevel=-1;activeWeapon=0;activeOwner=0;pendingEnd={};requestedPower=0;centerNotices.clear();visualTail.clear();priorityNoticeUntil=0;procNotices={};previousCombat=false;lastRecoil=1;syncPowerTime();
}
}
#include "TimedEffects.h"
#include "EndlessDeath.h"
#include "ShotgunEffects.h"
