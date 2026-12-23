#pragma once
// Only Haze's own zoom entries/abilities are gated. Perks and ranks are neither
// removed nor serialized differently. Haze ADS in both views owns its FOV/time
// lease; ADS-disabled gameplay retains the old engine route.
namespace hazeADS::perks {
inline RE::TESGlobal* legacyGate=nullptr;
inline bool ready=false;
inline void condition(RE::TESCondition& target){
    auto item=new RE::TESConditionItem();
    item->data.comparisonValue.f=1;
    item->data.functionData.function=RE::FUNCTION_DATA::FunctionID::kGetGlobalValue;
    item->data.functionData.params[0]=legacyGate;
    item->data.flags.isOR=false;
    item->data.flags.opCode=RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
    item->data.object=RE::CONDITIONITEMOBJECT::kSelf;
    item->next=target.head;target.head=item;
}
inline void init(){
    if(ready||!hazeSkill::gate)return;
    auto factory=RE::IFormFactory::GetConcreteFormFactoryByType<RE::TESGlobal>();
    if(!factory)return;
    legacyGate=factory->Create();if(!legacyGate)return;
    legacyGate->value=1;
    unsigned count=0;
    for(auto family:{147u,151u})for(auto perk:hazeSkill::forms[family])if(perk)
        for(auto entry:perk->perkEntries)if(entry&&entry->GetType()==RE::PERK_ENTRY_TYPE::kEntryPoint){
            auto e=static_cast<RE::BGSEntryPointPerkEntry*>(entry);
            if(static_cast<unsigned>(e->entryData.entryPoint.get())!=20)continue;
            if(e->conditions.empty())e->conditions.resize(e->entryData.numArgs);
            if(!e->conditions.empty()){condition(e->conditions[0]);++count;}
        }
    for(auto spell:hazeSkill::zoomSpells)if(spell)for(auto effect:spell->effects)if(effect)condition(effect->conditions);
    ready=count==5;
    SKSE::log::info("ADS Haze zoom perk gate ready={} entries={}; no ESP/save edits",ready,count);
}
inline float zoomBonus(unsigned caliber){
    if(!ready||!hazeSkill::enabled())return 0;
    return zoomPerkBonus(caliber,hazeSkill::rank(caliber==3?147:151));
}
inline void sync(bool context,bool aiming,unsigned caliber){
    if(legacyGate)legacyGate->value=context&&ready?0.f:1.f;
    const auto rank=ready&&context&&aiming&&hazeSkill::enabled()?hazeSkill::rank(caliber==3?147:151):0;
    hazeSkill::timeControl::aim(aimTimeScale(caliber,rank));
}
}
