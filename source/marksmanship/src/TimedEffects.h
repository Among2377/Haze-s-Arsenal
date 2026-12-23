#pragma once
#include "../../native/src/DiagLog.h"   // hazeTestDiag (buttstroke lines)
#include "BleedPolicy.h"
#include "ActorScan.h"
// Bounded active-effect work; no polling of the entire world per projectile.
namespace hazeSkill {
enum class Buff:unsigned {slow,fireNet,bashArmor,threat,hitRun,runGun,emergency,reloadSpeed,ghostSpeed,sneak,health,magicka,stamina,overwatch,quickArmor,dragonBurn,counterMark,total};
inline std::array<RE::SpellItem*,static_cast<unsigned>(Buff::total)> buffs{};
struct TimedEffect {RE::ActorHandle actor;Buff kind;float magnitude;double expires,refresh;};
inline std::unordered_map<std::uint64_t,TimedEffect> timedEffects;
inline std::uint64_t effectKey(RE::FormID id,Buff kind){return (static_cast<std::uint64_t>(id)<<8)|static_cast<unsigned>(kind);}
inline void dispel(const TimedEffect& effect){
    auto actor=effect.actor.get();auto player=RE::PlayerCharacter::GetSingleton();
    if(actor&&player){auto caster=player->GetHandle();if(auto spell=buffs[static_cast<unsigned>(effect.kind)])actor->DispelEffect(spell,caster);}
}
inline void removeBuff(RE::Actor* actor,Buff kind){
    if(!actor)return;auto it=timedEffects.find(effectKey(actor->GetFormID(),kind));
    if(it!=timedEffects.end()){dispel(it->second);timedEffects.erase(it);}
}
inline bool applyBuff(RE::Actor* target,Buff kind,float magnitude,double duration,bool replace=true){
    if(!target||duration<=0||!std::isfinite(magnitude)||magnitude<=0)return false;
    auto spell=buffs[static_cast<unsigned>(kind)];auto player=RE::PlayerCharacter::GetSingleton();
    if(!spell||!player)return false;
    auto key=effectKey(target->GetFormID(),kind);auto old=timedEffects.find(key);
    if(old!=timedEffects.end()){
        if(!replace&&old->second.expires>clock)return false;
        if(std::abs(old->second.magnitude-magnitude)<.01f&&clock<old->second.refresh){old->second.expires=clock+duration;return true;}
        dispel(old->second);
    }else if(timedEffects.size()>=256)return false;
    auto caster=player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
    if(caster){caster->CastSpellImmediate(spell,true,target,1,false,magnitude,player);timedEffects[key]={target->GetHandle(),kind,magnitude,clock+duration,clock+40};return true;}
    return false;
}
inline float unmodified(RE::Actor* actor,RE::ActorValue av,Buff kind){
    auto it=timedEffects.find(effectKey(actor->GetFormID(),kind));
    const bool negative=static_cast<unsigned>(kind)<=static_cast<unsigned>(Buff::threat);
    return std::max(0.f,actor->GetActorValue(av)-(it==timedEffects.end()?0:it->second.magnitude*(negative?-1.f:1.f)));
}
struct Bleed {RE::ActorHandle actor;float damage;double next;unsigned ticks;};
inline std::unordered_map<RE::FormID,Bleed> bleeding;
inline RE::TESNPC* bleedDebugBase=nullptr;
inline unsigned bleedLogs=0;
inline FullMagazineBurst burst;
inline std::unordered_map<RE::FormID,RefreshingStacks> fireNetStacks;
inline double effectDue=0,actorsDue=0,dodgeExpires=0,covertExpires=0,covertDue=0,reloadStarted=0,threatDue=0;
inline unsigned effectEpoch=0,effectSession=0,threatCount=0;
inline bool wasReloading=false,wasDodging=false,mouseWasDown=false,hasFollower=false;
inline unsigned hostileCount=0;
inline std::vector<RE::ActorHandle> followers,nearHostiles;
inline std::function<void(RE::FormID,int,std::uint32_t)> refillLoaded;
inline constexpr unsigned effectsRecord=0x48454658;
inline std::vector<std::pair<RE::FormID,unsigned>> cleanupAfterLoad;
inline double cleanupDue=0;
inline std::chrono::steady_clock::time_point cleanupDeadline{};
inline void saveEffects(SKSE::SerializationInterface* s){
    std::scoped_lock guard(mutex);
    if(!level||!s->OpenRecord(effectsRecord,1))return;
    std::array<double,3> cooldown{std::max(0.0,casketDue-clock),std::max(0.0,threatDue-clock),std::max(0.0,covertDue-clock)};
    s->WriteRecordData(cooldown.data(),sizeof(cooldown));
    std::uint32_t n=static_cast<unsigned>(rewarded.size());s->WriteRecordData(&n,4);
    for(auto id:rewarded)s->WriteRecordData(&id,4);
    auto pending=cleanupAfterLoad;
    for(auto& [key,e]:timedEffects)if(auto a=e.actor.get())pending.emplace_back(a->GetFormID(),static_cast<unsigned>(e.kind));
    n=static_cast<unsigned>(pending.size());s->WriteRecordData(&n,4);
    for(auto [id,kind]:pending){s->WriteRecordData(&id,4);s->WriteRecordData(&kind,4);}
}
inline void resetEffects(){
    std::scoped_lock guard(mutex);
    timedEffects.clear();bleeding.clear();fireNetStacks.clear();cleanupAfterLoad.clear();shotgunCooldowns.clear();quickDue=quickUntil=0;wasQuickDodge=false;effectDue=actorsDue=cleanupDue=0;
    cleanupDeadline={};
    casketDue=threatDue=covertDue=0;hitRun.clear();runGunStacks.clear();burst.cancel();hasFollower=false;
    dodgeExpires=covertExpires=reloadStarted=0;threatCount=hostileCount=0;
    wasReloading=wasDodging=mouseWasDown=false;followers.clear();nearHostiles.clear();
    effectEpoch=epoch;effectSession=sessionGeneration;
}
inline void loadEffects(SKSE::SerializationInterface* s,unsigned version,unsigned length){
    if(version!=1||length<32)return;
    std::array<double,3> cooldown{};if(s->ReadRecordData(cooldown.data(),24)!=24)return;
    for(auto& t:cooldown)if(!std::isfinite(t))t=0;
    casketDue=clock+std::clamp(cooldown[0],0.0,6.0);threatDue=clock+std::clamp(cooldown[1],0.0,40.0);covertDue=clock+std::clamp(cooldown[2],0.0,10.0);
    unsigned n=0;if(s->ReadRecordData(&n,4)!=4||n>(length-32)/4)return;
    unsigned consumed=28+n*4;
    for(unsigned i=0;i<n;++i){RE::FormID id=0,resolved=0;if(s->ReadRecordData(&id,4)!=4)return;if(s->ResolveFormID(id,resolved))rewarded.insert(resolved);}
    if(s->ReadRecordData(&n,4)!=4||n>(length-consumed-4)/8)return;
    for(unsigned i=0;i<n;++i){RE::FormID id=0,resolved=0;unsigned kind=0;if(s->ReadRecordData(&id,4)!=4||s->ReadRecordData(&kind,4)!=4)return;if(kind<buffs.size()&&s->ResolveFormID(id,resolved))cleanupAfterLoad.emplace_back(resolved,kind);}
}
inline void clearEffects(){
    for(auto& [id,e]:timedEffects)dispel(e);timedEffects.clear();bleeding.clear();fireNetStacks.clear();hitRun.clear();runGunStacks.clear();burst.cancel();
    dodgeExpires=covertExpires=quickUntil=0;wasQuickDodge=false;threatCount=0;wasReloading=wasDodging=mouseWasDown=false;
    actorsDue=0;hasFollower=false;hostileCount=0;followers.clear();nearHostiles.clear();
}
inline void initEffects(){
    auto d=RE::TESDataHandler::GetSingleton();
    for(unsigned i=0;i<buffs.size();++i)buffs[i]=d->LookupForm<RE::SpellItem>(0x880+i,plugin);
    bleedDebugBase=d->LookupForm<RE::TESNPC>(0x820,"Haze_Arsenal.esp");
}
inline ActorQuery lastActorQuery;
inline void refreshActors(RE::PlayerCharacter* player,ActorQuery query){
    followers.clear();nearHostiles.clear();hostileCount=0;hasFollower=false;
    auto list=RE::ProcessLists::GetSingleton();if(!list)return;
    auto work=scanHighActors(player,list->highActorHandles,query,hasFollower,hostileCount,followers,nearHostiles);
    ++hazePerf::actorScans;hazePerf::actorVisits+=work.visited;
    hazePerf::actorHostility+=work.hostility;hazePerf::actorDistance+=work.distance;
    // Teammates outside high processing can still be followers. Only inspect
    // these lists when existence is unresolved; distance buffs remain local.
    if(query.remoteFollowers&&!hasFollower&&player->GetPlayerRuntimeData().teammateCount>0){
        for(auto* handles:{&list->middleHighActorHandles,&list->middleLowActorHandles,&list->lowActorHandles}){
            for(auto h:*handles){auto a=h.get();if(a&&!a->IsDead()&&a->IsPlayerTeammate()&&!a->IsCommandedActor()){hasFollower=true;break;}}
            if(hasFollower)break;
        }
    }
}
inline void effectTick(RE::TESObjectWEAP* gun,bool reloading,bool cycling,bool dodging,bool mouseDown,int loaded,int capacity){
    std::scoped_lock guard(mutex);
    if(effectSession!=sessionGeneration){timedEffects.clear();bleeding.clear();effectDue=actorsDue=0;effectSession=sessionGeneration;effectEpoch=epoch;}
    if(effectEpoch!=epoch){clearEffects();effectEpoch=epoch;}
    auto player=RE::PlayerCharacter::GetSingleton();if(!player)return;
    // Retry only saved owned references, including while the skill is suspended.
    if(!cleanupAfterLoad.empty()&&std::chrono::steady_clock::now()>=cleanupDeadline){
        cleanupDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(1);
        std::erase_if(cleanupAfterLoad,[player](auto row){auto actor=RE::TESForm::LookupByID<RE::Actor>(row.first);if(!actor||!actor->GetActorRuntimeData().currentProcess)return false;auto caster=player->GetHandle();if(auto spell=buffs[row.second])actor->DispelEffect(spell,caster);return true;});
    }
    if(!enabled())return;
    auto cls=type(gun);
    shotgunDodge(gun,dodging||(player->IsSneaking()&&player->IsSprinting()));
    if(reloading&&!wasReloading)reloadStarted=clock;
    if(dodging&&!wasDodging){
        burst.cancel();
        if(cls==WeaponClass::smg&&rank(91)){dodgeExpires=refreshedDodgeExpiry(clock);notifyProc(91);}
        if(cls==WeaponClass::pistol&&rank(106)&&clock>=covertDue){covertExpires=clock+5;covertDue=clock+10;notifyProc(106);}
    }
    if(cls==WeaponClass::smg&&rank(86)&&mouseDown&&!mouseWasDown){ShotScope scope{true,true,true,true,false,false,cls};burst.beginPress(scope,gun?gun->GetFormID():0,loaded,capacity);}
    if(!mouseDown||reloading)burst.cancel();mouseWasDown=mouseDown;wasReloading=reloading;wasDodging=dodging;
    if(clock<effectDue)return;effectDue=clock+.05;
    std::erase_if(fireNetStacks,[](auto& row){return row.second.count(clock)==0;});
    for(auto it=timedEffects.begin();it!=timedEffects.end();){
        if(clock>=it->second.expires||!it->second.actor.get()){dispel(it->second);it=timedEffects.erase(it);}else ++it;
    }
    for(auto it=bleeding.begin();it!=bleeding.end();){
        auto actor=it->second.actor.get();
        if(!actor||actor->IsDead()){it=bleeding.erase(it);continue;}
        if(clock>=it->second.next){
            const bool debug=bleedDebugBase&&actor->GetActorBase()==bleedDebugBase&&hazePerf::sample(hazePerf::bleedEvents);
            const float before=debug?actor->GetActorValue(RE::ActorValue::kHealth):0;
            actor->DoDamage(it->second.damage,player,false);it->second.next+=1;
            if(debug)HAZE_DIAG_INFO("Blue Snake tick target={:08X} requested={:.3f} before={:.3f} after={:.3f} remaining={}",actor->GetFormID(),it->second.damage,before,actor->GetActorValue(RE::ActorValue::kHealth),it->second.ticks-1);
            if(--it->second.ticks==0){it=bleeding.erase(it);continue;}
        }
        ++it;
    }
    if(cls==WeaponClass::none)return;
    const bool needRemote=(cls==WeaponClass::assault&&rank(47))||(cls==WeaponClass::sniper&&rank(155));
    const ActorQuery query{needRemote,cls==WeaponClass::dmr&&rank(144),cls==WeaponClass::pistol&&rank(111),false};
    if(query.any()&&(clock>=actorsDue||query!=lastActorQuery)){
        refreshActors(player,query);lastActorQuery=query;actorsDue=clock+.5;
    }
    auto speed=[&](Buff kind,float magnitude,double duration,unsigned notice=0){
        if(magnitude>0){const bool fresh=!timedEffects.contains(effectKey(player->GetFormID(),kind));
            if(applyBuff(player,kind,magnitude,duration)&&fresh&&notice)notifyProc(notice);
        }else removeBuff(player,kind);
    };
    // Weapon/epoch changes already clear every owned buff above. Only the
    // currently equipped branch needs continuous refresh/removal checks.
    switch(cls){
    case WeaponClass::assault:{
        const float comrades=hasFollower?value(47,hazePerkValues::p47_attributes):0;
        for(auto [kind,av]:{std::pair{Buff::health,RE::ActorValue::kHealth},std::pair{Buff::magicka,RE::ActorValue::kMagicka},std::pair{Buff::stamina,RE::ActorValue::kStamina}})
            speed(kind,comrades>0?comrades*player->GetBaseActorValue(av):0,.15);
        break;
    }
    case WeaponClass::smg:
        speed(Buff::hitRun,hitRun.active(clock)?value(74,hazePerkValues::p74_speed):0,.15);
        speed(Buff::runGun,runGunStacks.count(clock)*value(86,hazePerkValues::p86_speed),.15);
        speed(Buff::emergency,rank(91)&&clock<dodgeExpires?unmodified(player,RE::ActorValue::kDamageResist,Buff::emergency)*value(91,hazePerkValues::p91_armor):0,.15);
        break;
    case WeaponClass::pistol:
        speed(Buff::sneak,value(108,hazePerkValues::p108_stealth),.15);
        speed(Buff::reloadSpeed,rank(103)>=2&&reloading&&clock-reloadStarted<1?20:0,.15,103);
        break;
    case WeaponClass::sniper:
        speed(Buff::ghostSpeed,rank(153)&&player->IsSneaking()?value(153,hazePerkValues::p153_speed):0,.15);
        speed(Buff::sneak,!hasFollower?value(155,hazePerkValues::p155_stealth):0,.15);
        break;
    case WeaponClass::shotgun:
        speed(Buff::quickArmor,rank(shotgun::quickDraw)&&clock<quickUntil?unmodified(player,RE::ActorValue::kDamageResist,Buff::quickArmor)*value(shotgun::quickDraw,hazePerkValues::p184_armor):0,.15);
        break;
    case WeaponClass::dmr:
        if(rank(144))for(auto h:followers)if(auto actor=h.get())applyBuff(actor.get(),Buff::overwatch,unmodified(actor.get(),RE::ActorValue::kDamageResist,Buff::overwatch)*value(144,hazePerkValues::p144_armor),.6);
        break;
    default:break;
    }
}
// Query the actual owner state, not a second duration timer. Called by the
// existing 20 Hz HUD path only for registered notices, with the runtime lock.
inline NoticeState persistentNoticeState(unsigned id){
    if(id>=172&&id<=174)return {powers.active(clock)&&static_cast<unsigned>(powers.kind())==id-171};
    if(id==bipodNotice)return {bipodActive.load(std::memory_order_relaxed)};   // not a perk (no rank)
    if(!rank(id))return {};
    switch(id){
    case 74:return {hitRun.active(clock)};
    case 15:return {steadyActive};
    case 112:return {desperado.active(clock)};
    case 142:return {doubleTap.active(clock)};
    case 86:{auto n=runGunStacks.count(clock);return {n>0,n,2};}
    case 77:return {cqb.active(clock)};
    case 101:return {cqc.active(clock)};
    case 91:return {clock<dodgeExpires};
    case 106:return {clock<covertExpires}; // consumed at launch, even on a miss
    case 164:return {widow.active(clock)};
    case shotgun::quickDraw:return {clock<quickUntil};
    case 103:return {rank(103)>=2&&wasReloading&&clock-reloadStarted<1};
    case 110:
        for(auto& [key,e]:timedEffects)if(e.kind==Buff::threat&&clock<e.expires){auto actor=e.actor.get();if(actor&&!actor->IsDead())return {true};}
        return {};
    default:return {};
    }
}
inline void extraLaunch(Shot& shot){
    // Consume on the first confirmed projectile, including a miss. The target
    // and its maximum health need not exist until that projectile hits.
    if(shot.cls==WeaponClass::pistol&&rank(106)&&clock<covertExpires){shot.covertFraction=value(106,hazePerkValues::p106_health);covertExpires=0;}
    ShotScope scope{true,true,true,true,true,false,shot.cls};
    if(shot.cls==WeaponClass::smg&&rank(86)&&burst.onLaunch(scope,shot.weapon)&&runGunStacks.add(clock,8))notifyProc(86);
    if(shot.cls==WeaponClass::pistol&&rank(110)&&clock>=threatDue&&++threatCount>=5){
        threatCount=0;threatDue=clock+40;auto player=RE::PlayerCharacter::GetSingleton();
        if(player){refreshActors(player,{false,false,rank(111)>0,true});for(auto h:nearHostiles)if(auto actor=h.get()){
            applyBuff(actor.get(),Buff::threat,std::max(0.f,actor->GetActorValue(RE::ActorValue::kAttackDamageMult))*.1f,7);
            const auto cast=hazeCastInterrupt::capture(actor.get());hazeCastInterrupt::request(actor.get(),cast);
        }}
        notifyProc(110);
    }
}
inline void extraHit(RE::Actor* target,const Shot& shot,bool tenth,float& bonus,float& separate){
    auto player=RE::PlayerCharacter::GetSingleton();if(!player)return;
    if(shot.power.slowFraction>0)applyBuff(target,Buff::slow,shot.power.slowFraction*100,shot.power.slowSeconds);
    if(shot.epoch!=epoch)return;
    if(shot.cls==WeaponClass::smg){
        if(rank(74)&&hitRun.restart(clock,value(74,hazePerkValues::p74_seconds)))notifyProc(74);
        if(tenth){
            if(rank(84)&&(fireNetStacks.contains(target->GetFormID())||fireNetStacks.size()<256)){
                auto& stacks=fireNetStacks[target->GetFormID()];stacks.add(clock,6,6);
                applyBuff(target,Buff::fireNet,value(84,hazePerkValues::p84_armor)*stacks.count(clock),6);
            }
        }
    }
    // Blue Snake belongs to the AR branch, independently of SMG hit counters.
    if(shot.cls==WeaponClass::assault&&rank(38)&&bleeding.size()<128){
        const bool excluded=bleedExcluded(target);
        const auto damage=blueSnakeTick(shot.cls,rank(38),target->GetActorValueMax(RE::ActorValue::kHealth),excluded,bleeding.contains(target->GetFormID()));
        if(damage>0){
            bleeding.emplace(target->GetFormID(),Bleed{target->GetHandle(),damage,clock+1,8});
            
            if(++bleedLogs<=8||hazePerf::verbose)
                HAZE_DIAG_INFO("Blue Snake started target={:08X} weapon={:08X} rank={} perSecond={:.3f} seconds=8",target->GetFormID(),shot.weapon,rank(38),damage);
        }
    }
    if(shot.cls==WeaponClass::pistol){
        if(rank(111)&&hostileCount==1){bonus+=value(111,hazePerkValues::p111_damage);notifyProc(111);}
        if(shot.covertFraction>0)separate+=target->GetActorValueMax(RE::ActorValue::kHealth)*shot.covertFraction;
    }
}
inline void bash(RE::Actor* target,RE::HitData& hit){
    std::scoped_lock guard(mutex);
    auto player=RE::PlayerCharacter::GetSingleton();
    if(!target||!player||hit.aggressor.get().get()!=player||!hit.flags.any(RE::HitData::Flag::kBash))return;
    // the game log had bash hits here and no buttstroke
    // line - the HitData weapon was empty or not a Haze form. The bashing weapon is then the Haze gun in the right hand.
    RE::TESObjectWEAP* weapon=hit.weapon&&formType(hit.weapon)!=WeaponClass::none?hit.weapon:nullptr;
    const bool fromHand=!weapon;
    if(!weapon)if(auto o=player->GetEquippedObject(false))if(auto w=o->As<RE::TESObjectWEAP>();w&&formType(w)!=WeaponClass::none)weapon=w;
    if(!weapon){if(hazeDiagOn())SKSE::log::info("Haze buttstroke: skipped - no Haze gun (hit weapon {:08X})",hit.weapon?hit.weapon->GetFormID():0u);return;}
    {static unsigned handLogs=0;if(fromHand&&handLogs<3){++handLogs;HAZE_DIAG_INFO("Haze buttstroke: the bash hit carried {} - the equipped gun {:08X} is used",hit.weapon?"another weapon":"no weapon",weapon->GetFormID());}}
    if(!enabled()||type(weapon)==WeaponClass::none||!rank(73)){
        if(hazeDiagOn())SKSE::log::info("Haze buttstroke: not applied weapon={:08X} enabled={} class={} rank={}",   // diagnostic (test builds)
            weapon->GetFormID(),enabled(),static_cast<unsigned>(type(weapon)),rank(73));
        return;
    }
    // the larger of the engine bash and the max-health share
    // capped at the Marksmanship level. The engine total stays when larger.
    const float engine=hit.totalDamage,maximum=target->GetActorValueMax(RE::ActorValue::kHealth),cap=level?level->value:0;
    hit.totalDamage=buttstrokeDamage(engine,maximum,cap,rank(73));
    if(hazeDiagOn())SKSE::log::info("Haze buttstroke: target={:08X} rank={} engine={:.1f} maxHealth={:.1f} health={:.1f} levelCap={:.0f} -> damage={:.1f}{}",
        target->GetFormID(),rank(73),engine,maximum,target->GetActorValue(RE::ActorValue::kHealth),cap,hit.totalDamage,hit.totalDamage>engine?" (max-health share)":" (engine kept)");
    // Keep the engine's evaluated stagger/immunity result; never force an
    // animation event or introduce stagger where the engine set it to zero.
    if(randomUnit()>=value(73,hazePerkValues::p73_staggerChance))hit.stagger=0;
    if(rank(73)>=3)applyBuff(target,Buff::bashArmor,unmodified(target,RE::ActorValue::kDamageResist,Buff::bashArmor)*.1f,5);
}
inline SneakPerkEffect sneakEffectFor(const Shot& shot,bool head){
    return sneakPerkEffect(shot.cls,head,hasFollower,rank);
}
inline void kill(RE::Actor* actor,WeaponClass cls,RE::FormID weapon){
    std::scoped_lock guard(mutex);
    if(!enabled()||!actor)return;
    if(cls==WeaponClass::sniper){
        const auto r=rank(159);const auto count=bloodMoneyGold(level->value,r);
        auto gold=RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        const bool duplicate=rewarded.contains(actor->GetFormID());
        if(r&&!duplicate&&gold&&count>0){
            auto goldCount=[&]{auto items=actor->GetInventoryCounts([gold](RE::TESBoundObject& item){return &item==gold;});auto found=items.find(gold);return found==items.end()?0:found->second;};
            const auto before=goldCount();actor->AddObjectToContainer(gold,nullptr,count,nullptr);const auto after=goldCount();
            // Do not mark a zero/failed grant as rewarded forever. Partial
            // additions are marked, so a later resurrection cannot duplicate it.
            if(after>before){rewarded.insert(actor->GetFormID());}
            HAZE_DIAG_INFO("Blood Money corpse={:08X} weapon={:08X} rank={} skill={} requested={} before={} after={} added={}",actor->GetFormID(),weapon,r,level->value,count,before,after,after-before);
        }else HAZE_DIAG_INFO("Blood Money skipped corpse={:08X} rank={} skill={} duplicate={} goldForm={} amount={}",actor->GetFormID(),r,level->value,duplicate,gold!=nullptr,count);
    }
}
}
