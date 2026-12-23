#pragma once
// Included after TimedEffects. Actor mutations run on the main task queue;
// hit-time conditions and shell hit counts are captured before engine stagger.
namespace hazeSkill {
inline bool castingSpell(RE::Actor* actor){
    return hazeCastInterrupt::capture(actor).valid();
}
inline void applyDragonBurn(RE::Actor* target,float magnitude){
    auto player=RE::PlayerCharacter::GetSingleton();auto spell=buffs[static_cast<unsigned>(Buff::dragonBurn)];
    if(!target||!player||!spell||!std::isfinite(magnitude)||magnitude<=0)return;
    const auto key=effectKey(target->GetFormID(),Buff::dragonBurn);
    if(!timedEffects.contains(key)&&timedEffects.size()>=256)return;
    auto matching=[&](RE::ActiveEffect* e){return e&&e->spell==spell&&e->caster==player->GetHandle()&&
        !e->flags.any(RE::ActiveEffect::Flag::kInactive,RE::ActiveEffect::Flag::kDispelled);};
    // Extend only this spell from this caster. Do not recast per pellet, stack
    // damage, erase other fire spells or restart an active effect's tick clock.
    if(auto list=target->GetActiveEffectList())for(auto e:*list)if(matching(e)){
        e->duration=e->elapsedSeconds+5.f;
        timedEffects[key]={target->GetHandle(),Buff::dragonBurn,e->magnitude,clock+5,0};return;
    }
    if(auto caster=player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant)){
        caster->CastSpellImmediate(spell,true,target,1,false,magnitude,player);
        if(auto list=target->GetActiveEffectList())for(auto e:*list)if(matching(e)){
            // Keep engine fire/magic resistance, but never exceed this perk's
            // declared cap after an external caster magnitude adjustment.
            e->magnitude=std::min(e->magnitude,magnitude);e->duration=e->elapsedSeconds+5.f;
        }
        timedEffects[key]={target->GetHandle(),Buff::dragonBurn,magnitude,clock+5,0};
    }
}
inline void shotgunDodge(RE::TESObjectWEAP* gun,bool active){
    const bool start=active&&!wasQuickDodge;wasQuickDodge=active;
    if(!start||!enabled()||type(gun)!=WeaponClass::shotgun||!rank(shotgun::quickDraw)||
       !shotgun::claim(quickDue,clock,6))return;
    quickUntil=clock+2.5;
    if(quickRefill&&gun->GetFormID()==activeWeapon)quickRefill(gun->GetFormID(),static_cast<int>(rank(shotgun::quickDraw)),activeOwner);
    notifyProc(shotgun::quickDraw);
}
inline RE::EffectSetting* counterMarkEffect(){
    auto spell=buffs[static_cast<unsigned>(Buff::counterMark)];
    return spell&&!spell->effects.empty()&&spell->effects[0]?spell->effects[0]->baseEffect:nullptr;
}
inline bool counterCooling(RE::Actor* target){
    if(counterMarks.pending(target->GetFormID()))return true;
    auto effect=counterMarkEffect();auto magic=target->AsMagicTarget();
    return effect&&magic&&magic->HasMagicEffect(effect);
}
// Counter Blast cooldown marker. Every pellet of the proc shell keeps the perk's
// Mod Target Stagger x1.5 (the marker is absent). The marker is cast on the main
// thread when that shell has no live pellet left (finishedOnly), before the next
// player shotgun shell is launched, or on a weapon/epoch change. No frame delay.
inline void flushCounterMarks(bool finishedOnly){
    // Launch hooks are not assumed to run on the game thread. Leave the queue
    // intact there; normal update or non-tasklet shot authorization owns casts.
    auto main=RE::Main::GetSingleton();if(!main||main->threadID!=GetCurrentThreadId())return;
    std::scoped_lock guard(mutex);if(counterMarks.empty())return;
    auto player=RE::PlayerCharacter::GetSingleton();auto spell=buffs[static_cast<unsigned>(Buff::counterMark)];
    auto caster=player?player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant):nullptr;
    counterMarks.flushEntries(finishedOnly,[&](const auto& entry){
        // Handles from a previous session are never retained/restored. Only a
        // load-created entry may look up its already-resolved form ID here.
        auto target=entry.target.get();
        if(entry.restored){
            auto actor=RE::TESForm::LookupByID<RE::Actor>(entry.id);
            if(!actor)return false;
            target=actor->GetHandle().get();
        }
        if(!target||target->IsDead()||target.get()==player)return true;
        if(!player||!spell||!caster)return false;
        caster->CastSpellImmediate(spell,true,target.get(),1,false,0,player);
        return true;
    });
}
inline void shotgunHit(RE::Actor* target,const Shot& shot,RE::HitData& hit,float& bonus,float& separate){
    if(!shot.shellHits||!target||target->IsDead())return;
    auto player=RE::PlayerCharacter::GetSingleton();if(!player||target==player)return;
    auto row=shot.shellHits->hit(target->GetFormID());if(!row)return;
    const auto distance=player->GetPosition().GetSquaredDistance(target->GetPosition());
    if(rank(shotgun::pointBlank)&&shotgun::within(distance,15)){
        bonus+=value(shotgun::pointBlank,hazePerkValues::p181_damage);
        if(!row->point){row->point=true;notifyProc(shotgun::pointBlank);}
    }
    if(rank(shotgun::restInPeace)&&undeadOrVampire(target))
        bonus+=value(shotgun::restInPeace,hazePerkValues::p182_damage);
    const auto id=target->GetFormID();
    if(shotgunCooldowns.size()>=256)std::erase_if(shotgunCooldowns,[](const auto& x){return x.second.expired(clock);});
    auto existing=shotgunCooldowns.find(id);
    shotgun::Cooldown* cooldown=nullptr;
    if(existing!=shotgunCooldowns.end())cooldown=&existing->second;
    else if(shotgunCooldowns.size()<256)cooldown=&shotgunCooldowns.try_emplace(id).first->second;
    const float hp=std::max(0.f,target->GetActorValue(RE::ActorValue::kHealth));
    const float maximum=std::max(hp,target->GetActorValueMax(RE::ActorValue::kHealth));
    bool counter=false,knock=false,burn=false;
    // Counter Blast cooldown is the target's 20 s marker (one clock for damage and
    // stagger, saved with the actor). A target procced by a shell whose marker is
    // still pending is also cooling down.
    if(!row->counter&&rank(shotgun::counterBlast)&&shotgun::within(distance,15)&&!counterCooling(target)&&
       counterMarks.add(target->GetHandle(),id,shot.shellHits)){
        row->counter=counter=true;separate+=hp*value(shotgun::counterBlast,hazePerkValues::p185_health);notifyProc(shotgun::counterBlast);
    }
    if(cooldown&&!row->witch&&rank(shotgun::witchHunter)&&shotgun::within(distance,30)&&hazeHit::current(hit)){
        const auto cast=hazeCastInterrupt::capture(target);
        if(cast.valid()&&shotgun::claim(cooldown->witch,clock,10)){
            row->witch=true;
            // Keep the existing shell/target and serialized ten-second gate.
            // C04 consumes this same-call receipt after the engine hit; it does
            // not repeat the perk roll, the range check, or a second cooldown.
            hazeHit::recordCastIntent(hit,{cast,shot.weapon,activeOwner,sessionGeneration,epoch,shotgun::witchHunter});
        }
    }
    if(cooldown&&!row->boom&&rank(shotgun::boomstick)&&shotgun::within(distance,20)&&shot.shellHits->reached(*row)&&
       shotgun::claim(cooldown->boom,clock,25)){
        row->boom=knock=true;separate+=maximum*value(shotgun::boomstick,hazePerkValues::p189_health);notifyProc(shotgun::boomstick);
    }
    float burnDamage=0;
    if(!row->burn&&rank(shotgun::dragonBreath)&&shotgun::within(distance,30)){
        row->burn=burn=true;burnDamage=shotgun::burnMagnitude(maximum,level?level->value:0,rank(shotgun::dragonBreath));
    }
    if(!knock&&!burn)return;
    const auto handle=target->GetHandle();const auto generation=sessionGeneration,shotEpoch=epoch;
    SKSE::GetTaskInterface()->AddTask([handle,generation,shotEpoch,knock,burn,burnDamage]{
        std::scoped_lock guard(mutex);auto target=handle.get();auto player=RE::PlayerCharacter::GetSingleton();
        if(!target||!player||target->IsDead()||!enabled()||generation!=sessionGeneration||shotEpoch!=epoch)return;
        // The percentage damage above is independent of ragdoll.
        if(knock&&rank(shotgun::boomstick))knockdown(target.get());
        if(burn&&rank(shotgun::dragonBreath))applyDragonBurn(target.get(),burnDamage);
    });
}
inline constexpr unsigned shotgunRecord=0x48534750; // HSGP, additive to existing cosave records
inline void saveShotgunCooldowns(SKSE::SerializationInterface* s){
    std::scoped_lock guard(mutex);if(!moduleInstalled()||!s->OpenRecord(shotgunRecord,2))return;
    double quick=std::clamp(quickDue-clock,0.0,6.0);s->WriteRecordData(&quick,8);
    std::vector<std::pair<RE::FormID,shotgun::Cooldown>> remaining;
    for(auto& x:shotgunCooldowns)if(!x.second.expired(clock))remaining.push_back(x);
    std::uint32_t n=static_cast<unsigned>(remaining.size());s->WriteRecordData(&n,4);
    for(auto& [id,c]:remaining){
        std::array<double,3> v{std::clamp(c.counter-clock,0.0,20.0),std::clamp(c.witch-clock,0.0,10.0),std::clamp(c.boom-clock,0.0,25.0)};
        s->WriteRecordData(&id,4);s->WriteRecordData(v.data(),24);
    }
    // No engine mutation from a serialization callback. A still-pending shell
    // starts its existing 20 s marker on the next eligible update after load.
    const auto ids=counterMarks.pendingIds();n=static_cast<unsigned>(ids.size());
    s->WriteRecordData(&n,4);if(n)s->WriteRecordData(ids.data(),n*4);
}
inline void loadShotgunCooldowns(SKSE::SerializationInterface* s,unsigned version,unsigned length){
    if((version!=1&&version!=2)||length<(version==1?12u:16u)||length>16+256*28+64*4)return;
    double quick=0;unsigned n=0;
    if(s->ReadRecordData(&quick,8)!=8||s->ReadRecordData(&n,4)!=4||n>256)return;
    if(version==1&&!shotgun::cooldownRecordLength(version,length,n))return;
    if(version==2&&length<16+n*28)return;
    std::unordered_map<RE::FormID,shotgun::Cooldown> loaded;
    for(unsigned i=0;i<n;++i){
        RE::FormID id=0,resolved=0;std::array<double,3> v{};
        if(s->ReadRecordData(&id,4)!=4||s->ReadRecordData(v.data(),24)!=24)return;
        if(!id||!s->ResolveFormID(id,resolved)||!std::all_of(v.begin(),v.end(),[](double t){return std::isfinite(t)&&t>=0;}))continue;
        loaded[resolved]={clock+std::min(v[0],20.0),clock+std::min(v[1],10.0),clock+std::min(v[2],25.0)};
    }
    std::vector<RE::FormID> pending;
    if(version==2){
        unsigned count=0;
        if(s->ReadRecordData(&count,4)!=4||!shotgun::cooldownRecordLength(version,length,n,count))return;
        for(unsigned i=0;i<count;++i){
            RE::FormID saved=0,resolved=0;
            if(s->ReadRecordData(&saved,4)!=4)return;
            if(saved&&s->ResolveFormID(saved,resolved)&&resolved)pending.push_back(resolved);
        }
    }
    quickDue=clock+(std::isfinite(quick)?std::clamp(quick,0.0,6.0):0);
    shotgunCooldowns=std::move(loaded);
    counterMarks.clear();for(auto id:pending)counterMarks.restore(id);
}
}
