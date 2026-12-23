#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "IniCache.h"
#include "../../shared/HazeText.h"
#include "SupplyPolicy.h"
#include "AmmoCatalog.h"
#include <atomic>
#include <chrono>
#include <format>
#include <fstream>
#include <mutex>

// Haze's Supplies. Requires the optional Marksmanship module (skill level) and
// the completed first meeting (story). Letters travel through the vanilla
// WICourier quest; no new NPC, quest, hook or Papyrus script is added.
namespace hazeSupply {
inline State state;
inline std::recursive_mutex mutex;
inline constexpr unsigned record=0x48535550; // 'HSUP'
inline constexpr unsigned courierQuest=0x39F82; // Skyrim.esm WICourier
inline constexpr unsigned dragonRising=0x2610C;  // Skyrim.esm MQ104; stage 160 = reward from Balgruuf
inline bool loaded=false,running=false,registered=false;
inline int interval=7;
inline std::atomic_uint64_t generation=0; // read by the UI-thread menu sink
inline std::array<RE::TESObjectBOOK*,kinds> letters{};
inline RE::TESObjectBOOK* dragonbornText=nullptr;
inline RE::TESQuest* mq104=nullptr;
inline std::array<RE::TESAmmo*,ammoChoices> ammo{};
inline RE::TESQuest* courier=nullptr;
inline std::atomic<unsigned> reading=kinds;
inline std::atomic_uint64_t activeOffer=0,nextOffer=0;
inline std::chrono::steady_clock::time_point nextTick{},nextDispatch{};
inline float pauseDay=-1.f;   // game day of the last tick while the regular timer may stand still (-1 = none)
inline std::uint64_t dispatchQueued=0;
inline const char* courierFailure="not attempted";
inline constexpr std::array<const char*,kinds> kindNames{HZK("사격술 20"),HZK("사격술 40"),HZK("사격술 60"),HZK("사격술 80"),HZK("사격술 100"),HZK("정기 보급")};
inline constexpr std::array<const char*,4> stageNames{HZK("없음"),HZK("배달 대기"),HZK("배달 요청"),HZK("편지 도착")};
inline constexpr std::array<const char*,3> variantNames{HZK("미정"),HZK("일반"),HZK("드래곤본")};

inline bool formsReady(){
 if(!courier||!dragonbornText)return false;
 for(auto l:letters)if(!l)return false;
 for(auto a:ammo)if(!a)return false;
 return true;
}
inline bool skillReady(){return hazeSkill::moduleInstalled()&&hazeSkill::level;}
inline int level(){return skillReady()?wholeLevel(hazeSkill::level->value):0;}
inline float today(){auto c=RE::Calendar::GetSingleton();return c?c->GetDaysPassed():-1.f;}
// Story state is written only on the main thread (tasks/serialization); callers are on it too.
inline bool storyReady(){return hazeStory::running&&hazeStory::state.intro==1;}
inline unsigned kindOf(const RE::TESForm* form){
 if(!form)return kinds;
 if(form==dragonbornText)return 0;
 for(unsigned k=0;k<kinds;++k)if(letters[k]==form)return k;
 return kinds;
}
// Engine GetStageDone(MQ104,160), the same check a CK condition uses. Killing the
// first dragon or absorbing its soul alone does not set stage 160.
inline bool isDragonborn(){
 auto player=RE::PlayerCharacter::GetSingleton();if(!mq104||!player)return false;
 RE::TESConditionItem item;
 item.data.object=RE::CONDITIONITEMOBJECT::kSelf;
 item.data.functionData.function=RE::FUNCTION_DATA::FunctionID::kGetStageDone;
 item.data.functionData.params[0]=mq104;
 item.data.functionData.params[1]=reinterpret_cast<void*>(static_cast<std::uintptr_t>(160));
 item.data.flags.opCode=RE::CONDITION_ITEM_DATA::OpCode::kEqualTo;
 item.data.comparisonValue.f=1.f;
 RE::ConditionCheckParams params(player,player);
 return item.IsTrue(params);
}
inline RE::TESObjectBOOK* textFor(unsigned kind,Variant v){return kind==0&&v==Variant::dragonborn?dragonbornText:letters[kind];}
inline std::uint32_t held(RE::TESObjectBOOK* book){
 auto p=RE::PlayerCharacter::GetSingleton();if(!p||!book)return 0;
 auto counts=p->GetInventoryCounts([book](RE::TESBoundObject& o){return &o==book;});
 auto it=counts.find(book);return it==counts.end()||it->second<0?0u:static_cast<std::uint32_t>(it->second);
}
inline void settings(){
 int days=7;auto defaults=hazeIni::open("Data/MCM/Config/Haze_Arsenal/settings.ini");auto saved=hazeIni::open("Data/MCM/Settings/Haze_Arsenal.ini");
 readInterval(defaults,days);readInterval(saved,days);
 std::scoped_lock guard(mutex);if(days!=interval)SKSE::log::info("Haze supplies: regular interval {} -> {} days (counted from last claim)",interval,days);interval=days;
}

// Resolve the actual bound property, respecting plugin overrides and saves.
// Skyrim.esm uses WICourierContainerRef (00039FB9), but no fixed ID is assumed.
inline RE::TESObjectREFR* courierContainer(){
 auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
 auto policy=vm?vm->GetObjectHandlePolicy():nullptr;if(!policy||!courier){courierFailure="VM/policy/quest missing";return nullptr;}
 const auto handle=policy->GetHandleForObject(RE::TESQuest::FORMTYPE,courier);
 RE::BSTSmartPointer<RE::BSScript::Object> object;RE::BSScript::Variable value;
 if(handle==policy->EmptyHandle()){courierFailure="quest VM handle missing";return nullptr;}
 if(!vm->FindBoundObject(handle,"WICourierScript",object)||!object){courierFailure="WICourierScript not bound";return nullptr;}
 // This is an Auto property: read its bound backing value, not a property
 // getter dispatch (which is not guaranteed to execute a Papyrus getter here).
 const auto property=object->GetProperty("pCourierContainer");
 if(property)value=*property;
 else if(!vm->GetPropertyValue(object,"pCourierContainer",value)){courierFailure="courier property unavailable";return nullptr;}
 if(!value.IsObject()||value.IsNoneObject()){courierFailure="courier property is None or not an object";return nullptr;}
 auto box=value.Unpack<RE::TESObjectREFR*>();
 courierFailure=box?"none":"courier reference unpack failed";return box;
}
inline int heldBy(RE::TESObjectREFR* container,RE::TESObjectBOOK* book){
 if(!container||!book)return 0;
 auto counts=container->GetInventoryCounts([book](RE::TESBoundObject& o){return &o==book;});
 const auto it=counts.find(book);return it==counts.end()?0:it->second;
}
class CourierCompletion final:public RE::BSScript::IStackCallbackFunctor {
public:
 CourierCompletion(unsigned k,std::uint32_t i,RE::TESObjectBOOK* b,RE::TESObjectREFR* box,int count):
  kind(k),id(i),book(b->GetFormID()),container(box->GetHandle()),before(count),epoch(generation.load()){}
 void operator()(RE::BSScript::Variable)override{
  const auto k=kind,i=id,b=book;const auto handle=container;const auto n=before;const auto e=epoch;
  if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([k,i,b,handle,n,e]{
   std::scoped_lock guard(mutex);if(e!=generation||!running||k>=kinds||state.slots[k].id!=i)return;
   auto box=handle.get();auto letter=RE::TESForm::LookupByID<RE::TESObjectBOOK>(b);
   if(state.slots[k].stage==delivered||(box&&letter&&heldBy(box.get(),letter)>n))
    HAZE_DIAG_INFO("Haze supplies: courier request execution observed kind={} id={}",kindNames[k],i);
   else SKSE::log::warn("Haze supplies: courier request completed without verified letter kind={} id={}; inspect Wootest 20, manual resend only",kindNames[k],i);
  });
 }
 void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&)override{}
private:
 unsigned kind;std::uint32_t id,book;RE::ObjectRefHandle container;int before;std::uint64_t epoch;
};
// Asks the vanilla courier to carry one letter. The courier quest adds it to its
// own container and delivers when the player is somewhere it can appear; other
// courier deliveries share the same container and are not blocked.
inline bool sendLetter(RE::TESObjectBOOK* book,unsigned kind,std::uint32_t id){
 auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
 auto policy=vm?vm->GetObjectHandlePolicy():nullptr;
 auto box=courierContainer();if(!policy||!courier||!book||!box)return false;
 const auto handle=policy->GetHandleForObject(RE::TESQuest::FORMTYPE,courier);
 if(handle==policy->EmptyHandle())return false;
 RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback{new CourierCompletion(kind,id,book,box,heldBy(box,book))};
 auto args=RE::MakeFunctionArguments(static_cast<RE::TESForm*>(book),static_cast<std::int32_t>(1));
 const auto accepted=vm->DispatchMethodCall(handle,"WICourierScript","addItemToContainer",args,callback);
 courierFailure=accepted?"none":"VM rejected addItemToContainer";return accepted;
}
inline void dispatchPending(){
 const auto now=std::chrono::steady_clock::now();if(now<nextDispatch)return;
 for(unsigned k=0;k<kinds;++k){
  auto& slot=state.slots[k];if(slot.stage!=pending)continue;
  const auto id=slot.id;const auto before=k==regularKind?held(letters[k]):0u;
  const auto text=k==0?variantFor(isDragonborn()):Variant::unset;
  if(!sendLetter(textFor(k,text),k,id)){nextDispatch=now+std::chrono::seconds(30);SKSE::log::warn("Haze supplies: courier request failed kind={} id={} reason={} thread={}; retrying in 30s",kindNames[k],id,courierFailure,GetCurrentThreadId());return;}
  markDispatched(state,k,id,before,text);
  HAZE_DIAG_INFO("Haze supplies: courier requested kind={} id={} text={} day={:.2f}",kindNames[k],id,variantNames[text],today());
 }
}
// Player update hook, main thread. One cheap check per real second.
inline void tick(){
 const auto now=std::chrono::steady_clock::now();if(now<nextTick)return;nextTick=now+std::chrono::seconds(1);
 if(!running||!formsReady()||!skillReady())return;
 const auto lv=level();const auto day=today();if(!std::isfinite(day)||day<0)return;
 std::scoped_lock guard(mutex);
 if(state.initialized!=1)return;
 // while Haze follows the player the regular letter's timer stands
 // still - the game days she follows (sleep / wait / travel included) move the last claim day forward by as much.
 if(hazeStory::following()&&state.regularStarted&&state.slots[regularKind].stage==empty){
  if(pauseDay>=0&&day>pauseDay){state.lastClaimDay+=day-pauseDay;static unsigned pauseLogs=0;if(pauseLogs++<4)HAZE_DIAG_INFO("Haze supplies: regular timer paused (Haze follows) +{:.3f} days, next={:.2f}",day-pauseDay,dueDay(state,interval));}
  pauseDay=day;
 }else pauseDay=-1.f;
 if(auto created=evaluate(state,lv,day,interval)){
  for(unsigned k=0;k<kinds;++k)if(created>>k&1)HAZE_DIAG_INFO("Haze supplies: event created kind={} id={} level={} day={:.2f}",kindNames[k],state.slots[k].id,lv,day);
 }
 if(storyReady()&&!dispatchQueued&&now>=nextDispatch&&std::any_of(state.slots.begin(),state.slots.end(),[](const auto& s){return s.stage==pending;})){
  if(auto tasks=SKSE::GetTaskInterface()){
   const auto epoch=generation.load();dispatchQueued=epoch;
   tasks->AddTask([epoch]{
    std::scoped_lock guard(mutex);if(dispatchQueued==epoch)dispatchQueued=0;
    if(epoch==generation&&running&&formsReady()&&skillReady()&&storyReady())dispatchPending();
   });
  }
 }
}

