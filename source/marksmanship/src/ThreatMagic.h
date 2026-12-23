#pragma once
namespace hazeSkill {
inline bool(*originalMagicTarget)(RE::MagicTarget*,RE::MagicTarget::AddTargetData&)=nullptr;
inline bool threatenedSpell(RE::MagicTarget::AddTargetData& data){
    if(!enabled()||!data.caster||!data.magicItem||!data.effect||!data.effect->baseEffect)return false;
    // Ordinary spells and scrolls, never an enchantment/poison or our own
    // reversible debuffs. Only damaging health-effect archetypes qualify.
    if(!data.magicItem->As<RE::SpellItem>()&&!data.magicItem->As<RE::ScrollItem>())return false;
    if(auto spell=data.magicItem->As<RE::SpellItem>();spell&&spell->GetSpellType()!=RE::MagicSystem::SpellType::kSpell)return false;
    auto effect=data.effect->baseEffect;
    auto archetype=effect->GetArchetype();
    if(!effect->IsDetrimental()||effect->data.primaryAV!=RE::ActorValue::kHealth||
       (archetype!=RE::EffectArchetypes::ArchetypeID::kValueModifier&&
        archetype!=RE::EffectArchetypes::ArchetypeID::kDualValueModifier&&
        archetype!=RE::EffectArchetypes::ArchetypeID::kAbsorb))return false;
    std::scoped_lock guard(mutex);
    auto it=timedEffects.find(effectKey(data.caster->GetFormID(),Buff::threat));
    return it!=timedEffects.end()&&clock<it->second.expires;
}
inline bool addMagicTarget(RE::MagicTarget* target,RE::MagicTarget::AddTargetData& data){
    if(!threatenedSpell(data))return originalMagicTarget(target,data);
    // Restore the caller's data after this application; other area targets must
    // not multiply a second time. No shared spell/effect record is modified.
    const float original=data.magnitude;
    data.magnitude*=.9f;
    const bool result=originalMagicTarget(target,data);
    data.magnitude=original;
    return result;
}
inline void installThreatMagic(){
    if(!level||originalMagicTarget)return;
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_MagicTarget[0]};
    auto entry=reinterpret_cast<void**>(table.address())[1]; // CommonLib AddTarget
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return;
    status=MH_CreateHook(entry,reinterpret_cast<void*>(&addMagicTarget),reinterpret_cast<void**>(&originalMagicTarget));
    if(status!=MH_OK){
        // Creation failure owns no hook; preserve any existing registration.
        originalMagicTarget=nullptr;
        SKSE::log::warn("Marksmanship spell suppression hook creation: {}",static_cast<int>(status));
        return;
    }
    status=MH_EnableHook(entry);
    if(status!=MH_OK){
        MH_RemoveHook(entry); // Only the hook successfully created above.
        originalMagicTarget=nullptr;
    }
    SKSE::log::info("Marksmanship standard spell damage suppression hook: {}",static_cast<int>(status));
}
}
