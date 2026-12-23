#pragma once
#include "../../shared/HazeText.h"
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace ufg {
struct NotificationSourceRange {
    std::uintptr_t base = 0;
    std::size_t bytes = 0;
    constexpr bool valid() const noexcept {
        return base != 0 && bytes != 0 && bytes <= UINTPTR_MAX - base;
    }
    constexpr bool contains(std::uintptr_t address) const noexcept {
        return valid() && address >= base && address - base < bytes;
    }
};

inline constexpr std::string_view headshotNotificationText = "헤드샷!";
// The shipped RulePass test INI changes only ordinary sniper head messages.
// Recognize those three complete known strings, never an arbitrary prefix or
// body/node diagnostic. Caller and active Haze ALD guards still precede reads.
inline constexpr std::string_view headshotNotificationTexts[] = {
    headshotNotificationText,
    "헤드샷! [ALD: 머리·중갑 규칙 통과 / 1.60배]",
    "헤드샷! [ALD: 머리·경갑 규칙 통과 / 1.75배]",
    "헤드샷! [ALD: 머리 규칙 통과 / 2.00배]"
};
// This API receives a null-terminated notification. Compare just this short
// text and its terminator, without scanning/allocating for foreign messages.
inline bool exactHeadshotNotification(const char* text) noexcept {
    if (!text) return false;
    for (auto expected : headshotNotificationTexts) {
        bool matches = true;
        for (std::size_t i = 0; i < expected.size(); ++i) {
            if (text[i] != expected[i]) { matches = false; break; }
        }
        if (matches && text[expected.size()] == '\0') return true;
    }
    return false;
}
inline bool routeALDHeadshotNotification(bool patchActive, NotificationSourceRange source,
                                        std::uintptr_t caller, const char* text) noexcept {
    // Source guards precede even reading the message. Diagnostic/other Skyrim
    // messages, callers and absent ALD are forwarded to their original path.
    return patchActive && source.contains(caller) && exactHeadshotNotification(text);
}
}
