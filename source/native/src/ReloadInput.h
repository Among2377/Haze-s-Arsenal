#pragma once
#include "ReloadKeyPolicy.h"
namespace mcm {
using Dispatch=void(*)(InputSource*,RE::InputEvent* const*);
inline REL::Relocation<Dispatch> originalDispatch;
inline bool (*claimReload)(RE::ButtonEvent*)=nullptr;
inline ufg::ReloadKeyLatch reloadLatch;
inline bool reloadFilterInstalled=false;
inline void (*pausedTick)()=nullptr;   // work that continues while the game is paused (the input poll runs in menus)
// while the sight calibration is active only its keys (arrows, Delete) and the ADS button
// ("Left Attack/Block", right mouse / left trigger) reach the game and other input sinks. Ctrl / Shift are read directly
// (GetAsyncKeyState). Releases always pass, so nothing stays held when the calibration ends. Mouse / stick motion passes.
// the filter is on while the calibration MODE
// is on (the mode key, no menu); calibrationKey handles the mode key / Tab and consumes them. Shift / Ctrl are tracked from
// these events (GetAsyncKeyState saw the fake Shift release Windows sends around the arrows with NumLock on).
inline bool (*calibrationInput)()=nullptr;
inline bool (*calibrationKey)(RE::ButtonEvent*)=nullptr;
// the calibration keys are routed here (routeSightCalibration under the state lock)
// and taken out of the list, so no other input sink sees their presses; releases pass as before.
inline bool (*calibrationRoute)(RE::ButtonEvent*)=nullptr;
inline bool calibrationOwnKey(RE::ButtonEvent* b){
    if(b->GetDevice()!=RE::INPUT_DEVICE::kKeyboard)return false;
    const auto c=b->GetIDCode();return c==0xC8||c==0xD0||c==0xCB||c==0xCD||c==0xD3||c==0xC9||c==0xD1||c==0xCF;   // arrows, Delete, PageUp / PageDown / End
}
inline std::atomic_bool calibrationShift=false,calibrationCtrl=false;
inline void trackCalibrationModifiers(RE::InputEvent* const* events){
    for(auto e=*events;e;e=e->next){
        auto b=e->AsButtonEvent();if(!b||b->GetDevice()!=RE::INPUT_DEVICE::kKeyboard)continue;
        const auto c=b->GetIDCode();
        if(c==0x2A||c==0x36)calibrationShift.store(b->IsPressed());
        else if(c==0x1D||c==0x9D)calibrationCtrl.store(b->IsPressed());
    }
}
inline bool calibrationKeeps(RE::ButtonEvent* b){
    if(b->IsUp())return true;
    if(b->QUserEvent()=="Left Attack/Block")return true;
    if(b->GetDevice()!=RE::INPUT_DEVICE::kKeyboard)return false;
    const auto c=b->GetIDCode();return c==0xC8||c==0xD0||c==0xCB||c==0xCD||c==0xD3||c==0xC9||c==0xD1||c==0xCF;   // PageUp / PageDown / End
}
inline void dispatchFiltered(InputSource* source,RE::InputEvent* const* events){
    if(pausedTick)pausedTick();
    const bool watch=events&&sightCalibration.load()&&calibrationKey;   // the mode key is watched while the option is on
    if(watch)trackCalibrationModifiers(events);
    const bool calibrating=events&&calibrationInput&&calibrationInput();   // the mode is on
    if(!events||(!reloadLatch.active()&&!swapped.load()&&!calibrating&&!watch)){originalDispatch(source,events);return;}
    // Temporary relinking only. Preserve every unrelated event and the previous
    // dispatch hook (e.g. PrismaUI); restore the engine-owned list afterwards.
    std::array<std::pair<RE::InputEvent*,RE::InputEvent*>,256> links{};
    unsigned count=0;
    for(auto e=*events;e;e=e->next){
        if(count==links.size()){originalDispatch(source,events);return;}
        links[count++]={e,e->next};
    }
    struct Restore {
        decltype(links)& rows;unsigned count;
        ~Restore(){for(unsigned i=0;i<count;++i)rows[i].first->next=rows[i].second;}
    } restore{links,count};
    RE::InputEvent* first=nullptr;RE::InputEvent* tail=nullptr;
    for(unsigned i=0;i<count;++i){
        auto e=links[i].first;auto b=e->AsButtonEvent();bool consume=false;
        if(b&&watch&&calibrationKey(b))consume=true;   // mode key / Tab
        else if(b&&calibrating&&!b->IsUp()&&calibrationOwnKey(b)){if(calibrationRoute)calibrationRoute(b);consume=true;}   // handled here only
        else if(b&&calibrating&&!calibrationKeeps(b))consume=true;   // sight calibration
        else if(b&&b->GetDevice()==RE::INPUT_DEVICE::kKeyboard){
            const auto key=b->GetIDCode();
            const bool claim=b->IsDown()&&swapped.load()&&key==reloadKey.load()&&claimReload&&claimReload(b);
            consume=reloadLatch.route(key,b->IsDown(),b->IsUp(),claim);
        }
        if(!consume){if(tail)tail->next=e;else first=e;tail=e;e->next=nullptr;}
    }
    originalDispatch(source,&first);
}
inline void installReloadFilter(){
    // SKSEPlugin_Load restricts the runtime to its compiled profile.
    // SE 1.5.97 and AE 1.6.1170 both use Poll + 0x7B; chain its current
    // destination rather than bypassing another mod's earlier call-site hook.
    REL::Relocation<std::uintptr_t> entry{RELOCATION_ID(hazeRuntime::reloadPollSE,hazeRuntime::reloadPollAE),hazeRuntime::reloadPollCall};
    if(*reinterpret_cast<const std::uint8_t*>(entry.address())!=0xE8){
        SKSE::log::error("Reload input filter disabled: dispatch call replaced with an unsupported instruction");return;
    }
    SKSE::AllocTrampoline(14);
    originalDispatch=SKSE::GetTrampoline().write_call<5>(entry.address(),dispatchFiltered);
    reloadFilterInstalled=true;
    SKSE::log::info("Drawn-Haze-gun reload key filter installed; previous dispatch retained");
}
}
