#pragma once
// Modify the winning Archery tree in memory, once. Never remove player perks or
// change the player's Marksman actor value. Other trees/critical effects survive.
namespace hazeSkill {
inline bool isolationApplied=false;
inline bool graphSuppressed=false;
inline std::array<bool,2> previousGraph{};
inline double graphDue=0;
inline void resetArcheryGraph(){graphSuppressed=false;previousGraph={};graphDue=0;}
inline void updateArcheryGraph(RE::TESObjectWEAP* gun){
    auto player=RE::PlayerCharacter::GetSingleton();if(!player)return;
    // Names and source perks are read from the winning PERK EPFT=6/EPFD
    // records. These are cached graph flags, not reevaluated damage entries.
    constexpr std::array names{"bPerkQuickShot","bPerkQuickdraw"};
    constexpr std::array<RE::FormID,2> perkIDs{0x58F63,0x105F19};
    const bool suppress=enabled()&&type(gun)!=WeaponClass::none;
    if(!suppress){
        if(graphSuppressed)for(unsigned i=0;i<2;++i){
            auto perk=RE::TESForm::LookupByID<RE::BGSPerk>(perkIDs[i]);
            player->SetGraphVariableBool(names[i],previousGraph[i]||(perk&&player->HasPerk(perk)));
        }
        graphSuppressed=false;previousGraph={};graphDue=0;return;
    }
    if(!graphSuppressed||clock>=graphDue){
        for(unsigned i=0;i<2;++i){
            bool value=false;
            if(player->GetGraphVariableBool(names[i],value)){
                previousGraph[i]=previousGraph[i]||value;
                if(value)player->SetGraphVariableBool(names[i],false);
            }
        }
        graphSuppressed=true;graphDue=clock+.25;
    }
}
inline void excludeGuns(RE::TESCondition& conditions,bool weaponArgument){
    for(auto [gun,cls]:weapons){
        auto item=new RE::TESConditionItem();
        item->data.comparisonValue.f=0;
        item->data.functionData.function=weaponArgument?RE::FUNCTION_DATA::FunctionID::kGetIsID:RE::FUNCTION_DATA::FunctionID::kGetEquipped;
        item->data.functionData.params[0]=gun;
        item->data.functionData.params[1]=nullptr;
        item->data.flags.isOR=false;
        item->data.flags.opCode=RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
        item->data.object=RE::CONDITIONITEMOBJECT::kSelf;
        item->next=conditions.head;conditions.head=item;
    }
}
inline void isolateArchery(){
    if(!enabled()||isolationApplied)return;
    auto av=RE::ActorValueList::GetSingleton()->GetActorValueInfo(RE::ActorValue::kArchery);
    if(!av||!av->perkTree){SKSE::log::error("Haze: winning Archery tree unavailable; isolation not installed");return;}
    std::unordered_set<RE::BGSSkillPerkTreeNode*> nodes;
    std::unordered_set<RE::BGSPerk*> perks;
    std::vector<RE::BGSSkillPerkTreeNode*> todo{av->perkTree};
    while(!todo.empty()){
        auto n=todo.back();todo.pop_back();if(!n||!nodes.insert(n).second)continue;
        for(auto p=n->perk;p&&perks.insert(p).second;p=p->nextPerk){}
        for(auto c:n->children)todo.push_back(c);
    }
    unsigned entries=0,abilities=0,unsupported=0;
    std::unordered_set<RE::SpellItem*> modifiedAbilities;
    for(auto perk:perks)for(auto entry:perk->perkEntries){
        if(!entry)continue;
        if(entry->GetType()==RE::PERK_ENTRY_TYPE::kEntryPoint){
            auto e=static_cast<RE::BGSEntryPointPerkEntry*>(entry);
            auto meta=RE::BGSEntryPoint::GetEntryPoint(e->entryData.entryPoint.get());
            std::size_t index=0;bool weapon=false;
            if(meta)for(unsigned i=0;i<meta->parameters.count;++i){
                auto name=meta->parameters.data[i].name;
                if(name&&meta->parameters.data[i].nonActor&&std::string_view(name).find("Weapon")!=std::string_view::npos){index=i;weapon=true;break;}
            }
            // Preserve original filters and OR grouping. Empty engine arrays
            // are initialized through BSTArray; fallback tests the perk owner.
            if(index>=e->conditions.size()){index=0;weapon=false;}
            if(e->conditions.size()==0&&e->entryData.numArgs>0)e->conditions.resize(e->entryData.numArgs);
            if(e->conditions.size()){excludeGuns(e->conditions[index],weapon);++entries;}
            else{++unsupported;SKSE::log::error("Archery perk {:08X} entry {} has no argument filters",perk->GetFormID(),unsigned(e->entryData.entryPoint.get()));}
        }else if(entry->GetType()==RE::PERK_ENTRY_TYPE::kAbility){
            auto ability=static_cast<RE::BGSAbilityPerkEntry*>(entry)->ability;
            if(ability&&modifiedAbilities.insert(ability).second){for(auto effect:ability->effects)if(effect)excludeGuns(effect->conditions,false);++abilities;}
        }else ++unsupported;
    }
    // kNone leaves the weapon's animation/type intact while disabling its
    // associated Archery skill scaling/use. This touches registered Haze guns only.
    for(auto [gun,cls]:weapons)gun->weaponData.skill=RE::ActorValue::kNone;
    isolationApplied=true;
    SKSE::log::info("Haze Archery separation: {} perks, {} entries, {} abilities, {} unsupported; {} weapons",perks.size(),entries,abilities,unsupported,weapons.size());
}
}
