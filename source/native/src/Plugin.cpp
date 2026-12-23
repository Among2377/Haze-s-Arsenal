#include "../../shared/HazeText.h"
#include "FireMailbox.h"
#include "../../shared/SessionPolicy.h"
#include "../../shared/MainThreadPolicy.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "NativeFire.h"
#include "Runtime17104Guard.h"
#include "DryFire.h"
#include <spdlog/sinks/basic_file_sink.h>
#include <chrono>
#include <mutex>
#include <functional>
#include <thread>
#include <fstream>
#include <filesystem>
#include "Performance.h"
#include "Magazine.h"
#include "AkimboPolicy.h"
#include "AkimboFirePolicy.h"
#include "AkimboBridge.h"
#include "Variants.h"
#include "ShotgunCatalog.h"
#include "ShotgunEventPolicy.h"
#include "ShotgunFeedPolicy.h"
#include "ShotgunFacing.h"
#include "ShotgunLaunchPolicy.h"
#include "ReloadPolicy.h"
#include "ReloadRecovery.h"
#include "ReloadMechanism.h"
#include "MagazineBank.h"
#include "HudModel.h"
#include "HudBridge.h"
#include "CombatNotices.h"
#include "HitNotificationBridge.h"
#include "MCMSettings.h"
#include "AdsPolicy.h"
#include "AdsViewPolicy.h"
#include "AdsViewInput.h"
#include "AdsProfile.h"
#include "ReticleSettings.h"
#include "AdsLoot.h"
#include "../../shared/AdsState.h"
#include "AdsNativeZoom.h"
#include "AdsSensitivity.h"   // (after AdsState.h)
#include "SettingsPolicy.h"
#include "DrawInput.h"
#include "ReloadInput.h"
#include "CombatBridge.h"
#include "HitMarker.h"
#include "Ballistics.h"
#include "MuzzleFlashBridge.h"
#include "ActionHUD.h"
#include "ScopeHUD.h"
#include "ScopeHide.h"
#include "../../marksmanship/src/PowerHUD.h"
#include "../../marksmanship/src/ArcheryIsolation.h"
#include "../../marksmanship/src/MerchantDiscount.h"
#include "../../marksmanship/src/MovementRecovery.h"
#include "../../marksmanship/src/PowerAudio.h"
#include "../../marksmanship/src/PowerTime.h"
#include "AdsPerks.h"
#include "../../marksmanship/src/EffectRecovery.h"
#include "../../marksmanship/src/ThreatMagic.h"
#include "DeferredPosture.h"
#include "DetectionDiagnostics.h"
#include "NpcGunBridge.h"
#include "MerchantBridge.h"
#include "StoryBridge.h"
#include "SupplyBridge.h"
#include "PriceBridge.h"
#include "EffectsVolume.h"
#include "MinigunAudio.h"
#include "CarryBridge.h"
#include "InterruptPolicy.h"
#include "AutoAmmoPolicy.h"
#include "AmmoDisplay.h"
#include "DmrPosePolicy.h"
#include "SpinPolicy.h"
#include "AimSpine.h"
#include "CoreView.h"   // first-person view data of the core guns (before its users)
#include "CompatibilityStatus.h"
#include "GunInputPolicy.h"
#include "AmmoMaterialRepair.h"
#include "PerkResetUI.h"
#include "MainTestApiExport.h"
#include "WeaponRegistry.h"
#include "GunTableLoader.h"
#include "ShotHandshake.h"
#include "ShotTransaction.h"
#include "GraphEpoch.h"
#include "ShotSave.h"
#include "../../marksmanship/src/PerkValueLoader.h"
#include "ModRuntime.h"
#include "ClassIcons.h"   // class-changed instance icons
#include "ModUI.h"
#include "WorkbenchStats.h"
#include "WeaponVisuals.h"
#include "FlashlightVisual.h"
#include "PartMotionBridge.h"   // P5d
#include "LaserAim.h"   // the laser beam reaches the aim point
#include "FavoriteLooks.h"   // FO4 looks on the IED back display of a favourited pack gun
#include "AimDiag.h"   // measurement (HazeAimDiag.ini only)
#include "SightCalibration.h"   // first-person sight-line calibration store (before AimLock users)
#include "AimLock.h"   // first-person ADS aim line on the camera ray
#include "CasingVisual.h"
#include "MagazineDropVisual.h"
#include "MagazineVisual.h"
#include "NpcVisuals.h"   // NPC casings / magazines / part motion (MCM, default off)
#include "WeaponRest.h"   // a foreign motion turning a Haze gun over - its rest pose back (MCM, default on)
#include "IEDVisuals.h"
#include "AkimboFirstPersonVisual.h"
#include "WeaponVisualRecoil.h"
#include "SlideMotion.h"   // V5: slides of the core pistols
#include "GripCapture.h"
#include "Suppressor.h"
#include "PerkBodyEffects.h"

