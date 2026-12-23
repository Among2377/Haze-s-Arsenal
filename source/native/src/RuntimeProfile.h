#pragma once
#include <RE/P/PlayerInputHandler.h>
#include <SKSE/Version.h>
// Verified runtime profiles; SE remains a separate experimental build.
namespace hazeRuntime {
#ifdef HAZE_BUILD_SE1597
inline constexpr REL::Version version{1,5,97,0};
inline constexpr const char* label="1.5.97";
inline constexpr std::uint64_t hitID=37673,launchID=42928,fireID=56272,deferID=38079,bindingID=274246;
inline constexpr std::ptrdiff_t hitOffset=0x3c0;
inline constexpr std::uint64_t movementResolveID=36918,movementQueryID=36919,weaponFireID=17693,soundID=66404;
inline constexpr std::ptrdiff_t soundOffset=0x10ed;
inline constexpr std::uint64_t populateID=42833,notificationID=52050;
#else
#ifdef HAZE_BUILD_AE17104
inline constexpr auto version=SKSE::RUNTIME_SSE_1_7_104;
inline constexpr const char* label="1.7.104";
inline constexpr REL::Version minimumSKSE{2,3,1,0};
inline constexpr std::uint64_t hitTargetID=38586, reloadDispatchID=68655, bowZoomStartID=42860;
inline constexpr std::ptrdiff_t soundOffset=0x11de;
#else
inline constexpr REL::Version version{1,6,1170,0};
inline constexpr const char* label="1.6.1170";
inline constexpr std::ptrdiff_t soundOffset=0x11ce;
#endif
inline constexpr std::uint64_t hitID=38627,launchID=44108,fireID=56653,deferID=39033,bindingID=218727;
inline constexpr std::ptrdiff_t hitOffset=0x4a8;
inline constexpr std::uint64_t movementResolveID=37943,movementQueryID=37944,weaponFireID=18102,soundID=67666;
inline constexpr std::uint64_t populateID=44002,notificationID=52933;
#endif
// H6: CommonLib RELOCATION_ID picks SE or AE at run time for these pairs.
inline constexpr std::uint64_t reloadPollSE=67315,reloadPollAE=68617;inline constexpr std::ptrdiff_t reloadPollCall=0x7B;
inline constexpr std::uint64_t timeScaleSE=66988,timeScaleAE=68245;
inline constexpr std::uint64_t cameraUpdateSE=49852,cameraUpdateAE=50784;   // review L10: PlayerCamera::Update (AimLock camera hook)
// Virtual slots (same on SE and AE). Every write_vfunc of the native code names its slot here.
namespace slot {
constexpr std::size_t playerButton(REL::Version runtime) noexcept {
    return runtime >= SKSE::RUNTIME_SSE_1_7_99
        ? 0x04 + RE::PlayerInputHandler::kAE1799AddedVFuncCount
        : 0x04;
}
inline constexpr std::size_t actorUpdate=0xAD;        // Character/PlayerCharacter::Update
inline constexpr std::size_t arrowUpdate=0xAB,arrowImpact=0xAC,arrowAddImpact=0xBD,arrowCollision=0xBE;   // ArrowProjectile (AddImpact, SE/AE 0xBD)
inline constexpr std::size_t currentAmmo=0x9E,useAmmo=0xD2;   // Actor/PlayerCharacter ammo query and use
inline constexpr std::size_t attachArrow=0xCD;        // Actor::AttachArrow (CommonLibSSE-NG Actor.h 0CD, SE and AE)
inline constexpr std::size_t menuAdvance=0x5;         // HUDMenu::AdvanceMovie
inline constexpr std::size_t eventSink=1;             // BSTEventSink::ProcessEvent (PlayerControls input)
inline constexpr std::size_t handlerProcess=1;        // AnimHandler::Process (BowZoomStartHandler)
inline constexpr std::size_t cameraButton=playerButton(version);
inline constexpr std::size_t sneakProcess=playerButton(version);
inline constexpr std::size_t lookStick=playerButton(version)-2,lookMouse=playerButton(version)-1;   // PlayerInputHandler 02/03 (+2 from 1.7.99)
inline constexpr std::size_t actorValue=1;            // ActorValueOwner::GetActorValue (PlayerCharacter base 5)
}
}
