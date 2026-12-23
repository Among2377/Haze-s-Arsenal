#pragma once
#include "IniCache.h"
#include "ScopePolicy.h"
#include "AimPredict.h"
namespace hazeScope {
inline constexpr std::string_view menuName="Haze Sniper Scope";
inline Settings settings;
inline std::mutex stateLock;
inline Settings published;
inline std::atomic_uint32_t requestedWeapon=0,visibleWeapon=0;
// the held instance's reticle (Y menu), -1 = the MCM style. Written by the weapon tick, read by AdvanceMovie.
inline std::atomic_int styleOverride=-1;
inline bool registered=false,openQueued=false,bridgeCompatible=true;
inline void hide(){requestedWeapon.store(0,std::memory_order_release);visibleWeapon.store(0,std::memory_order_release);}
inline bool active(std::uint32_t weapon){return weapon&&requestedWeapon.load(std::memory_order_acquire)==weapon&&visibleWeapon.load(std::memory_order_acquire)==weapon;}
inline void readSettings(){
 Settings next;auto defaults=hazeIni::open("Data/MCM/Config/Haze_Arsenal/settings.ini");auto saved=hazeIni::open("Data/MCM/Settings/Haze_Arsenal.ini");
 read(defaults,next);read(saved,next);settings=next;
 std::scoped_lock guard(stateLock);published=next;
 if(!next.enabled)hide();
}
class Menu final:public RE::IMenu {
 RE::GFxValue root,mask,reticles;
 std::array<RE::GFxValue,styleCount> styles;
 Settings last;RE::GRectF lastRect{};
 float baseX=0,baseY=0,diameter=0,offsetX=0,offsetY=0;   // reticle centre and predicted-aim offset
 bool bound=false,shown=false,applied=false;
 bool visible(bool value){RE::GFxValue::DisplayInfo info;info.SetVisible(value);return root.SetDisplayInfo(info);}
public:
 Menu(){
  // HUDMenu is depth 2; TrueHUD is depth 0. Signed priority -1 places us before
  // ordinary HUD and later Prisma compositing; it never takes input/focus.
  depthPriority=-1;inputContext=Context::kNone;
  menuFlags.set(RE::UI_MENU_FLAGS::kAlwaysOpen,RE::UI_MENU_FLAGS::kRequiresUpdate,RE::UI_MENU_FLAGS::kAllowSaving,RE::UI_MENU_FLAGS::kAdvancesUnderPauseMenu);
  auto manager=RE::BSScaleformManager::GetSingleton();
  if(!manager||!manager->LoadMovie(this,uiMovie,"HazeArsenal/SniperScope",RE::GFxMovieView::ScaleModeType::kNoScale,0)||!uiMovie){
   SKSE::log::error("Scope HUD SWF missing or invalid; original crosshair retained");return;
  }
  uiMovie->SetViewAlignment(RE::GFxMovieView::AlignType::kTopLeft);
  uiMovie->SetMouseCursorCount(0);
  uiMovie->Advance(0);
  bound=uiMovie->GetVariable(&root,"_root")&&root.IsDisplayObject();
  if(bound)visible(false);
  bound=bound&&uiMovie->GetVariable(&mask,"_root.mask")&&mask.IsDisplayObject()&&uiMovie->GetVariable(&reticles,"_root.reticles")&&reticles.IsDisplayObject();
  for(unsigned i=0;i<styleCount&&bound;++i)bound=uiMovie->GetVariable(&styles[i],std::format("_root.reticles.r{}",i).c_str())&&styles[i].IsDisplayObject();
  SKSE::log::info("Scope HUD vector movie loaded={} depth=-1 no input or extra camera",bound);
 }
 ~Menu()override{visibleWeapon=0;}
 static RE::IMenu* create(){return new Menu();}
 void AdvanceMovie(float dt,std::uint32_t time)override{
  auto weapon=requestedWeapon.load(std::memory_order_acquire);
  if(!weapon){if(shown){visible(false);shown=false;}visibleWeapon=0;return;}
  auto ui=RE::UI::GetSingleton();
  bool want=bound&&weapon&&ui&&!ui->GameIsPaused()&&ui->IsMenuOpen("HUD Menu");
  // Respect HUD invisibility (e.g. tm/photo mode) without changing its alpha.
  if(want){auto hud=ui->GetMenu<RE::HUDMenu>();RE::GFxValue clip;RE::GFxValue::DisplayInfo info;
   want=hud&&hud->uiMovie&&hud->uiMovie->GetVariable(&clip,"_root.HUDMovieBaseInstance")&&clip.IsDisplayObject()&&clip.GetDisplayInfo(&info)&&info.GetVisible()&&info.GetAlpha()>0;
  }
  if(!want){if(shown){visible(false);shown=false;}visibleWeapon=0;return;}
  Settings now;{std::scoped_lock guard(stateLock);now=published;}
  if(const int o=styleOverride.load(std::memory_order_relaxed);o>=0&&o<static_cast<int>(styleCount))now.style=static_cast<unsigned>(o);
  auto rect=uiMovie->GetVisibleFrameRect();const auto w=rect.right-rect.left,h=rect.bottom-rect.top;
  if(!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0){visible(false);shown=false;visibleWeapon=0;return;}
  bool dirty=false;
  if(!applied||now!=last||rect.left!=lastRect.left||rect.top!=lastRect.top||rect.right!=lastRect.right||rect.bottom!=lastRect.bottom){
   auto l=layout(rect.left,rect.top,w,h,now.size);RE::GFxValue::DisplayInfo info;
   info.SetPosition(l.x,l.y);info.SetXScale(l.diameter*.1);info.SetYScale(l.diameter*.1);info.SetAlpha(now.mask);
   info.SetPosition(l.x+offsetX,l.y+offsetY);   // the lens moves with the reticle
   bool ok=mask.SetDisplayInfo(info);info.SetAlpha(now.opacity);ok=reticles.SetDisplayInfo(info)&&ok;
   baseX=l.x;baseY=l.y;diameter=l.diameter;
   for(unsigned i=0;i<styleCount;++i){RE::GFxValue::DisplayInfo r;r.SetVisible(i==now.style);r.SetXScale(now.reticle);r.SetYScale(now.reticle);ok=styles[i].SetDisplayInfo(r)&&ok;}
   if(!ok){visible(false);shown=false;visibleWeapon=0;return;}
   last=now;lastRect=rect;applied=true;dirty=true;
  }
  {   // the sight picture sits where the next shot goes. the lens mask moves with the reticle (the whole
      // scope view shifts, like the first-person sight line), not the reticle inside a fixed lens.
   float ox=0,oy=0;
   if(hazeAimPredict::weapon.load(std::memory_order_relaxed)==weapon){
    ox=hazeAimPredict::dx.load(std::memory_order_relaxed)*w;oy=hazeAimPredict::dy.load(std::memory_order_relaxed)*h;
    const float r=std::hypot(ox,oy),limit=diameter*.4f;if(r>limit&&r>0){ox*=limit/r;oy*=limit/r;}
   }
   if(std::fabs(ox-offsetX)>.5f||std::fabs(oy-offsetY)>.5f){
    offsetX=ox;offsetY=oy;RE::GFxValue::DisplayInfo info;info.SetPosition(baseX+ox,baseY+oy);
    const bool movedMask=mask.SetDisplayInfo(info);if(reticles.SetDisplayInfo(info)||movedMask)dirty=true;
   }
  }
  // Recheck after drawing setup so an ADS-exit cannot publish an obsolete view.
  if(requestedWeapon.load(std::memory_order_acquire)!=weapon){visible(false);shown=false;visibleWeapon=0;return;}
  if(!shown){shown=visible(true);dirty=true;}
  visibleWeapon.store(shown?weapon:0,std::memory_order_release);
  // All timelines are stopped. Commit visual changes without advancing an
  // ActionScript clock every frame or using IMenu's current-time argument.
  if(shown&&dirty)uiMovie->Advance(0.0f);
 }
 void PostDisplay()override{
  if(shown&&uiMovie&&active(visibleWeapon.load(std::memory_order_acquire)))uiMovie->Display();
 }
};
inline void init(){
 if(registered)return;
 vanillaAmmo::scopeVisible=[]{return active(requestedWeapon.load(std::memory_order_acquire));};
 if(auto ui=RE::UI::GetSingleton()){ui->Register(menuName,Menu::create);registered=true;}
 if(auto module=GetModuleHandleW(L"HazeSmoothCamCrosshair.dll")){
  auto version=reinterpret_cast<unsigned(*)()>(GetProcAddress(module,"HazeScopeBridgeVersion"));bridgeCompatible=version&&version()==1;
  if(!bridgeCompatible)SKSE::log::warn("Scope disabled: matching centered-crosshair compatibility DLL needed");
 }
}
inline void ensureOpen(){
 auto ui=RE::UI::GetSingleton();if(!registered||!ui)return;
 if(ui->IsMenuOpen(menuName)){openQueued=false;return;}
 if(!openQueued){if(auto q=RE::UIMessageQueue::GetSingleton()){q->AddMessage(menuName,RE::UI_MESSAGE_TYPE::kShow,nullptr);openQueued=true;}}
}
inline void update(bool allowed,std::uint32_t weapon){
 if(!allowed||!settings.enabled||!bridgeCompatible){hide();return;}
 ensureOpen();requestedWeapon.store(weapon,std::memory_order_release);
}
inline void session(){hide();openQueued=false;}
}
