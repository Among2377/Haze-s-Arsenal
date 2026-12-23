#pragma once
#include "../../shared/HazeText.h"
namespace hazeSkillHUD {
inline PRISMA_UI_API::IVPrismaUI1* api=nullptr;
inline PrismaView view=0;
inline std::atomic_bool dom=false;
inline bool visible=false;
inline double due=0;
inline std::string last;
inline unsigned generation=0;
// A=0, B=1, C=2, None=3. Papyrus only writes these atomics; all view
// operations remain on the existing game update thread.
inline std::array<std::atomic_int,3> styles{1,1,1};
inline void setStyles(RE::StaticFunctionTag*,int overheat,int curtain,int deadEye){
    std::array<int,3> next{overheat,curtain,deadEye};
    for(unsigned i=0;i<3;++i)styles[i].store(next[i]>=0&&next[i]<=3?next[i]:1,std::memory_order_relaxed);
}
inline void init(){
    if(!hazeSkill::level)return;
    api=hazeUI::acquire("HazeArsenal","Haze's Arsenal");if(!api)return;
    view=api->CreateView("HazeMarksmanship/index.html",[](PrismaView){dom=true;});
    if(view){api->Hide(view);api->SetOrder(view,1);}
}
inline void hide(){if(api&&view&&visible)api->Hide(view);visible=false;}
inline void update(bool allowed){
    std::scoped_lock guard(hazeSkill::mutex);
    if(generation!=hazeSkill::sessionGeneration){generation=hazeSkill::sessionGeneration;due=0;last.clear();hide();}
    if(!api||!view||!dom||!hazeSkill::enabled()||!allowed){hide();return;}
    auto now=hazeSkill::clock;
    if(now<due)return;due=now+.05;
    bool charging=hazeSkill::powers.charging(now);
    auto power=hazeSkill::powers.active(now)?hazeSkill::powers.kind():haze::marksmanship::Power::none;
    const bool fired=power==haze::marksmanship::Power::none&&hazeSkill::visualTail.visible(now)!=haze::marksmanship::Power::none;
    if(fired)power=hazeSkill::visualTail.visible(now);
    auto powerIndex=static_cast<unsigned>(power);
    auto style=powerIndex>=1&&powerIndex<=3?styles[powerIndex-1].load(std::memory_order_relaxed):1;
    bool powerReticle=power!=haze::marksmanship::Power::none&&style!=3;
    auto notice=hazeSkill::centerNotices.render(now,hazeSkill::persistentNoticeState,[](unsigned id,haze::marksmanship::NoticeState state,const std::string& text){
        // power notices 172..174 have no label (empty string_view, data()==nullptr); they keep their own text.
        return id<haze::marksmanship::procLabels.size()&&!haze::marksmanship::procLabels[id].empty()?haze::marksmanship::procNoticeText(HZT(haze::marksmanship::procLabels[id].data()),1,state.stacks,state.cap):text;
    });
    if(!haze::marksmanship::noticeChannels(hazeSkill::notificationMode.load(std::memory_order_relaxed)).center)notice.clear();
    if(!powerReticle&&notice.empty()){hide();return;}
    // One existing view and a capped 20 Hz update only while a power or notice
    // is visible. All timers use the gameplay clock (and pause with the game).
    bool timed=powerReticle&&!fired;
    auto json=std::format("{{\"fired\":{},\"charging\":{},\"progress\":{:.3f},\"power\":{},\"shots\":{},\"remaining\":{:.2f},\"fraction\":{:.3f},\"style\":{},\"notice\":{},\"noticeTop\":{:.1f},\"noticeSize\":{:.1f}}}",
        fired?"true":"false",charging?"true":"false",hazeSkill::powers.chargeProgress(now),static_cast<unsigned>(power),hazeSkill::powers.remainingShots(),
        timed?hazeSkill::powers.remainingSeconds(now):0.0,timed?hazeSkill::powers.remainingFraction(now):0.f,style,ufg::jsonString(notice),
        hazeSkill::noticeTop.load(std::memory_order_relaxed),hazeSkill::noticeSize.load(std::memory_order_relaxed));
    if(json!=last){api->InteropCall(view,"hazeSkillUpdate",json.c_str());last=json;}
    if(!visible){api->Show(view);visible=true;}
}
}
