cmake_minimum_required(VERSION 3.24)

project(HazeArsenal VERSION 0.27.1 LANGUAGES C CXX)

# pin a synchronous hit target across engine/death callbacks.
add_executable(HazeHitLifetimeTests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/hit_lifetime.cpp")
target_compile_features(HazeHitLifetimeTests PRIVATE cxx_std_23)
target_compile_options(HazeHitLifetimeTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeHitLifetimeTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../native/src")
add_test(NAME hit_lifetime COMMAND HazeHitLifetimeTests)

foreach(policy main_thread story_recovery akimbo akimbo_dual_fire reload_recovery gameplay_settings part_prices effects_volume akimbo_scene npc_gun_policy hit_order ini_cache)
 add_executable(Haze_${policy}_Tests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/${policy}.cpp")
 target_compile_features(Haze_${policy}_Tests PRIVATE cxx_std_23)
 target_compile_options(Haze_${policy}_Tests PRIVATE /utf-8 /UNDEBUG)
 target_include_directories(Haze_${policy}_Tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../native/src" "${CMAKE_CURRENT_SOURCE_DIR}/../shared")
 add_test(NAME ${policy} COMMAND Haze_${policy}_Tests)
endforeach()

# verified partial stock delivery and deferred refresh lifecycle.
foreach(policy merchant_supply merchant_refresh merchant_integration sight_calibration mod_policy_flags_z22y)
 add_executable(Haze_${policy}_Tests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/${policy}.cpp")
 target_compile_features(Haze_${policy}_Tests PRIVATE cxx_std_23)
 target_compile_options(Haze_${policy}_Tests PRIVATE /utf-8 /UNDEBUG)
 add_test(NAME ${policy} COMMAND Haze_${policy}_Tests)
endforeach()

# Maintenance regressions exercise the same policy headers used by the DLL.
add_executable(HazeProjectileCleanupTests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/projectile_cleanup.cpp")
target_compile_features(HazeProjectileCleanupTests PRIVATE cxx_std_23)
target_compile_options(HazeProjectileCleanupTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeProjectileCleanupTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/src")
add_test(NAME projectile_cleanup COMMAND HazeProjectileCleanupTests)
add_executable(HazeRefillOwnerTests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/refill_owner.cpp")
target_compile_features(HazeRefillOwnerTests PRIVATE cxx_std_23)
target_compile_options(HazeRefillOwnerTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeRefillOwnerTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/src")
add_test(NAME refill_owner COMMAND HazeRefillOwnerTests)
add_executable(HazeScopePolicyTests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/scope.cpp")
target_compile_features(HazeScopePolicyTests PRIVATE cxx_std_23)
target_compile_options(HazeScopePolicyTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeScopePolicyTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../native/src")
add_test(NAME scope_policy COMMAND HazeScopePolicyTests)

# The modification menu reads MCM Helper's whitespace-formatted key settings.
add_executable(HazeModMenuKeyTests "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/mod_menu_key.cpp")
target_compile_features(HazeModMenuKeyTests PRIVATE cxx_std_23)
target_compile_options(HazeModMenuKeyTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeModMenuKeyTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../native/src")
add_test(NAME mod_menu_key COMMAND HazeModMenuKeyTests)

set(BUILD_TESTS OFF CACHE BOOL "" FORCE)

set(HAZE_RUNTIME "1170" CACHE STRING "1170, 1597 or 17104")
set_property(CACHE HAZE_RUNTIME PROPERTY STRINGS 1170 1597 17104)
if(NOT HAZE_RUNTIME MATCHES "^(1170|1597|17104)$")
 message(FATAL_ERROR "Unsupported Haze runtime: ${HAZE_RUNTIME}")
endif()
if(HAZE_RUNTIME STREQUAL "1597")
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE OFF CACHE BOOL "" FORCE)
else()
set(ENABLE_SKYRIM_SE OFF CACHE BOOL "" FORCE)

set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
endif()

set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)

set(TOOLS "${CMAKE_CURRENT_SOURCE_DIR}/../../external" CACHE PATH "Build dependencies, see docs/BUILDING.md")
if(NOT EXISTS "${TOOLS}/CommonLibSSE-NG-ng/CMakeLists.txt")
 message(FATAL_ERROR "Dependencies missing in ${TOOLS}: see docs/BUILDING.md")
endif()

set(CMAKE_PREFIX_PATH "${TOOLS}/install")

set(RAPIDCSV_INCLUDE_DIRS "${TOOLS}/rapidcsv-8.84/src")

set(FETCHCONTENT_SOURCE_DIR_HDE64 "${TOOLS}/hde64")

add_subdirectory("${TOOLS}/CommonLibSSE-NG-ng" commonlib)

add_subdirectory("${TOOLS}/minhook" minhook)

set(MAIN "${CMAKE_CURRENT_SOURCE_DIR}/../native")

set(PATCH "${CMAKE_CURRENT_SOURCE_DIR}/../smoothcam")

add_library(UFGNative SHARED "${MAIN}/src/Plugin.cpp")
# Foreground-window validation uses the documented Win32 user32 API.
target_link_libraries(UFGNative PRIVATE user32)
option(HAZE_EXPERIMENTAL_TDM_PITCH "Enable optional TDM-driven third-person ADS pitch" ON)
if(HAZE_EXPERIMENTAL_TDM_PITCH)
 target_compile_definitions(UFGNative PRIVATE HAZE_EXPERIMENTAL_TDM_PITCH)
endif()
# test-only diagnostics (DiagLog.h hazeTestDiag). OFF = release builds; test packages pass ON.
option(HAZE_TEST_DIAG "Bounded test-only diagnostic logs (test packages only)" OFF)
if(HAZE_TEST_DIAG)
 target_compile_definitions(UFGNative PRIVATE HAZE_TEST_DIAG)
endif()
option(HAZE_SHOTGUN_TRACE "Bounded per-pellet diagnostics for a separate test package" OFF)
if(HAZE_SHOTGUN_TRACE)
 target_compile_definitions(UFGNative PRIVATE HAZE_SHOTGUN_TRACE)
endif()
if(HAZE_RUNTIME STREQUAL "1597")
 target_compile_definitions(UFGNative PRIVATE HAZE_BUILD_SE1597)
elseif(HAZE_RUNTIME STREQUAL "17104")
 target_compile_definitions(UFGNative PRIVATE HAZE_BUILD_AE17104)
endif()
set(haze_native_targets UFGNative)
# the 1.7.104 build also has the SmoothCam bridge (official SmoothCam 1.8.1 'AE' 1.7.99+ DLL profile).
add_library(HazeSmoothCamCrosshair SHARED "${PATCH}/src/Plugin.cpp")
list(APPEND haze_native_targets HazeSmoothCamCrosshair)
if(HAZE_RUNTIME STREQUAL "1597")
 target_compile_definitions(HazeSmoothCamCrosshair PRIVATE HAZE_BUILD_SE1597)
elseif(HAZE_RUNTIME STREQUAL "17104")
 target_compile_definitions(HazeSmoothCamCrosshair PRIVATE HAZE_BUILD_AE17104)
endif()

foreach(target IN LISTS haze_native_targets)

 target_link_libraries(${target} PRIVATE CommonLibSSE::CommonLibSSE minhook)

 target_precompile_headers(${target} PRIVATE <SKSE/Impl/PCH.h>)

 target_compile_features(${target} PRIVATE cxx_std_23)

 target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)

 target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)

endforeach()

add_executable(HazeLocationalExtraTests "${MAIN}/tests/locational_extra.cpp")
target_compile_features(HazeLocationalExtraTests PRIVATE cxx_std_23)
target_compile_options(HazeLocationalExtraTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeLocationalExtraTests PRIVATE "${MAIN}/src")
add_test(NAME locational_extra_equipment COMMAND HazeLocationalExtraTests)
# CIF expansion policy, equipment scan and hit-frame tests.
add_executable(HazeHitConditionTests "${MAIN}/tests/hit_conditions.cpp")
add_executable(HazeLocationalExpansionTests "${MAIN}/tests/locational_expansion.cpp")
add_executable(HazeEquipmentScanTests "${MAIN}/tests/equipment_scan.cpp")
add_executable(HazeHitScopeTests "${MAIN}/tests/hit_scope.cpp")
foreach(test HazeHitConditionTests HazeLocationalExpansionTests HazeEquipmentScanTests HazeHitScopeTests)
 target_compile_features(${test} PRIVATE cxx_std_23)
 target_compile_options(${test} PRIVATE /utf-8 /UNDEBUG /bigobj)
endforeach()
target_include_directories(HazeHitConditionTests PRIVATE "${MAIN}/src")
target_include_directories(HazeLocationalExpansionTests PRIVATE "${MAIN}/src")
target_include_directories(HazeEquipmentScanTests PRIVATE "${MAIN}/src")
# Test-only RE adapter first: Scope is compiled without CommonLibSSE.
target_include_directories(HazeHitScopeTests PRIVATE "${MAIN}/tests/stubs" "${MAIN}/src")
foreach(part wear flags stages once)
 add_test(NAME hit_conditions_${part} COMMAND HazeHitConditionTests ${part})
endforeach()
foreach(part classify equipment coefficients precedence)
 add_test(NAME locational_expansion_${part} COMMAND HazeLocationalExpansionTests ${part})
endforeach()
add_test(NAME equipment_scan COMMAND HazeEquipmentScanTests)
add_test(NAME hit_scope COMMAND HazeHitScopeTests)
# perk-driven body-hit add-on policy.
add_executable(HazeBodyEffectTests "${MAIN}/tests/body_effects.cpp")
target_compile_features(HazeBodyEffectTests PRIVATE cxx_std_23)
target_compile_options(HazeBodyEffectTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeBodyEffectTests PRIVATE "${MAIN}/src")
add_test(NAME body_effects COMMAND HazeBodyEffectTests)
add_executable(HazeBodyEffectRuntimeTests "${MAIN}/tests/body_effect_runtime.cpp")
target_compile_features(HazeBodyEffectRuntimeTests PRIVATE cxx_std_23)
target_compile_options(HazeBodyEffectRuntimeTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeBodyEffectRuntimeTests PRIVATE "${MAIN}/src")
add_test(NAME body_effect_runtime_lifetime COMMAND HazeBodyEffectRuntimeTests)
add_executable(HazeBodyPerkBridgeTests "${MAIN}/tests/body_perk_bridge.cpp")
target_compile_features(HazeBodyPerkBridgeTests PRIVATE cxx_std_23)
target_compile_options(HazeBodyPerkBridgeTests PRIVATE /utf-8 /UNDEBUG /bigobj)
target_include_directories(HazeBodyPerkBridgeTests PRIVATE "${MAIN}/tests/stubs" "${MAIN}/src")
add_test(NAME body_perk_bridge COMMAND HazeBodyPerkBridgeTests)
# keyword weapon registry policy.
add_executable(HazeWeaponRegistryTests "${MAIN}/tests/weapon_registry.cpp")
target_compile_features(HazeWeaponRegistryTests PRIVATE cxx_std_23)
target_compile_options(HazeWeaponRegistryTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeWeaponRegistryTests PRIVATE "${MAIN}/src")
add_test(NAME weapon_registry COMMAND HazeWeaponRegistryTests)
# weapon modification policy against the exported table.
add_executable(HazeModPolicyTests "${MAIN}/tests/mod_policy.cpp")
target_compile_features(HazeModPolicyTests PRIVATE cxx_std_23)
target_compile_options(HazeModPolicyTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeModPolicyTests PRIVATE "${MAIN}/src")
add_test(NAME mod_policy COMMAND HazeModPolicyTests "${CMAKE_CURRENT_SOURCE_DIR}/weapon_mods/output/HazeWeaponMods.txt")

add_executable(HazeModScopeTests "${MAIN}/tests/mod_scope.cpp")
target_compile_features(HazeModScopeTests PRIVATE cxx_std_23)
target_compile_options(HazeModScopeTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME mod_scope COMMAND HazeModScopeTests "${CMAKE_CURRENT_SOURCE_DIR}/weapon_mods/output/HazeWeaponMods.txt")

if(TARGET HazeSmoothCamCrosshair)
 target_link_libraries(HazeSmoothCamCrosshair PRIVATE bcrypt)
endif()

add_executable(ufg_core_tests "${MAIN}/tests/core.cpp")

target_include_directories(ufg_core_tests PRIVATE "${MAIN}/src")

target_compile_features(ufg_core_tests PRIVATE cxx_std_20)

target_compile_options(ufg_core_tests PRIVATE /utf-8 /UNDEBUG)

add_executable(HazeCrosshairPolicyTest "${PATCH}/tests/PolicyTest.cpp")

target_compile_features(HazeCrosshairPolicyTest PRIVATE cxx_std_20)

target_compile_definitions(HazeCrosshairPolicyTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)

enable_testing()

add_test(NAME magazine COMMAND ufg_core_tests)
add_executable(HazeShotgunPolicyTests "${MAIN}/tests/shotgun.cpp")
target_include_directories(HazeShotgunPolicyTests PRIVATE "${MAIN}/src")
target_compile_features(HazeShotgunPolicyTests PRIVATE cxx_std_20)
target_compile_options(HazeShotgunPolicyTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME shotgun_action_reload COMMAND HazeShotgunPolicyTests)
add_executable(HazeShotgunIntegrationTests "${MAIN}/tests/shotgun_integration.cpp")
target_include_directories(HazeShotgunIntegrationTests PRIVATE "${MAIN}/src")
target_compile_features(HazeShotgunIntegrationTests PRIVATE cxx_std_20)
target_compile_options(HazeShotgunIntegrationTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME shotgun_integration COMMAND HazeShotgunIntegrationTests)
add_executable(HazeShotgunFacingTests "${MAIN}/tests/shotgun_facing.cpp")
target_compile_features(HazeShotgunFacingTests PRIVATE cxx_std_20)
target_compile_options(HazeShotgunFacingTests PRIVATE /utf-8 /UNDEBUG)
target_compile_definitions(HazeShotgunFacingTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
add_test(NAME shotgun_facing_ownership COMMAND HazeShotgunFacingTests)
add_executable(HazeSessionTests "${MAIN}/tests/session.cpp")
target_compile_features(HazeSessionTests PRIVATE cxx_std_20)
add_test(NAME session_lifecycle COMMAND HazeSessionTests)

add_test(NAME crosshair COMMAND HazeCrosshairPolicyTest)

add_executable(HazeProcTests main_0221/proc_tests.cpp)

target_compile_features(HazeProcTests PRIVATE cxx_std_20)

target_compile_options(HazeProcTests PRIVATE /utf-8)

add_test(NAME HazeProcTests COMMAND HazeProcTests)

foreach(test HazeActorScanTests HazeActionHudTests)

 if(test STREQUAL "HazeActorScanTests")

  add_executable(${test} main_0221/actor_scan_tests.cpp)

 else()

  add_executable(${test} main_0221/hud_bridge_tests.cpp)

 endif()

 target_compile_features(${test} PRIVATE cxx_std_20)

 target_compile_options(${test} PRIVATE /utf-8)

 add_test(NAME ${test} COMMAND ${test})

endforeach()

add_executable(HazeOptimizationTests main_023/optimization_tests.cpp)

target_compile_features(HazeOptimizationTests PRIVATE cxx_std_20)

target_compile_options(HazeOptimizationTests PRIVATE /utf-8)

add_test(NAME HazeOptimizationTests COMMAND HazeOptimizationTests)

add_executable(HazeFeedbackTests main_0231/feedback_tests.cpp)

target_compile_features(HazeFeedbackTests PRIVATE cxx_std_20)

target_compile_options(HazeFeedbackTests PRIVATE /utf-8)

add_test(NAME HazeFeedbackTests COMMAND HazeFeedbackTests)

add_executable(HazeFireTimingTests main_0233/fire_timing_tests.cpp)

target_compile_features(HazeFireTimingTests PRIVATE cxx_std_20)

target_compile_options(HazeFireTimingTests PRIVATE /utf-8)

add_test(NAME HazeFireTimingTests COMMAND HazeFireTimingTests)

add_executable(HazeNativeFireTests main_0236/native_fire_tests.cpp)

target_compile_features(HazeNativeFireTests PRIVATE cxx_std_20)

target_compile_options(HazeNativeFireTests PRIVATE /utf-8)

add_test(NAME HazeNativeFireTests COMMAND HazeNativeFireTests)

add_executable(HazeShotAudioBridgeTests main_0239/shot_audio_tests.cpp)
target_compile_features(HazeShotAudioBridgeTests PRIVATE cxx_std_20)
target_compile_definitions(HazeShotAudioBridgeTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
add_test(NAME shot_audio_win64_abi COMMAND HazeShotAudioBridgeTests)

add_executable(HazeBoltGeometryTests "${PATCH}/tests/BoltGeometryTest.cpp")
target_compile_features(HazeBoltGeometryTests PRIVATE cxx_std_20)
target_compile_definitions(HazeBoltGeometryTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(HazeBoltGeometryTests PRIVATE d3d11)
add_test(NAME bolt_geometry_gpu_abi COMMAND HazeBoltGeometryTests)

add_executable(HazeNearRelayTests "${PATCH}/tests/NearRelayTest.cpp")
target_compile_features(HazeNearRelayTests PRIVATE cxx_std_20)
target_compile_definitions(HazeNearRelayTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
add_test(NAME bolt_near_relay COMMAND HazeNearRelayTests)

# optimized SmoothCam leaf callers retain volatile registers.
add_executable(HazeAimRelayExecutionTests "${PATCH}/tests/AimRelayExecutionTest.cpp")
target_compile_features(HazeAimRelayExecutionTests PRIVATE cxx_std_20)
target_compile_definitions(HazeAimRelayExecutionTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(HazeAimRelayExecutionTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME smoothcam_private_leaf_register_contract COMMAND HazeAimRelayExecutionTests)

add_executable(HazeMergedAmmoRepair "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/ammo_material_repair.cpp")
target_compile_features(HazeMergedAmmoRepair PRIVATE cxx_std_23)
add_test(NAME merged_AmmoRepair COMMAND HazeMergedAmmoRepair)

add_executable(HazeMergedInputStability "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/input_stability.cpp")
target_compile_features(HazeMergedInputStability PRIVATE cxx_std_23)
add_test(NAME merged_InputStability COMMAND HazeMergedInputStability)

add_executable(HazeMergedPerkReset "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/perk_reset_dialog.cpp")
target_compile_features(HazeMergedPerkReset PRIVATE cxx_std_23)
add_test(NAME merged_PerkReset COMMAND HazeMergedPerkReset)

add_executable(HazeMergedNotificationRouting "${CMAKE_CURRENT_SOURCE_DIR}/../native/tests/notification_routing.cpp")
target_compile_features(HazeMergedNotificationRouting PRIVATE cxx_std_23)
add_test(NAME merged_NotificationRouting COMMAND HazeMergedNotificationRouting)

add_executable(HazeMergedCriticalNotices "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/tests/critical_notices.cpp")
target_compile_features(HazeMergedCriticalNotices PRIVATE cxx_std_23)
add_test(NAME merged_CriticalNotices COMMAND HazeMergedCriticalNotices)

add_executable(HazeMergedMenuRequests "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/tests/menu_requests.cpp")
target_compile_features(HazeMergedMenuRequests PRIVATE cxx_std_23)
add_test(NAME merged_MenuRequests COMMAND HazeMergedMenuRequests)

add_executable(HazeMergedSneakDamage "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/tests/sneak_damage.cpp")
target_compile_features(HazeMergedSneakDamage PRIVATE cxx_std_23)
add_test(NAME merged_SneakDamage COMMAND HazeMergedSneakDamage)

add_executable(HazeShotgunPerkTests "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/tests/shotgun_perks.cpp")
target_compile_features(HazeShotgunPerkTests PRIVATE cxx_std_23)
add_test(NAME shotgun_perks COMMAND HazeShotgunPerkTests)

# the remaining Marksmanship perk tests (previously built only in task projects).
foreach(perk aim audio center_notices desperado feedback integration kills magazine merchant merchant_legacy policy powers xp_balance)
 add_executable(HazePerk_${perk} "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/tests/${perk}.cpp")
 target_compile_features(HazePerk_${perk} PRIVATE cxx_std_23)
 # Marksmanship headers first (its merchant header is now MarksmanshipMerchantPolicy.h, no name clash).
 target_include_directories(HazePerk_${perk} BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/src")
 target_include_directories(HazePerk_${perk} PRIVATE "${MAIN}/src" "${MAIN}/tests/stubs")
 add_test(NAME perk_${perk} COMMAND HazePerk_${perk})
endforeach()

get_directory_property(all_targets BUILDSYSTEM_TARGETS)
foreach(t ${all_targets})
 get_target_property(target_type ${t} TYPE)
 if(target_type STREQUAL "EXECUTABLE")
  target_compile_options(${t} PRIVATE /utf-8 /UNDEBUG)
  target_include_directories(${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship/src")
 endif()
endforeach()

add_executable(HazeRevolverCadenceTests "${MAIN}/tests/revolver_cadence.cpp")
target_compile_features(HazeRevolverCadenceTests PRIVATE cxx_std_20)
target_compile_options(HazeRevolverCadenceTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME revolver_and_semi_cadence COMMAND HazeRevolverCadenceTests)

add_executable(HazeCatalogExpansionTests ../native/tests/catalog_expansion.cpp)
target_compile_features(HazeCatalogExpansionTests PRIVATE cxx_std_23)
target_compile_options(HazeCatalogExpansionTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME catalog_expansion_save_migration COMMAND HazeCatalogExpansionTests)

add_executable(HazeADSGiftTests "${MAIN}/tests/ads_gift.cpp")
target_compile_features(HazeADSGiftTests PRIVATE cxx_std_20)
target_compile_options(HazeADSGiftTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME ads_gift_and_reload_cancellation COMMAND HazeADSGiftTests)

add_executable(HazeADSMovementTests "${MAIN}/tests/ads_movement.cpp")
target_compile_features(HazeADSMovementTests PRIVATE cxx_std_20)
target_compile_options(HazeADSMovementTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME ads_movement_composition COMMAND HazeADSMovementTests)

add_executable(HazeADSLootTests "${MAIN}/tests/ads_loot.cpp")
target_compile_features(HazeADSLootTests PRIVATE cxx_std_20)
target_compile_options(HazeADSLootTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME ads_loot_owner_lifecycle COMMAND HazeADSLootTests)

foreach(extra ads_fire_feedback4 ads_spread_profiles ads_ready_feedback5)
 add_executable(Haze_${extra}_Tests "${MAIN}/tests/${extra}.cpp")
 target_compile_features(Haze_${extra}_Tests PRIVATE cxx_std_23)
 target_compile_options(Haze_${extra}_Tests PRIVATE /utf-8 /UNDEBUG)
 add_test(NAME ${extra} COMMAND Haze_${extra}_Tests)
endforeach()

# upgrade item transaction and read-only workbench value regressions.
foreach(pair "HazeUpgradeKitTests;upgrade_kits" "HazeWorkbenchStatsTests;workbench_stats")
 list(GET pair 0 target)
 list(GET pair 1 source)
 add_executable(${target} "${MAIN}/tests/${source}.cpp")
 target_compile_features(${target} PRIVATE cxx_std_23)
 target_compile_options(${target} PRIVATE /utf-8 /UNDEBUG)
 add_test(NAME ${source} COMMAND ${target})
endforeach()

# distinct merchant stock and shared purchase-material bindings.
add_executable(HazeMerchantPartsTests "${MAIN}/tests/merchant_parts.cpp")
add_executable(HazePartInventoryTests "${MAIN}/tests/part_inventory.cpp")
foreach(target HazeMerchantPartsTests HazePartInventoryTests)
 target_compile_features(${target} PRIVATE cxx_std_23)
 target_compile_options(${target} PRIVATE /utf-8 /UNDEBUG)
endforeach()
add_test(NAME merchant_parts COMMAND HazeMerchantPartsTests)
# hit marker policy (one marker per shot, head from any pellet, MCM [HitMarker], kill window)
add_executable(HazeHitMarkerTests "${MAIN}/tests/hit_marker.cpp")
target_compile_features(HazeHitMarkerTests PRIVATE cxx_std_23)
target_compile_options(HazeHitMarkerTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME hit_marker COMMAND HazeHitMarkerTests)
# run-time gun value table (shipped file == compiled tables, overrides, rejection)
add_executable(HazeGunTableTests "${MAIN}/tests/gun_table.cpp")
target_compile_features(HazeGunTableTests PRIVATE cxx_std_23)
target_compile_options(HazeGunTableTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME gun_table COMMAND HazeGunTableTests "${CMAKE_CURRENT_SOURCE_DIR}/ads_settings/SKSE/Plugins/HazeGunTable.txt")
add_executable(HazePerkValueTableTests "${MAIN}/tests/perk_value_table.cpp")
target_compile_features(HazePerkValueTableTests PRIVATE cxx_std_23)
target_compile_options(HazePerkValueTableTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME perk_value_table COMMAND HazePerkValueTableTests "${CMAKE_CURRENT_SOURCE_DIR}/ads_settings/SKSE/Plugins/HazePerkValues.txt")
# B1: Papyrus fallback shot handshake (claim/revoke, race)
add_executable(HazeShotHandshakeTests "${MAIN}/tests/shot_handshake.cpp")
target_compile_features(HazeShotHandshakeTests PRIVATE cxx_std_23)
target_compile_options(HazeShotHandshakeTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME shot_handshake COMMAND HazeShotHandshakeTests)
# fallback shot transaction wired to the real consumers + graph generation gate
add_executable(HazeShotTransactionTests "${MAIN}/tests/shot_transaction.cpp")
target_compile_features(HazeShotTransactionTests PRIVATE cxx_std_23)
target_compile_options(HazeShotTransactionTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME shot_transaction COMMAND HazeShotTransactionTests)
# startup lock order source audit - no sink registration or PrismaUI view under the
# main lock in message(), and no Plugin event sink other than input that waits for the main lock in place.
add_executable(HazeStartupSinksAuditTests "${MAIN}/tests/startup_sinks_audit.cpp")
target_compile_features(HazeStartupSinksAuditTests PRIVATE cxx_std_23)
target_compile_options(HazeStartupSinksAuditTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME startup_sinks_audit COMMAND HazeStartupSinksAuditTests "${MAIN}/src")
add_test(NAME part_inventory COMMAND HazePartInventoryTests "${MAIN}/../project/weapon_mods/output/HazeWeaponMods.txt")

# H4: optional native text table.
add_executable(HazeTextTests "${MAIN}/tests/haze_text.cpp")
target_compile_features(HazeTextTests PRIVATE cxx_std_23)
target_compile_options(HazeTextTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME haze_text COMMAND HazeTextTests)

add_executable(HazeAdsViewTests "${MAIN}/tests/ads_view.cpp")
target_compile_features(HazeAdsViewTests PRIVATE cxx_std_23)
target_compile_options(HazeAdsViewTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeAdsViewTests PRIVATE "${MAIN}/src")
add_test(NAME ads_view COMMAND HazeAdsViewTests)

add_executable(HazeAdsViewInputTests "${MAIN}/tests/ads_view_input.cpp")
target_compile_features(HazeAdsViewInputTests PRIVATE cxx_std_23)
target_compile_options(HazeAdsViewInputTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeAdsViewInputTests PRIVATE "${MAIN}/src")
add_test(NAME ads_view_input COMMAND HazeAdsViewInputTests)

add_executable(HazePerspectiveReloadTests "${MAIN}/tests/perspective_reload.cpp")
target_compile_features(HazePerspectiveReloadTests PRIVATE cxx_std_23)
target_compile_options(HazePerspectiveReloadTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazePerspectiveReloadTests PRIVATE "${MAIN}/src")
add_test(NAME perspective_reload COMMAND HazePerspectiveReloadTests)

add_executable(HazeAdsPerspectiveTests "${MAIN}/tests/ads_perspective.cpp")
target_compile_features(HazeAdsPerspectiveTests PRIVATE cxx_std_23)
target_compile_options(HazeAdsPerspectiveTests PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazeAdsPerspectiveTests PRIVATE "${MAIN}/src")
add_test(NAME ads_perspective COMMAND HazeAdsPerspectiveTests)

# exercise the actual confirmation UI header against an isolated
# engine fixture. Stub headers belong only to this test, never either DLL.
add_executable(HazePerkResetUIIntegration "${MAIN}/tests/perk_reset_ui.cpp")
target_compile_features(HazePerkResetUIIntegration PRIVATE cxx_std_23)
target_compile_options(HazePerkResetUIIntegration PRIVATE /utf-8 /UNDEBUG)
target_include_directories(HazePerkResetUIIntegration PRIVATE "${MAIN}/tests/ui_stubs")
add_test(NAME perk_reset_ui COMMAND HazePerkResetUIIntegration)

# keep project headers as explicit object dependencies too.
# Localized MSVC /showIncludes output can be decoded with the wrong codepage
# by CMake/Ninja. Relying only on that scanner can silently reuse an old DLL
# after a header-only change. SDK dependencies stay with CommonLib's build;
# this conservative fallback covers only this project's translation units.
set(HAZE_PROJECT_HEADER_INPUTS)
set(HAZE_PROJECT_TRANSLATION_UNITS)
foreach(haze_dep_root "${MAIN}" "${PATCH}" "${CMAKE_CURRENT_SOURCE_DIR}/../shared"
                      "${CMAKE_CURRENT_SOURCE_DIR}/../marksmanship" "${CMAKE_CURRENT_SOURCE_DIR}")
 file(GLOB_RECURSE haze_dep_headers CONFIGURE_DEPENDS
      "${haze_dep_root}/*.h" "${haze_dep_root}/*.hpp" "${haze_dep_root}/*.inl")
 file(GLOB_RECURSE haze_dep_sources CONFIGURE_DEPENDS "${haze_dep_root}/*.cpp")
 list(APPEND HAZE_PROJECT_HEADER_INPUTS ${haze_dep_headers})
 list(APPEND HAZE_PROJECT_TRANSLATION_UNITS ${haze_dep_sources})
endforeach()
list(REMOVE_DUPLICATES HAZE_PROJECT_HEADER_INPUTS)
list(REMOVE_DUPLICATES HAZE_PROJECT_TRANSLATION_UNITS)
foreach(haze_translation_unit IN LISTS HAZE_PROJECT_TRANSLATION_UNITS)
 set_property(SOURCE "${haze_translation_unit}" APPEND PROPERTY OBJECT_DEPENDS "${HAZE_PROJECT_HEADER_INPUTS}")
endforeach()

# approved non-shotgun falloff and existing shotgun boundary preservation.
add_executable(HazeDistanceFalloffTests "${MAIN}/tests/distance_falloff.cpp")
target_compile_features(HazeDistanceFalloffTests PRIVATE cxx_std_23)
target_compile_options(HazeDistanceFalloffTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME distance_falloff COMMAND HazeDistanceFalloffTests)
add_executable(HazeIEDVisualTests "${MAIN}/tests/ied_visuals.cpp")
target_compile_features(HazeIEDVisualTests PRIVATE cxx_std_23)
target_compile_options(HazeIEDVisualTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME ied_visuals COMMAND HazeIEDVisualTests)

add_executable(HazeMagazineVisualTests "${MAIN}/tests/magazine_visual.cpp")
target_compile_features(HazeMagazineVisualTests PRIVATE cxx_std_23)
target_compile_options(HazeMagazineVisualTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME magazine_visual_sequence COMMAND HazeMagazineVisualTests)

add_executable(HazeMagazineDropTests "${MAIN}/tests/magazine_drop.cpp")
target_compile_features(HazeMagazineDropTests PRIVATE cxx_std_23)
target_compile_options(HazeMagazineDropTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME magazine_drop COMMAND HazeMagazineDropTests)

add_executable(HazeGunPackTests "${MAIN}/tests/gun_pack.cpp")
target_compile_features(HazeGunPackTests PRIVATE cxx_std_23)
target_compile_options(HazeGunPackTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME gun_pack COMMAND HazeGunPackTests)

# P5d: gun part motion player (candidate)
add_executable(HazePartMotionTests "${MAIN}/tests/part_motion.cpp")
target_compile_features(HazePartMotionTests PRIVATE cxx_std_23)
target_compile_options(HazePartMotionTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME part_motion COMMAND HazePartMotionTests)

add_executable(HazeCasingTests "${MAIN}/tests/casings.cpp")
target_compile_features(HazeCasingTests PRIVATE cxx_std_23)
target_compile_options(HazeCasingTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME casings COMMAND HazeCasingTests)

add_executable(HazeMinigunAudioTests "${MAIN}/tests/minigun_audio.cpp")
target_compile_features(HazeMinigunAudioTests PRIVATE cxx_std_23)
target_compile_options(HazeMinigunAudioTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME minigun_audio COMMAND HazeMinigunAudioTests)

add_executable(HazeCoreViewTests "${MAIN}/tests/core_view.cpp")
target_include_directories(HazeCoreViewTests PRIVATE "${MAIN}/src")
target_compile_features(HazeCoreViewTests PRIVATE cxx_std_23)
target_compile_options(HazeCoreViewTests PRIVATE /utf-8 /UNDEBUG)
add_test(NAME core_view COMMAND HazeCoreViewTests)

# Gun pack checker: runs the parser of the DLL on pack files outside the game (docs/GUN_PACKS.md).
add_executable(HazePackCheck "${CMAKE_CURRENT_SOURCE_DIR}/pack_check/pack_check.cpp")
target_compile_features(HazePackCheck PRIVATE cxx_std_23)
target_compile_options(HazePackCheck PRIVATE /utf-8 /EHsc)
target_include_directories(HazePackCheck PRIVATE "${MAIN}/src")
add_test(NAME example_pack COMMAND HazePackCheck "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/gun_pack/HazePack_Example.txt")
