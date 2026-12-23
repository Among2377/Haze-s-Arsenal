#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "../../shared/HazeText.h"
#include <chrono>
#include "RegistrationMailbox.h"
#include "MenuRequestPolicy.h"

namespace hazeSkill {
inline RE::TESGlobal* skillRatio=nullptr;
inline RE::TESGlobal* openMenuGlobal=nullptr;
inline bool sslGrowth=false;
inline std::uint64_t xpAttempts=0,xpChanged=0,xpBlocked=0;
inline unsigned xpWarnings=0;
inline std::atomic_bool menuRequested=false;
inline std::atomic_bool menuAwaiting=false;
inline MenuRequestPolicy menuPolicy;
inline double menuNow(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void syncMenuFlags(){menuRequested=menuPolicy.requested();menuAwaiting=menuPolicy.awaiting();}
enum class IntegrationState {absent,pending,checking,ready,failed};
inline IntegrationState integrationState=IntegrationState::absent;
// static initialization precedes HazeText.txt (kDataLoaded); keep the key, translate at output.
inline const char* integrationReason=HZK("미확인");
inline haze::marksmanship::RegistrationMailbox registrationReplies;
inline double registrationElapsed=0;
inline int registrationExpectedLevel=0;

inline void finishRegistration(bool success,const char* reason){
    registrationReplies.invalidate();
    integrationReason=reason;
    integrationState=success?IntegrationState::ready:IntegrationState::failed;
    if(gate)gate->value=success?1.f:0.f;
    integrationReady.store(success,std::memory_order_release);
    if(slamGlobal)slamGlobal->value=success&&ownedRank(shotgun::slamFire)?1.f:0.f;
    effectsTransition.store(success?1:0,std::memory_order_release);
    SKSE::log::info("Marksmanship readiness: effects={} reason={} level={} (progress/perks retained)",success,reason,level?level->value:-1);
}
inline void stopIntegration(){
    menuPolicy.reset();syncMenuFlags();
    registrationReplies.invalidate();integrationReady=false;
    integrationState=moduleInstalled()?IntegrationState::pending:IntegrationState::absent;
    integrationReason=HZT("등록 확인 대기");registrationElapsed=0;
    if(gate)gate->value=0;
    if(slamGlobal)slamGlobal->value=0;
    effectsTransition.store(0,std::memory_order_release);
}
class RegistrationReply final:public RE::BSScript::IStackCallbackFunctor {
    const std::uint64_t token;
public:
    explicit RegistrationReply(std::uint64_t t):token(t){}
    void operator()(RE::BSScript::Variable result)override{registrationReplies.publish(token,result.IsInt()?result.GetSInt():-1);}
    void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&)override{}
};
// Public CSF GetSkillLevel returns zero if the named skill is not registered.
// One read-only VM call per load or explicit MCM retry, never per hit. Native
// AdvanceSkill remains the XP path; no synthetic hit or XP is used as a probe.
inline void pumpRegistration(bool blocked,float realDelta){
    if(!moduleInstalled())return;
    std::scoped_lock guard(mutex);
    if(integrationState==IntegrationState::ready){
        if(!api)finishRegistration(false,HZT("CSF 연결 끊김"));
        return;
    }
    if(integrationState==IntegrationState::failed||blocked)return;
    if(!api){finishRegistration(false,HZT("CSF 네이티브 연결 없음"));return;}
    if(!skillRatio||!useXP||!std::isfinite(level->value)||level->value<1||level->value>100||
       !std::isfinite(skillRatio->value)||skillRatio->value<0||skillRatio->value>1){
        finishRegistration(false,HZT("사격술 진행 레코드 이상"));return;
    }
    if(integrationState==IntegrationState::pending){
        auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if(!vm){finishRegistration(false,HZT("Papyrus VM 없음"));return;}
        const auto token=registrationReplies.arm();
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback{new RegistrationReply(token)};
        registrationExpectedLevel=static_cast<int>(level->value);
        integrationState=IntegrationState::checking;registrationElapsed=0;
        if(!vm->DispatchStaticCall("CustomSkills","GetSkillLevel",RE::MakeFunctionArguments(std::string("HazeMarksmanship")),callback))
            finishRegistration(false,HZT("CSF 등록 조회 호출 실패"));
        return;
    }
    if(auto reply=registrationReplies.take()){
        const bool matches=*reply>=1&&*reply<=100&&(*reply==registrationExpectedLevel||*reply==static_cast<int>(level->value));
        finishRegistration(matches,matches?HZT("사격술 등록 확인 완료"):*reply==0?HZT("CSF 사격술 등록 없음"):HZT("CSF 사격술 조회값 불일치"));
    }else{
        if(std::isfinite(realDelta)&&realDelta>0)registrationElapsed+=std::min(realDelta,.25f);
        if(registrationElapsed>=10)finishRegistration(false,HZT("CSF 등록 조회 시간 초과"));
    }
}

inline void receiveInterface(SKSE::MessagingInterface::Message* message){
    if(!message||!message->sender||std::strcmp(message->sender,"CustomSkills")!=0||
       message->type!=CustomSkills::kCustomSkillsInterface)return;
    std::scoped_lock guard(mutex);
    if(!message->data||message->dataLen<sizeof(CustomSkills::detail::CustomSkillsInterface)){
        api=nullptr;SKSE::log::warn("Marksmanship: rejected incomplete CSF interface message");return;
    }
    auto proxy=static_cast<const CustomSkills::detail::CustomSkillsInterface*>(message->data);
    if(!proxy->ShowStatsMenu||!proxy->AdvanceSkill||!proxy->IncrementSkill||!proxy->GetEventDispatcher){
        api=nullptr;SKSE::log::warn("Marksmanship: rejected CSF interface with missing functions");return;
    }
    CustomSkills::QueryCustomSkillsInterface(message,api);
    if(api&&api->Version()!=CustomSkills::CustomSkillsInterface::kVersion){
        api=nullptr;SKSE::log::warn("Marksmanship: incompatible CSF native interface version");return;
    }
    SKSE::log::info("Marksmanship CSF native interface received: {}",api!=nullptr);
}

inline bool sslInstalled(){
    auto d=RE::TESDataHandler::GetSingleton();
    auto f=d?d->LookupModByName("Haze_Arsenal_Marksmanship_SSL.esp"):nullptr;
    return f&&f->compileIndex!=0xFF;
}
inline void reportIntegration(){
    std::scoped_lock guard(mutex);
    SKSE::log::info("Marksmanship integration: api={} SSL={} useXP={} level={} ratio={} attempts={} changed={} blocked={} effects={} readiness={}",
        api!=nullptr,sslGrowth,useXP?useXP->value:-1,level?level->value:-1,skillRatio?skillRatio->value:-1,
        xpAttempts,xpChanged,xpBlocked,enabled(),integrationReason);
}
inline void beginIntegration(){
    std::scoped_lock guard(mutex);
    hazeXP::synchronize();
    auto d=RE::TESDataHandler::GetSingleton();
    skillRatio=d?d->LookupForm<RE::TESGlobal>(0x801,plugin):nullptr;
    openMenuGlobal=d?d->LookupForm<RE::TESGlobal>(0x802,plugin):nullptr;
    stopIntegration();
    sslGrowth=sslInstalled();
    // This flag is owned by the Haze SSL bridge. Reconcile after save load,
    // including a saved zero left behind when that optional bridge is removed.
    if(useXP)useXP->value=sslGrowth?0.f:1.f;
    xpAttempts=xpChanged=xpBlocked=0;xpWarnings=0;
    menuPolicy.reset();syncMenuFlags();
    if(moduleInstalled()&&!api)finishRegistration(false,HZT("CSF 네이티브 연결 없음"));
    if(level)reportIntegration();
    if(level&&!api)SKSE::log::warn("Marksmanship: no CSF native interface. Check the runtime-compatible SKSE CSF build and CustomSkills.log; legacy .NET CSF is unsupported.");
}
inline std::string integrationStatus(RE::StaticFunctionTag*){
    std::scoped_lock guard(mutex);
    if(!level)return HZT("사격술 플러그인을 불러오지 않았습니다.");
    return HZF("사격술 {} / 100 · 진행 {:.2f}%\n성장 방식: {}\nCSF 연결: {} · 명중 XP 설정: {}\n사격술 효과: {} · {}\n레벨·경험치·획득 퍽 보존\nXP 호출: {} · 값 변경: {} · 차단: {}",
        level->value,skillRatio?skillRatio->value*100.f:0.f,
        sslGrowth?HZT("SSL 포인트 배분"):HZT("적대 대상 명중 경험치"),api?HZT("연결됨"):HZT("연결되지 않음"),
        useXP&&useXP->value>=1?HZT("켜짐"):HZT("꺼짐"),enabled()?HZT("활성"):HZT("중지"),HZT(integrationReason),xpAttempts,xpChanged,xpBlocked);
}
// Runs only for a pending tree request, not as a frame-wide UI poll.
inline bool treeDispatchAllowed(){
    auto ui=RE::UI::GetSingleton();auto controls=RE::ControlMap::GetSingleton();
    auto player=RE::PlayerCharacter::GetSingleton();
    if(!ui||!controls||!player||player->IsDead()||ui->GameIsPaused()||
       !ui->IsMenuOpen("HUD Menu")||!controls->IsMenuControlsEnabled()||controls->GetRuntimeData().textEntryCount>0)return false;
    static const std::array<RE::BSFixedString,22> names{
        "Console","Console Native UI Menu","Journal Menu","CustomMenu","MessageBoxMenu","Dialogue Menu",
        "InventoryMenu","MagicMenu","ContainerMenu","BarterMenu","GiftMenu","FavoritesMenu","StatsMenu",
        "MapMenu","TweenMenu","Loading Menu","Main Menu","Book Menu","Crafting Menu","Lockpicking Menu",
        "Sleep/Wait Menu","RaceSex Menu"};
    for(const auto& name:names)if(ui->IsMenuOpen(name))return false;
    return !hud::api||!hud::api->HasAnyActiveFocus();
}
inline bool requestMenu(RE::StaticFunctionTag*){
    std::scoped_lock guard(mutex);
    if(!moduleInstalled()||!openMenuGlobal){SKSE::log::warn("Marksmanship tree request rejected: missing optional records");return false;}
    if(!api){
        reportIntegration();
        RE::SendHUDMessage::ShowHUDMessage(HZT("사격술: CSF 연결 없음. Skyrim 버전에 맞는 SKSE판 CSF와 로그를 확인하세요."));
        return false;
    }
    auto ui=RE::UI::GetSingleton();
    if(ui&&ui->IsMenuOpen(RE::StatsMenu::MENU_NAME))return false;
    if(!enabled()&&integrationState==IntegrationState::failed)stopIntegration();
    const bool accepted=menuPolicy.request(false);syncMenuFlags();return accepted;
}
inline void observeMenuEvent(const RE::BSFixedString& name,bool opening){
    if(!opening||name!=RE::StatsMenu::MENU_NAME)return;
    std::scoped_lock guard(mutex);
    if(menuPolicy.observe(true,menuNow())==MenuRequestPolicy::Observation::opened)
        HAZE_DIAG_INFO("Marksmanship tree request: StatsMenu opening observed by menu event");
    syncMenuFlags();
}
// Player updates may pause while StatsMenu is open. A menu event observes the
// opening immediately; the bounded fallback is diagnostic, never a reopen.
inline void pumpMenu(bool blocked){
    if(!menuAwaiting.load()&&!menuRequested.load())return;
    std::scoped_lock guard(mutex);
    if(!menuPolicy.active())return;
    auto ui=RE::UI::GetSingleton();if(!ui)return;
    const auto observation=menuPolicy.observe(ui->IsMenuOpen(RE::StatsMenu::MENU_NAME),menuNow());
    syncMenuFlags();
    if(observation==MenuRequestPolicy::Observation::opened){
        HAZE_DIAG_INFO("Marksmanship tree request: StatsMenu opened");return;
    }
    if(observation==MenuRequestPolicy::Observation::unobserved){
        // A stopped player update cannot prove that the UI failed to open.
        SKSE::log::warn("Marksmanship tree request observation ended without an opening event; no automatic reopen or freeze diagnosis");return;
    }
    if(!menuPolicy.requested()||blocked||ui->GameIsPaused()||
       integrationState==IntegrationState::pending||integrationState==IntegrationState::checking)return;
    auto controls=RE::ControlMap::GetSingleton();
    if(!controls||!controls->IsMenuControlsEnabled())return;
    if(!api||!enabled()){
        menuPolicy.reset();syncMenuFlags();
        RE::SendHUDMessage::ShowHUDMessage(HZT("사격술 등록 확인 실패. MCM 사격술 진단을 확인하세요."));return;
    }
    // Denji may already have posted the same CSF global. Observe that request;
    // never clear somebody else's signal or open StatsMenu a second time.
    if(openMenuGlobal&&std::isfinite(openMenuGlobal->value)&&openMenuGlobal->value>0){
        menuPolicy.joinExisting(menuNow());syncMenuFlags();
        HAZE_DIAG_INFO("Marksmanship tree request joined an existing CSF global request");return;
    }
    auto tasks=SKSE::GetTaskInterface();
    if(!tasks){menuPolicy.reset();syncMenuFlags();SKSE::log::warn("Marksmanship tree dispatch cancelled: task interface unavailable");return;}
    const auto ticket=menuPolicy.queue();if(!ticket)return;
    const auto generation=sessionGeneration;syncMenuFlags();
    tasks->AddTask([token=*ticket,generation]{
        CustomSkills::CustomSkillsInterface* target=nullptr;
        {
            std::scoped_lock guard(mutex);
            if(generation!=sessionGeneration||!menuPolicy.queued(token))return;
            if(!api||!enabled()||!treeDispatchAllowed()){
                menuPolicy.cancel(token);syncMenuFlags();
                HAZE_DIAG_INFO("Marksmanship tree dispatch cancelled by final menu/session guard; no retry");return;
            }
            if(openMenuGlobal&&std::isfinite(openMenuGlobal->value)&&openMenuGlobal->value>0){
                menuPolicy.joinExisting(menuNow());syncMenuFlags();
                HAZE_DIAG_INFO("Marksmanship tree dispatch joined a CSF global posted before task execution");return;
            }
            if(!menuPolicy.dispatch(token,menuNow()))return;
            target=api;syncMenuFlags();
        }
        // CSF 3.2 executes FadeOutGame/OpenStatsMenu synchronously. Execute on
        // the SKSE main-thread task, outside the Haze update and skill locks.
        HAZE_DIAG_INFO("Marksmanship tree dispatch begin: main-thread task, no Haze lock held");
        target->ShowStatsMenu("HazeMarksmanship");
        HAZE_DIAG_INFO("Marksmanship tree dispatch returned; awaiting opening event");
    });
}
// main thread only (queued by hazeSkill::hit). No hostility condition: any damaging Haze hit on a
// non-teammate earns XP. The old IsHostileToActor call ran on the engine hit thread and crashed (07:04).
inline void awardUseXP(RE::PlayerCharacter* player,RE::TESObjectWEAP* weapon){
    if(!enabled()||!player)return;
    if(!useXP||useXP->value<1||!api||!skillRatio||!weapon){
        ++xpBlocked;
        if(!sslGrowth&&xpWarnings++<3){SKSE::log::warn("Marksmanship XP blocked: useXP={} api={} ratio={} weapon={}",useXP?useXP->value:-1,api!=nullptr,skillRatio!=nullptr,weapon!=nullptr);}
        return;
    }
    const float beforeLevel=level->value,beforeRatio=skillRatio->value;
    ++xpAttempts;
    const float magnitude=static_cast<float>(weapon->attackDamage)*hazeXP::rate(type(weapon));
    api->AdvanceSkill("HazeMarksmanship",magnitude);
    const bool changed=level->value!=beforeLevel||skillRatio->value!=beforeRatio;
    if(changed)++xpChanged;
    if(xpAttempts<=3||(!changed&&xpWarnings++<3))HAZE_DIAG_INFO("Marksmanship XP result: weapon={:08X} magnitude={} level={}->{} ratio={}->{} changed={}",
        weapon->GetFormID(),magnitude,beforeLevel,level->value,beforeRatio,skillRatio->value,changed);
}
}
