#pragma once
#include "HookGuard.h"   // S2
#include "HudText.h"
#include <atomic>
namespace vanillaAmmo {
inline std::atomic_bool requested=false;
inline std::atomic_bool crosshairRequested=false;
// Static native overlay query, assigned once on DataLoaded. This also hides
// the vanilla crosshair when PrismaUI is absent, without altering its setting.
inline bool (*scopeVisible)()=nullptr;
inline RE::GFxMovieView* crosshairOwner=nullptr;
inline ufg::VisibilityLease crosshairLease;
inline std::atomic_bool enabled=true;
inline bool logged=false;
inline RE::GFxMovieView* owner=nullptr;
inline ufg::VisibilityLease lease;
inline REL::Relocation<void(*)(RE::HUDMenu*,float,std::uint32_t)> original;
// Runs on the HUD movie's own update thread. Restore before vanilla advances,
// then suppress only its arrow display before the updated frame is rendered.
// (1.0, S2): advance - no exception leaves the hook (HookGuard.h); calls the game function on through forwardAdvance
inline thread_local hazeHook::Done* advanceGuard=nullptr;
inline void forwardAdvance(RE::HUDMenu* menu,float dt,std::uint32_t time){hazeHook::mark(advanceGuard);original(menu,dt,time);}
inline void advanceBody(RE::HUDMenu* menu,float dt,std::uint32_t time) {
    auto movie=menu->uiMovie.get();
    RE::GFxValue clip;
    if(auto visible=crosshairLease.release();visible&&crosshairOwner==movie&&movie&&movie->GetVariable(&clip,"_root.HUDMovieBaseInstance.Crosshair")&&clip.IsDisplayObject()){
        RE::GFxValue::DisplayInfo info;info.SetVisible(*visible);clip.SetDisplayInfo(info);
    }
    crosshairOwner=nullptr;clip=RE::GFxValue();
    if(auto visible=lease.release();visible&&owner==movie&&movie&&movie->GetVariable(&clip,"_root.HUDMovieBaseInstance.ArrowInfoInstance")&&clip.IsDisplayObject()) {
        RE::GFxValue::DisplayInfo info;info.SetVisible(*visible);clip.SetDisplayInfo(info);
    }
    clip=RE::GFxValue();owner=nullptr;
    forwardAdvance(menu,dt,time);
    movie=menu->uiMovie.get();
    if(movie&&(crosshairRequested||(scopeVisible&&scopeVisible()))){
        RE::GFxValue aim;
        if(movie->GetVariable(&aim,"_root.HUDMovieBaseInstance.Crosshair")&&aim.IsDisplayObject()){
            RE::GFxValue::DisplayInfo prior;
            if(aim.GetDisplayInfo(&prior)){
                RE::GFxValue::DisplayInfo hidden;hidden.SetVisible(false);
                if(aim.SetDisplayInfo(hidden)){crosshairOwner=movie;crosshairLease.capture(prior.GetVisible());}
            }
        }
    }
    if(!movie||!enabled||!requested.load())return;
    if(!movie->GetVariable(&clip,"_root.HUDMovieBaseInstance.ArrowInfoInstance")||!clip.IsDisplayObject()) {
        if(!logged){SKSE::log::warn("UFG arrow display path unavailable; vanilla HUD unchanged");logged=true;}return;
    }
    RE::GFxValue::DisplayInfo previous;
    if(!clip.GetDisplayInfo(&previous))return;
    RE::GFxValue::DisplayInfo hidden;hidden.SetVisible(false);
    if(clip.SetDisplayInfo(hidden)) {
        owner=movie;lease.capture(previous.GetVisible());
        if(!logged){SKSE::log::info("UFG arrow display suppression active");logged=true;}
    }
}
inline void advance(RE::HUDMenu* menu,float dt,std::uint32_t time){hazeHook::runVoid("advance",advanceGuard,[&]{advanceBody(menu,dt,time);},[&]{original(menu,dt,time);});}
inline void install() {
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_HUDMenu[0]};original=table.write_vfunc(hazeRuntime::slot::menuAdvance,advance);
}
}