// Ammunition transaction on the main thread. The offered event ID must still be
// claimable; a repeated or stale button press changes nothing.
inline void claimChoice(unsigned kind,std::uint32_t id,unsigned choice,std::uint64_t epoch){
 std::scoped_lock guard(mutex);
 if(epoch!=generation||!running||!skillReady()||!formsReady()||choice>=ammoChoices||!claimable(state,kind)||state.slots[kind].id!=id)return;
 auto player=RE::PlayerCharacter::GetSingleton();auto item=ammo[choice];if(!player||!item)return;
 const auto lv=level();const auto amount=rounds(lv);const auto day=today();if(!std::isfinite(day)||day<0)return;
 auto count=[&]{auto c=player->GetInventoryCounts([item](RE::TESBoundObject& o){return &o==item;});auto it=c.find(item);return it==c.end()?0:it->second;};
 const auto before=count();
 player->AddObjectToContainer(item,nullptr,amount,nullptr);
 const auto added=count()-before;
 if(added!=amount){
  if(added>0)player->RemoveItem(item,added,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
  if(count()!=before){blockClaim(state,kind,id);SKSE::log::error("Haze supplies: ammunition rollback could not restore prior count kind={} id={}; event locked for inspection",kindNames[kind],id);}
  SKSE::log::error("Haze supplies: ammunition transfer failed kind={} id={} expected={} added={}; event kept",kindNames[kind],id,amount,added);return;
 }
 if(!claim(state,kind,id,day)){
  player->RemoveItem(item,amount,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
  const bool restored=count()==before;if(!restored)blockClaim(state,kind,id);
  SKSE::log::error("Haze supplies: claim rejected after transfer kind={} id={}; rolled back={} retry allowed={}",kindNames[kind],id,restored,restored);return;
 }
 HAZE_DIAG_INFO("Haze supplies: claimed kind={} id={} ammo={:08X} rounds={} level={} day={:.2f} next={:.2f}",kindNames[kind],id,item->GetFormID(),amount,lv,day,dueDay(state,interval));
 RE::SendHUDMessage::ShowHUDMessage(HZF("헤이즈의 보급품: {} {}발을 받았습니다.",item->GetName(),amount).c_str());
}
inline void offerPage(unsigned kind,std::uint64_t epoch,unsigned page);
class Choice final:public RE::IMessageBoxCallback {
public:
 Choice(unsigned k,std::uint32_t i,std::uint64_t e,std::uint64_t t,unsigned p):kind(k),id(i),epoch(e),token(t),page(p){}
 void Run(std::uint8_t button)override{
  auto expected=token;
  if(!offerResponseValid(epoch,token,generation.load(),activeOffer.load())||!activeOffer.compare_exchange_strong(expected,0))return;
  const auto k=kind;const auto i=id;const auto e=epoch;
  if(button==3){const auto next=page?0u:1u;if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([k,i,e,next]{std::scoped_lock guard(mutex);if(k<kinds&&state.slots[k].id==i)offerPage(k,e,next);});return;}
  if(button>=3){HAZE_DIAG_INFO("Haze supplies: choice postponed kind={} id={}",kindNames[kind],id);return;}
  const unsigned c=pageChoice(page,button);
  if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([k,i,c,e]{claimChoice(k,i,c,e);});
 }
private:
 unsigned kind;std::uint32_t id;std::uint64_t epoch,token;unsigned page;
};
// Letter closed: offer the choice once per reading while the event is open.
inline void offerPage(unsigned kind,std::uint64_t epoch,unsigned page){
 std::scoped_lock guard(mutex);
 if(page>1||epoch!=generation||!running||!skillReady()||kind>=kinds||state.initialized!=1||!formsReady())return;
 if(!claimable(state,kind)||activeOffer.load())return;
 const auto token=++nextOffer;activeOffer=token;
 const auto lv=level();const auto id=state.slots[kind].id;
 RE::BSString body{HZF("헤이즈의 보급품\n\n{} 보급 · 탄약 {}발\n일반탄 종류를 선택하십시오. ({}/2)",HZT(kindNames[kind]),rounds(lv),page+1).c_str()};
 RE::BSTArray<RE::BSString> buttons;
 constexpr std::array<const char*,6> labels{HZK("돌격소총"),HZK("기관단총"),HZK("권총"),"DMR",HZK("저격소총"),HZK("산탄")};
 for(unsigned i=0;i<3;++i)buttons.push_back(RE::BSString{HZT(labels[page*3+i])});
 buttons.push_back(RE::BSString{page?HZT("이전"):HZT("다음")});
 buttons.push_back(RE::BSString{HZT("나중에 선택")});
 RE::BSTSmartPointer<RE::IMessageBoxCallback> callback{new Choice(kind,id,generation.load(),token,page)};
 if(!RE::MessageBoxMenu::Create(body,callback,0,25,4,buttons)){activeOffer=0;SKSE::log::error("Haze supplies: selection menu could not be created kind={} id={}",kindNames[kind],id);return;}
 HAZE_DIAG_INFO("Haze supplies: selection offered kind={} id={} level={}",kindNames[kind],id,lv);
}

inline void offer(unsigned kind,std::uint64_t epoch){offerPage(kind,epoch,0);}

inline void handleDelivery(std::uint32_t base,std::uint32_t from,std::uint64_t epoch){
 std::scoped_lock guard(mutex);if(epoch!=generation||!running||!skillReady())return;
 auto box=courierContainer();if(!deliverySourceValid(from,box?box->GetFormID():0))return;
 auto form=RE::TESForm::LookupByID(base);const auto kind=kindOf(form);if(kind>=kinds)return;
 const auto arrived=kind==0?(form==dragonbornText?Variant::dragonborn:Variant::common):Variant::unset;
 const auto wanted=kind==0?variantFor(isDragonborn()):Variant::unset;
 if(!markDelivered(state,kind,wanted))return;
 HAZE_DIAG_INFO("Haze supplies: letter delivered kind={} id={} text={} from={:08X}",kindNames[kind],state.slots[kind].id,variantNames[kind==0?wanted:arrived],from);
 if(kind==0&&arrived!=wanted){
  const auto id=state.slots[0].id,giveId=textFor(0,wanted)->GetFormID(),takeId=textFor(0,arrived)->GetFormID();
  // Do not mutate inventory while WICourier is dispatching its container event.
  if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([id,giveId,takeId,epoch]{
   std::scoped_lock guard(mutex);
   if(epoch!=generation||!running||state.slots[0].id!=id||state.slots[0].stage!=delivered)return;
   auto player=RE::PlayerCharacter::GetSingleton();auto give=RE::TESForm::LookupByID<RE::TESObjectBOOK>(giveId),take=RE::TESForm::LookupByID<RE::TESObjectBOOK>(takeId);
   if(!player||!give||!take||held(take)==0)return;
   const auto before=held(take);player->RemoveItem(take,1,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
   if(held(take)+1!=before){SKSE::log::warn("Haze supplies: level-20 text switch removal not verified; no extra letter added");return;}
   player->AddObjectToContainer(give,nullptr,1,nullptr);
   HAZE_DIAG_INFO("Haze supplies: level-20 letter text switched at hand-over {:08X} -> {:08X}",takeId,giveId);
  });
 }
}
struct Events:RE::BSTEventSink<RE::MenuOpenCloseEvent>,RE::BSTEventSink<RE::TESContainerChangedEvent>{
 RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e,RE::BSTEventSource<RE::MenuOpenCloseEvent>*)override{
  if(!e||e->menuName!=RE::BookMenu::MENU_NAME)return RE::BSEventNotifyControl::kContinue;
  if(e->opening){reading=kindOf(RE::BookMenu::GetTargetForm());return RE::BSEventNotifyControl::kContinue;}
  auto kind=reading.exchange(kinds);if(kind>=kinds)kind=kindOf(RE::BookMenu::GetTargetForm());
  if(kind<kinds)if(auto tasks=SKSE::GetTaskInterface()){const auto epoch=generation.load();tasks->AddTask([kind,epoch]{offer(kind,epoch);});}
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* e,RE::BSTEventSource<RE::TESContainerChangedEvent>*)override{
  if(!e||e->newContainer!=0x14||e->itemCount<=0)return RE::BSEventNotifyControl::kContinue;
  // Form objects are immutable after init; avoid queuing unrelated inventory changes.
  bool letter=false;for(auto b:letters)if(b&&b->GetFormID()==e->baseObj){letter=true;break;}
  if(dragonbornText&&dragonbornText->GetFormID()==e->baseObj)letter=true;
  if(!letter)return RE::BSEventNotifyControl::kContinue;
  const auto base=e->baseObj,from=e->oldContainer;const auto epoch=generation.load();
  if(hazeLocation::mainThread())handleDelivery(base,from,epoch);
  else if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([base,from,epoch]{handleDelivery(base,from,epoch);});
  return RE::BSEventNotifyControl::kContinue;
 }
};
inline Events events;
// called by the plugin after its main lock is released (startup sinks).
inline void registerSinks(){
 if(registered)return;registered=true;
 if(auto ui=RE::UI::GetSingleton())ui->AddEventSink<RE::MenuOpenCloseEvent>(&events);
 if(auto src=RE::ScriptEventSourceHolder::GetSingleton())src->AddEventSink<RE::TESContainerChangedEvent>(&events);
}
inline void init(){
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 for(unsigned k=0;k<kinds;++k)letters[k]=d->LookupForm<RE::TESObjectBOOK>(letter(k),"Haze_Arsenal.esp");
 dragonbornText=d->LookupForm<RE::TESObjectBOOK>(dragonbornLetter,"Haze_Arsenal.esp");
 mq104=RE::TESForm::LookupByID<RE::TESQuest>(dragonRising);
 for(unsigned c=0;c<ammoChoices;++c)ammo[c]=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(c),"Haze_Arsenal.esp");
 courier=RE::TESForm::LookupByID<RE::TESQuest>(courierQuest);
 settings();
 SKSE::log::info("Haze supplies: forms ready={} letters={} ammo={} courier={} interval={}",formsReady(),
  std::count_if(letters.begin(),letters.end(),[](auto p){return p!=nullptr;}),std::count_if(ammo.begin(),ammo.end(),[](auto p){return p!=nullptr;}),courier!=nullptr,interval);
}
inline void reset(){std::scoped_lock guard(mutex);state={};loaded=running=false;activeOffer=0;reading=kinds;nextDispatch={};pauseDay=-1.f;++generation;}
inline void suspend(){std::scoped_lock guard(mutex);running=false;activeOffer=0;reading=kinds;pauseDay=-1.f;++generation;}
// Session ready (new game or load), main thread, after the co-save was read.
inline void begin(bool newGame){
 std::scoped_lock guard(mutex);running=false;++generation;dispatchQueued=0;nextTick=nextDispatch={};
 if(!skillReady()){SKSE::log::info("Haze supplies inactive: Marksmanship module not installed (saved state kept={})",loaded);return;}
 if(!formsReady()){SKSE::log::warn("Haze supplies inactive: letter/ammo/courier records missing");return;}
 running=true;
 if(!loaded||state.initialized!=1){
  const auto lv=level();const auto day=std::max(0.f,today());
  if(newGame)start(state);else migrate(state,lv,day);
  loaded=true;
  SKSE::log::info("Haze supplies initialized {} level={} day={:.2f} retiredMilestones={:#x} regular={}",newGame?"for new game":"on existing save (no backfill)",lv,day,state.generated,state.regularStarted);
 }
}
inline void save(SKSE::SerializationInterface* s){std::scoped_lock guard(mutex);if(state.initialized==1&&s->OpenRecord(record,1))s->WriteRecordData(&state,sizeof(state));}
inline void load(SKSE::SerializationInterface* s,unsigned version,unsigned length){
 std::scoped_lock guard(mutex);State x{};
 if(version!=1||length!=sizeof(x)||s->ReadRecordData(&x,length)!=length){SKSE::log::warn("Haze supplies: unreadable record version={} length={}; kept uninitialized",version,length);return;}
 if(!valid(x)){SKSE::log::warn("Haze supplies: invalid saved state ignored");return;}
 state=x;loaded=true;
}
inline void report(RE::ConsoleLog* console){
 std::scoped_lock guard(mutex);
 const auto lv=level();const auto day=today();
 auto line=std::format("Haze supplies: init={} migrated={} skill={} level={} story={} forms={} dragonborn(MQ104 160)={} day={:.2f} interval={} lastClaim={:.2f} next={} claims={} milestones generated={:#x} claimed={:#x}",
  state.initialized,state.migrated,skillReady(),lv,storyReady(),formsReady(),isDragonborn(),day,interval,state.lastClaimDay,
  state.regularStarted?std::format("{:.2f}",dueDay(state,interval)):std::string(HZT("미시작")),state.claims,state.generated,state.claimed);
 SKSE::log::info("{}",line);if(console)console->Print("%s",line.c_str());
 for(unsigned k=0;k<kinds;++k){const auto& slot=state.slots[k];if(slot.stage==empty)continue;
  auto s=std::format("  {} id={} stage={} text={} created={:.2f} claimable={} blocked={}",HZT(kindNames[k]),slot.id,HZT(stageNames[slot.stage]),k==0?HZT(variantNames[slot.variant]):"-",slot.createdDay,claimable(state,k),slot.pad[0]);
  SKSE::log::info("{}",s);if(console)console->Print("%s",s.c_str());}
}
// Recovery: queue undelivered letters for one more courier request.
inline unsigned resend(){
 std::scoped_lock guard(mutex);unsigned n=0;
 for(unsigned k=0;k<kinds;++k)if(requeue(state,k)){++n;SKSE::log::warn("Haze supplies: resend requested kind={} id={}",kindNames[k],state.slots[k].id);}
 nextDispatch={};return n;
}
}