namespace {
// the anonymous namespace below is split into ordered fragments (plugin/*.inl, same order = same translation unit).
#include "plugin/State.inl" // session state, shared globals, small helpers
#include "plugin/AdsInput.inl" // validity, third-person ADS, reticle, dodge/gun input gating
#include "plugin/WeaponState.inl" // weapon predicates, menus, sneak routing, deferred posture, HUD/DMR tick
#include "plugin/TestCommands.inl" // test console command and sound stop
#include "plugin/InputRouting.inl" // notify/cancel, bash/cycle/ADS/gun input routing, fail
#include "plugin/ReloadFire.inl" // report, reload start/finish, fire authorize, sounds, weapon sync, ammo, shot, primary edge
#include "plugin/Events.inl" // input/graph/menu event sink, graph binding
#include "plugin/Update.inl" // draw recovery, released aim, per-frame update
#include "plugin/Serialization.inl" // cosave save/load/revert
#include "plugin/PapyrusMessages.inl" // Papyrus natives, MCM apply/status, SKSE message handler
}
extern "C" __declspec(dllexport) bool HazeScopeOverlayActive(std::uint32_t weapon){return hazeScope::active(weapon);}
// the predicted aim point of this weapon (fractions of the screen width / height, +y down); false = none.
extern "C" __declspec(dllexport) bool HazeAimPrediction(std::uint32_t weapon,float* dx,float* dy){
 if(!dx||!dy||!weapon||hazeAimPredict::weapon.load()!=weapon)return false;
 *dx=hazeAimPredict::dx.load();*dy=hazeAimPredict::dy.load();return std::isfinite(*dx)&&std::isfinite(*dy);
}
extern "C" __declspec(dllexport) constinit SKSE::PluginVersionData SKSEPlugin_Version=[] {
    SKSE::PluginVersionData v;v.PluginVersion({1,0,0,0});v.PluginName("UFGNative");v.AuthorName("UFG personal project");
    v.UsesAddressLibrary();v.UsesUpdatedStructs();v.CompatibleVersions({hazeRuntime::version});
#ifdef HAZE_BUILD_AE17104
    v.MinimumRequiredXSEVersion(hazeRuntime::minimumSKSE);
#endif
    return v;
}();
#ifdef HAZE_BUILD_SE1597
extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSE::QueryInterface* skse,SKSE::PluginInfo* info) {
    if(!skse||!info)return false;
    info->infoVersion=SKSE::PluginInfo::kVersion;info->name="UFGNative";info->version=SKSEPlugin_Version.pluginVersion;
    return !skse->IsEditor()&&skse->RuntimeVersion()==hazeRuntime::version;
}
#endif
extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse) {
    if(!skse||skse->RuntimeVersion()!=hazeRuntime::version)return false;
#ifdef HAZE_BUILD_AE17104
    if(skse->SKSEVersion()<hazeRuntime::minimumSKSE.pack())return false;
#endif
    SKSE::Init(skse);
    auto path=SKSE::log::log_directory();if(!path)return false;*path/="UFGNative.log";
    // the last session's log is kept as UFGNative.previous.log (a relaunch used to erase it), and the
    // buffered info lines reach the file every 3 s (before: only on a warning, so a crash or a live read lost them).
    // the 12-14 game had no previous log (the rename failed silently - the old file is likely held open by another
    // program). A failed rename now falls back to a copy, and the outcome is the first line of the new log.
    std::string previousLog="no earlier log";
    {std::error_code ec;if(std::filesystem::exists(*path,ec)){auto previous=*path;previous.replace_filename("UFGNative.previous.log");
        std::error_code removed;std::filesystem::remove(previous,removed);
        std::error_code renamed;std::filesystem::rename(*path,previous,renamed);
        if(!renamed)previousLog="kept (renamed)";
        else{std::error_code copied;std::filesystem::copy_file(*path,previous,std::filesystem::copy_options::overwrite_existing,copied);
            previousLog=copied?"NOT kept: rename error "+std::to_string(renamed.value())+", copy error "+std::to_string(copied.value()):"kept (copied; rename error "+std::to_string(renamed.value())+")";}}}
    auto sink=std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(),true);
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("UFGNative",sink));spdlog::flush_on(spdlog::level::warn);spdlog::flush_every(std::chrono::seconds(3));
    SKSE::log::info("Haze log: previous session log UFGNative.previous.log {}",previousLog);
