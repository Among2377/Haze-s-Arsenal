#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <vector>
namespace haze::marksmanship {enum class WeaponClass {none,assault,smg,pistol,dmr,sniper,shotgun};}
namespace RE {
using FormID=unsigned;
enum class PERK_ENTRY_TYPE {kEntryPoint,other};
struct BGSEntryPoint {enum class ENTRY_POINT {kModSkillUse,other};};
struct BGSEntryPointFunction {enum class ENTRY_POINT_FUNCTION {kMultiplyValue,other};};
struct BGSEntryPointFunctionData {
 enum class ENTRY_POINT_FUNCTION_DATA {kOneValue,other};
 ENTRY_POINT_FUNCTION_DATA type=ENTRY_POINT_FUNCTION_DATA::kOneValue;
 ENTRY_POINT_FUNCTION_DATA GetType(){return type;}
};
struct BGSEntryPointFunctionDataOneValue:BGSEntryPointFunctionData {float data=1;};
enum class CONDITIONITEMOBJECT {kSelf,other};
struct FUNCTION_DATA {enum class FunctionID {kEPModSkillUsage_IsAdvanceSkill,kEPModSkillUsage_AdvanceObjectHasKeyword,other};};
struct CONDITION_ITEM_DATA {
 enum class OpCode {kEqualTo,other};
 struct {bool isOR=false,global=false,usesAliases=false,usePackData=false,swapTarget=false;OpCode opCode=OpCode::kEqualTo;}flags;
 struct {float f=1;}comparisonValue;
 struct {FUNCTION_DATA::FunctionID function;void* params[2]{};}functionData;
 CONDITIONITEMOBJECT object=CONDITIONITEMOBJECT::kSelf;
};
struct TESConditionItem {CONDITION_ITEM_DATA data;TESConditionItem* next=nullptr;};
struct TESCondition {TESConditionItem* head=nullptr;};
template<class T>struct Box {T value;T get(){return value;}};
struct BGSPerkEntry {PERK_ENTRY_TYPE type=PERK_ENTRY_TYPE::kEntryPoint;PERK_ENTRY_TYPE GetType(){return type;}};
struct BGSEntryPointPerkEntry:BGSPerkEntry {
 struct {Box<BGSEntryPoint::ENTRY_POINT>entryPoint{BGSEntryPoint::ENTRY_POINT::kModSkillUse};
 Box<BGSEntryPointFunction::ENTRY_POINT_FUNCTION>function{BGSEntryPointFunction::ENTRY_POINT_FUNCTION::kMultiplyValue};unsigned numArgs=1;}entryData;
 BGSEntryPointFunctionData* functionData=nullptr;std::vector<TESCondition>conditions;
};
struct BGSPerk {std::vector<BGSPerkEntry*>perkEntries;};
struct BGSKeyword{};
struct TESDataHandler {
 static inline TESDataHandler* singleton=nullptr;
 BGSPerk* perk=nullptr;std::array<BGSKeyword*,6>keywords{},classKeywords{};
 static TESDataHandler* GetSingleton(){return singleton;}
 template<class T>T* LookupForm(FormID id,const char*){
 if constexpr(std::is_same_v<T,BGSPerk>)return id==0x2870?perk:nullptr;
 else if(id>=0x3430&&id<=0x3435)return classKeywords[id-0x3430];
 else {int i=id>=0x2820&&id<=0x2825?int(id-0x2820):-1;return i<0?nullptr:keywords[i];}
 }
};
struct PlayerCharacter {
 static inline PlayerCharacter* singleton=nullptr;BGSPerk* held=nullptr;int adds=0,removes=0;
 static PlayerCharacter* GetSingleton(){return singleton;}
 bool HasPerk(BGSPerk* p){return held==p;}
 void AddPerk(BGSPerk* p){held=p;++adds;}
 void RemovePerk(BGSPerk*){held=nullptr;++removes;}
};
}
namespace SKSE::log {template<class... T>void info(const char*,T...){}template<class... T>void error(const char*,T...){} }
#include "XPBalance.h"
unsigned checks=0;
void check(bool v,const char* name){++checks;if(!v)throw std::runtime_error(name);}
int main(){try {
 using C=haze::marksmanship::WeaponClass;
 RE::TESDataHandler d;RE::PlayerCharacter p;RE::BGSPerk perk;
 std::array<RE::BGSKeyword,6>kw;std::array<RE::BGSEntryPointPerkEntry,6>entry;
 std::array<RE::BGSEntryPointFunctionDataOneValue,6>value;
 std::array<std::array<RE::TESConditionItem,2>,6>conditions;
 RE::TESDataHandler::singleton=&d;RE::PlayerCharacter::singleton=&p;
 for(unsigned i=0;i<6;++i){
  d.keywords[i]=&kw[i];entry[i].functionData=&value[i];entry[i].conditions={{&conditions[i][0]}};
  conditions[i][0].next=&conditions[i][1];
  conditions[i][0].data.functionData.function=RE::FUNCTION_DATA::FunctionID::kEPModSkillUsage_IsAdvanceSkill;
  conditions[i][0].data.functionData.params[0]=reinterpret_cast<void*>(8);
  conditions[i][1].data.functionData.function=RE::FUNCTION_DATA::FunctionID::kEPModSkillUsage_AdvanceObjectHasKeyword;
  conditions[i][1].data.functionData.params[0]=&kw[i];perk.perkEntries.push_back(&entry[i]);
 }
 hazeXP::rates={.24f,.24f,.4f,.32f,1.f,.4f};hazeXP::synchronize();
 check(hazeXP::rates==std::array<float,6>{1,1,1,1,1,1}&&p.adds==0,"original ESP resets cached rates without adding anything");
 d.perk=&perk;for(unsigned i=0;i<6;++i)value[i].data=hazeXP::policy(i);hazeXP::synchronize();
 check(p.held==&perk&&p.adds==1,"valid optional perk enrolled once");
 check(hazeXP::rate(C::assault)==hazeXP::policy(0)&&hazeXP::rate(C::smg)==hazeXP::policy(0)&&hazeXP::rate(C::dmr)==hazeXP::policy(3),"numeric ESP rates cached correctly");
 check(hazeXP::rate(C::pistol)==hazeXP::policy(2)&&hazeXP::rate(C::sniper)==1&&hazeXP::rate(C::none)==1,"pistol/sniper/ordinary classes use the intended policy");
 check(hazeXP::rate(C::shotgun)==.4f,"shotgun provisional XP scale is separate from legacy five classes");
 const auto expectedRates=hazeXP::rates;
 perk.perkEntries={&entry[5],&entry[4],&entry[3],&entry[2],&entry[1],&entry[0]};hazeXP::synchronize();
 check(p.held==&perk&&p.adds==1&&hazeXP::rates==expectedRates,"engine descending priority order retains every class rate and one enrollment");
 perk.perkEntries={&entry[3],&entry[0],&entry[5],&entry[1],&entry[4],&entry[2]};hazeXP::synchronize();
 check(p.held==&perk&&p.adds==1&&hazeXP::rates==expectedRates,"shuffled entries are identified by keyword rather than array position");
 perk.perkEntries={&entry[0],&entry[1],&entry[2],&entry[3],&entry[4],&entry[5]};
 hazeXP::synchronize();check(p.adds==1,"save reload does not add duplicate perk");
 for(auto& v:value)v.data=1;hazeXP::synchronize();check(!p.held&&hazeXP::rates==std::array<float,6>{1,1,1,1,1,1},"outdated 100 percent ESP is rejected on both XP routes");
 for(unsigned i=0;i<6;++i)value[i].data=hazeXP::policy(i);hazeXP::synchronize();
 value[0].data=std::numeric_limits<float>::quiet_NaN();hazeXP::synchronize();
 check(p.held==nullptr&&p.removes==2&&hazeXP::rates[0]==1,"invalid float removes only our perk and resets custom adjustment");
 value[0].data=hazeXP::policy(0);conditions[0][1].data.flags.isOR=true;hazeXP::synchronize();check(!p.held,"OR condition rejected");
 conditions[0][1].data.flags.isOR=false;d.keywords[0]=nullptr;hazeXP::synchronize();check(!p.held,"missing keyword rejected even if pointer would match null");
 d.keywords[0]=&kw[0];conditions[0][1].next=&conditions[0][0];hazeXP::synchronize();check(!p.held,"extra condition rejected before traversal");
 conditions[0][1].next=nullptr;conditions[0][0].data.functionData.params[0]=reinterpret_cast<void*>(0);hazeXP::synchronize();check(!p.held,"wrong actor value rejected");
 conditions[0][0].data.functionData.params[0]=reinterpret_cast<void*>(8);entry[0].entryData.entryPoint.value=RE::BGSEntryPoint::ENTRY_POINT::other;hazeXP::synchronize();check(!p.held,"wrong entry point rejected");
 entry[0].entryData.entryPoint.value=RE::BGSEntryPoint::ENTRY_POINT::kModSkillUse;perk.perkEntries.pop_back();hazeXP::synchronize();check(!p.held,"missing entry rejected");
 perk.perkEntries.push_back(&entry[5]);RE::PlayerCharacter::singleton=nullptr;hazeXP::synchronize();check(hazeXP::rates[0]==hazeXP::policy(0),"null player is safe");
 for(unsigned i=0;i<6;++i){
  RE::PlayerCharacter::singleton=&p;
  auto saved=value[i].data;value[i].data=-1;hazeXP::synchronize();check(!p.held&&hazeXP::rate(C::assault)==1,"every class rejects negative XP");value[i].data=saved;
  auto savedKeyword=conditions[i][1].data.functionData.params[0];conditions[i][1].data.functionData.params[0]=&kw[(i+1)%6];hazeXP::synchronize();check(!p.held,"wrong class keyword rejected");conditions[i][1].data.functionData.params[0]=savedKeyword;
  hazeXP::synchronize();check(p.held==&perk,"valid class entry recovers without progress deletion");
 }
 perk.perkEntries.back()=&entry[0];hazeXP::synchronize();
 check(!p.held&&hazeXP::rates==std::array<float,6>{1,1,1,1,1,1},"duplicate valid AR entry cannot replace the missing shotgun class");
 perk.perkEntries.back()=&entry[5];hazeXP::synchronize();check(p.held==&perk&&hazeXP::rates==expectedRates,"complete unique class schema restores intended adjustment");
 RE::BGSKeyword foreignKeyword;conditions[5][1].data.functionData.params[0]=&foreignKeyword;hazeXP::synchronize();
 check(!p.held,"foreign keyword is rejected even with a valid shotgun numeric rate");
 conditions[5][1].data.functionData.params[0]=&kw[5];entry[5].entryData.numArgs=2;hazeXP::synchronize();
 check(!p.held,"extra argument schema remains rejected");
 entry[5].entryData.numArgs=1;entry[5].functionData->type=RE::BGSEntryPointFunctionData::ENTRY_POINT_FUNCTION_DATA::other;hazeXP::synchronize();
 check(!p.held,"foreign function data type remains rejected");
 entry[5].functionData->type=RE::BGSEntryPointFunctionData::ENTRY_POINT_FUNCTION_DATA::kOneValue;perk.perkEntries[5]=nullptr;hazeXP::synchronize();
 check(!p.held,"null class entry remains rejected");
 perk.perkEntries[5]=&entry[5];hazeXP::synchronize();check(p.held==&perk&&hazeXP::rates==expectedRates,"schema recovery preserves all policy values after rejected foreign entries");
 // the gun-pack ESP's HazeClass_<X> conditions are accepted; a mix of both sets is not.
 std::array<RE::BGSKeyword,6> ckw;for(unsigned i=0;i<6;++i){d.classKeywords[i]=&ckw[i];conditions[i][1].data.functionData.params[0]=&ckw[i];}
 hazeXP::synchronize();check(p.held==&perk&&hazeXP::rates==expectedRates,"HazeClass_<X> conditions (gun pack P2 ESP) accepted");
 conditions[2][1].data.functionData.params[0]=&kw[2];hazeXP::synchronize();check(!p.held,"mixed keyword sets rejected");
 conditions[2][1].data.functionData.params[0]=&ckw[2];d.classKeywords[4]=nullptr;hazeXP::synchronize();check(!p.held,"missing class keyword rejected");
 d.classKeywords[4]=&ckw[4];hazeXP::synchronize();check(p.held==&perk&&hazeXP::rates==expectedRates,"class keyword set recovers");
 RE::TESDataHandler::singleton=nullptr;hazeXP::synchronize();check(hazeXP::rates[0]==1,"null data handler is safe");
 std::cout<<"PASS: "<<checks<<" actual XPBalance.h checks (game services mocked)\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what();return 1;}}
