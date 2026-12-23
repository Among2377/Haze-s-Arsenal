#pragma once
#include <atomic>
// test-only diagnostics (bounded measurement logs used while developing 0.99.9). CMake option
// HAZE_TEST_DIAG (default OFF for release builds; test packages build with ON). A constexpr flag, so release builds drop
// the statements and their bookkeeping entirely. Startup / status lines, warnings and errors are never behind it.
#ifdef HAZE_TEST_DIAG
inline constexpr bool hazeTestDiag = true;
#else
inline constexpr bool hazeTestDiag = false;
#endif
// 1.0 (plan 12-15 "남은 구현사항 다 진행"): the bounded diagnostic logs follow the MCM switch
// [Diagnostics] bLogs (모드 기본 설정 > 진단 로그 기록, default off) in every build. hazeTestDiag above now marks only the test-build
// features (test NPC command, Aim Diagnostics file switch, flashlight trial A) - never shipped in a release.
namespace hazeDiag { inline std::atomic_bool logs{false}; }
inline bool hazeDiagOn() { return hazeDiag::logs.load(std::memory_order_relaxed); }
// an info line that only helps diagnosis (per event, per
// shot / reload / graph event, per load entry, bounded first-N samples). Written only while the switch is on; the arguments are
// not evaluated otherwise. Kept as SKSE::log::info: startup / install / data-load summaries, settings applied, save-load
// migrations, story progress, the user-requested status report; warnings and errors always.
#define HAZE_DIAG_INFO(...) (hazeDiagOn() ? static_cast<void>(SKSE::log::info(__VA_ARGS__)) : static_cast<void>(0))