#ifdef HAZE_BUILD_AE17104
    if(!hazeRuntime::ae17104::verifyRequiredCalls())return false;
#endif
    hazePerkResetUI::init();
    SKSE::GetPapyrusInterface()->Register([](RE::BSScript::IVirtualMachine* vm){vm->RegisterFunction("Trace","Haze_Story",hazeStory::trace);vm->RegisterFunction("GetStoryStage","Haze_Story",hazeStory::getStage);vm->RegisterFunction("IsMigration","Haze_Story",hazeStory::isMigration);vm->RegisterFunction("CompleteIntro","Haze_Story",hazeStory::finish);vm->RegisterFunction("GiveIntroGift","Haze_Story",hazeStory::giveGift);vm->RegisterFunction("UnlockSilver","Haze_Story",hazeStory::unlock);vm->RegisterFunction("ApplySettings","UFGN_Settings",applyMCM);vm->RegisterFunction("IsThirdPersonAiming","UFGN_Settings",+[](RE::StaticFunctionTag*){return hazeADS::aimedWeapon.load(std::memory_order_acquire)!=0;});vm->RegisterFunction("BoltCrosshairAvailable","UFGN_Settings",boltShapeAvailable);vm->RegisterFunction("SetBoltCrosshairAppearance","UFGN_Settings",setBoltShape);vm->RegisterFunction("Status","UFGN_Settings",mcmStatus);vm->RegisterFunction("RecoverEquippedMagazine","UFGN_Settings",recoverEquippedMagazine);vm->RegisterFunction("RequestMarksmanshipMenu","UFGN_Settings",hazeSkill::requestMenu);vm->RegisterFunction("BeginPerkResetConfirmation","UFGN_Settings",hazePerkResetUI::begin);vm->RegisterFunction("PerkResetConfirmationStatus","UFGN_Settings",hazePerkResetUI::status);vm->RegisterFunction("ConsumePerkResetConfirmation","UFGN_Settings",hazePerkResetUI::consume);vm->RegisterFunction("CancelOwnedPerkResetConfirmation","UFGN_Settings",hazePerkResetUI::cancelTicket);vm->RegisterFunction("RequestPerkResetConfirmation","UFGN_Settings",hazePerkResetUI::request);vm->RegisterFunction("PerkResetConfirmationShown","UFGN_Settings",hazePerkResetUI::shown);vm->RegisterFunction("PerkResetConfirmationFailed","UFGN_Settings",hazePerkResetUI::wasFailed);vm->RegisterFunction("CancelPerkResetConfirmation","UFGN_Settings",hazePerkResetUI::cancel);vm->RegisterFunction("ConsumePerkResetConfirmationResult","UFGN_Settings",hazePerkResetUI::consumeResult);vm->RegisterFunction("MarksmanshipIntegrationStatus","UFGN_Settings",hazeSkill::integrationStatus);vm->RegisterFunction("CompatibilityStatus","UFGN_Settings",hazeCompat::status);vm->RegisterFunction("WriteReport","UFGN_Settings",mcmReport);vm->RegisterFunction("AuthorizeShot","UFGN_API",authorize);vm->RegisterFunction("FinishShot","UFGN_API",finish);return true;});
    auto serial=SKSE::GetSerializationInterface();serial->SetUniqueID(recordID);serial->SetSaveCallback(save);serial->SetLoadCallback(load);serial->SetRevertCallback(revert);
    hazeClassIcons::install();
    hazeAimLock::installCameraHook();
    SKSE::GetMessagingInterface()->RegisterListener(message);
    SKSE::GetMessagingInterface()->RegisterListener("CustomSkills",[](SKSE::MessagingInterface::Message* msg){hazeSkill::receiveInterface(msg);});
    SKSE::GetPapyrusInterface()->Register([](RE::BSScript::IVirtualMachine* vm){vm->RegisterFunction("Activate","HazeMarksmanshipNative",hazeSkill::request);vm->RegisterFunction("SetActivationVolumes","HazeMarksmanshipNative",hazeSkill::audio::setActivationVolumes);vm->RegisterFunction("SetSoundVolumes","HazeMarksmanshipNative",hazeSkill::audio::setSoundVolumes);vm->RegisterFunction("SetHUDStyles","HazeMarksmanshipNative",hazeSkillHUD::setStyles);vm->RegisterFunction("SetNotificationMode","HazeMarksmanshipNative",hazeSkill::setNotificationMode);return true;});
    vanillaAmmo::install();combat::install();ballistics::install();mcm::installDrawInput();mcm::installReloadFilter();hazeSkill::timeControl::install();installDeferredPosture();hazeAmmoDisplay::install();
    hazeADS::nativeZoom::install();
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_PlayerCharacter[0]};originalUpdate=table.write_vfunc(hazeRuntime::slot::actorUpdate,updateHook);
    SKSE::log::info("UFGNative 1.2.1 + optional Marksmanship integration loaded for Skyrim {}",hazeRuntime::label);return true;
}





