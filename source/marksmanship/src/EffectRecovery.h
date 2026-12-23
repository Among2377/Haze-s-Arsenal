#pragma once
namespace hazeSkill {
// Called on the main game thread after changing readiness. Reuse existing
// cleanup functions; retain level, ratio, perk ownership and cooldowns.
inline void recoverEffects(bool ready){
    std::scoped_lock guard(mutex);
    if(ready){refreshRanks();cacheDue=0;return;}
    clearEffects();clearTransient();
    ++sessionGeneration;projectiles.clear();requestedPower=0;lastRecoil=1;
    if(auto end=powers.end())pendingEnd=end;
    // The controller ended above, including when the integration is unavailable.
    // Papyrus reset checks must not keep reading a saved active-power marker.
    if(powerGlobal)powerGlobal->value=0;
    refreshRanks();audio::clear();movement::clear();syncPowerTime();
    if(auto p=RE::PlayerCharacter::GetSingleton()){
        auto caster=p->GetHandle();
        for(auto spell:buffs)if(spell)p->DispelEffect(spell,caster);
        for(auto spell:zoomSpells)if(spell)p->DispelEffect(spell,caster);
    }
    updateArcheryGraph(nullptr);
    hazeSkillHUD::hide();
}
}
