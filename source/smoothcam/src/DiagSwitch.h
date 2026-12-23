#pragma once
// this DLL's diagnostic sample lines follow the same MCM switch as
// UFGNative ([Diagnostics] bLogs, 모드 기본 설정 > 진단 로그 기록, default off). Read from the MCM defaults, then the saved
// settings, at most every 5 s and only when a sample line is due (a few dozen per session).
#include <SKSE/SKSE.h>
#include <atomic>
#include <filesystem>
namespace hazeScDiag {
inline bool on() {
    static std::atomic<unsigned long long> next{0}; static std::atomic_bool value{false};
    const auto now = GetTickCount64();
    if (now >= next.load(std::memory_order_relaxed)) {
        next.store(now + 5000, std::memory_order_relaxed);
        int v = 0;
        for (const char* path : {"Data/MCM/Config/Haze_Arsenal/settings.ini", "Data/MCM/Settings/Haze_Arsenal.ini"})
            v = static_cast<int>(GetPrivateProfileIntW(L"Diagnostics", L"bLogs", v, std::filesystem::absolute(path).c_str()));
        value.store(v != 0, std::memory_order_relaxed);
    }
    return value.load(std::memory_order_relaxed);
}
}
#define HAZE_SC_DIAG_INFO(...) (hazeScDiag::on() ? static_cast<void>(SKSE::log::info(__VA_ARGS__)) : static_cast<void>(0))