// Bridge3 uses one centered path for every gun. Old special-3D compatibility
// DLLs cannot authorize it; retired exports stay callable and report disabled.
extern "C" __declspec(dllexport) unsigned HazeAimBridgeVersion(){return 3;}
extern "C" __declspec(dllexport) void HazeRegisterADSZoomController(ADSZoomController controller){adsZoomController.store(controller,std::memory_order_release);}
extern "C" __declspec(dllexport) float HazeADSZoomFactor(std::uint32_t weapon){return hazeADS::isAiming(weapon)?publishedADSZoom.load(std::memory_order_acquire):1.f;}

extern "C" __declspec(dllexport) unsigned HazeBoltAimWeapon(){return 0;}

extern "C" __declspec(dllexport) bool HazeIsThirdPersonAiming(std::uint32_t fullWeaponFormID){return hazeADS::isAiming(fullWeaponFormID);}
extern "C" __declspec(dllexport) unsigned HazeThirdPersonADSContextWeapon(){return hazeADS::contextWeapon.load(std::memory_order_acquire);}
// another mod drives the camera (SmoothCam owner or a non-Haze CINEMACAM borrower); the crosshair stands aside.
extern "C" __declspec(dllexport) bool HazeForeignCameraOwner(){return combat::foreignCamera();}
extern "C" __declspec(dllexport) unsigned HazeBoltFlightBridgeVersion(){return 0;}
extern "C" __declspec(dllexport) bool HazeUseProjectileBoltTrajectory(RE::Projectile*){return false;}
extern "C" __declspec(dllexport) unsigned HazeBoltTargetBridgeVersion(){return 0;}
// registered extra weapons and their profile local IDs, copied ONCE by the Camera
// patch outside its SmoothCam hooks. Those hooks replace SmoothCam private functions whose
// callers keep volatile registers alive; a hash lookup there crashed (test).
// r7: original Haze guns that exist in this load order (deleted/absent records are left out), so other
// Haze DLLs need no fixed copy of the gun list. Valid after kDataLoaded; returns 0 before the registry is built.
extern "C" __declspec(dllexport) std::uint32_t HazeOriginalWeapons(const RE::TESObjectWEAP** forms,std::uint32_t* locals,std::uint32_t capacity){
  std::uint32_t n=0;
  for(std::size_t i=0;i<hazeRegistry::originals;++i)if(hazeRegistry::originalForms[i]){if(n<capacity){if(forms)forms[n]=hazeRegistry::originalForms[i];if(locals)locals[n]=variants[i].id;}++n;}
  return std::min(n,capacity);
}
extern "C" __declspec(dllexport) std::uint32_t HazeRegisteredWeapons(const RE::TESObjectWEAP** forms,std::uint32_t* locals,std::uint32_t capacity){
    const auto n=static_cast<std::uint32_t>(hazeRegistry::extraCount);
    for(std::uint32_t i=0;i<n&&i<capacity;++i){if(forms)forms[i]=hazeRegistry::extraForms[i];if(locals)locals[i]=variants[hazeRegistry::extraProfiles[i]].id;}
    return n;
}
