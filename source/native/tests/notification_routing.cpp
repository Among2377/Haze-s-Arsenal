#include "../src/NotificationRoutingPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

static unsigned checks = 0;
static void check(bool value, const char* message) {
    ++checks;
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
int main() {
    using ufg::NotificationSourceRange;
    using ufg::routeALDHeadshotNotification;
    constexpr NotificationSourceRange ald{0x100000, 0x20000};
    check(ald.valid(), "cached module range valid");
    check(ald.contains(ald.base), "first image byte included");
    check(ald.contains(ald.base + ald.bytes - 1), "last image byte included");
    check(!ald.contains(ald.base - 1), "before ALD excluded");
    check(!ald.contains(ald.base + ald.bytes), "end address excluded");
    check(!NotificationSourceRange{}.valid(), "missing module excluded");
    check(!NotificationSourceRange{0, 10}.valid(), "null base excluded");
    check(!NotificationSourceRange{10, 0}.valid(), "empty image excluded");
    check(!NotificationSourceRange{UINTPTR_MAX - 4, 8}.valid(), "overflow image excluded");
    check(!NotificationSourceRange{UINTPTR_MAX - 4, 8}.contains(UINTPTR_MAX), "overflow cannot match caller");
    check(routeALDHeadshotNotification(true, ald, ald.base + 0x1588B, "헤드샷!"), "installed ALD outgoing head redirects");
    check(!routeALDHeadshotNotification(false, ald, ald.base + 0x1588B, "헤드샷!"), "no Haze ALD patch forwards");
    check(!routeALDHeadshotNotification(true, {}, ald.base + 0x1588B, "헤드샷!"), "no ALD module forwards");
    check(!routeALDHeadshotNotification(true, ald, 0x200000, "헤드샷!"), "foreign same text forwards");
    check(!routeALDHeadshotNotification(true, ald, ald.base, nullptr), "null text forwards");
    for (const char* message : {"", "Headshot!", "헤드샷", "헤드샷!!", "헤드샷! by Bandit",
                               "Arrow hits NPC Head [Head]", "치명타!", "특수능력이 발동되었습니다."})
        check(!routeALDHeadshotNotification(true, ald, ald.base, message), "only exact Korean head text redirects");
    // An irrelevant message pointer must not be inspected before source guards.
    const auto unreadable = reinterpret_cast<const char*>(1);
    check(!routeALDHeadshotNotification(false, ald, ald.base, unreadable), "disabled path never reads text");
    check(!routeALDHeadshotNotification(true, ald, 0, unreadable), "foreign path never reads text");
    const std::string longNotice = std::string("헤드샷!") + std::string(100000, '!');
    check(!routeALDHeadshotNotification(true, ald, ald.base, longNotice.c_str()), "long prefix does not masquerade as head");
    for (const char* message : {"헤드샷! [ALD: 머리·중갑 규칙 통과 / 1.60배]",
                               "헤드샷! [ALD: 머리·경갑 규칙 통과 / 1.75배]",
                               "헤드샷! [ALD: 머리 규칙 통과 / 2.00배]"}) {
        check(routeALDHeadshotNotification(true, ald, ald.base + 0x1588B, message), "shipped sniper diagnostic head routes");
        check(!routeALDHeadshotNotification(false, ald, ald.base + 0x1588B, message), "diagnostic also needs active Haze ALD");
        check(!routeALDHeadshotNotification(true, ald, ald.base + ald.bytes, message), "diagnostic from foreign module forwards");
        const std::string exact = message;
        check(!routeALDHeadshotNotification(true, ald, ald.base, exact.substr(0, exact.size() - 1).c_str()), "truncated diagnostic forwards");
        check(!routeALDHeadshotNotification(true, ald, ald.base, (exact + " by Bandit").c_str()), "diagnostic suffix forwards");
    }
    for (const char* message : {"ALD: 몸통 규칙 통과 / 1.30배", "ALD: 목·몸통 대체 규칙 통과 / 1.30배",
                               "헤드샷! [ALD: 머리 규칙 통과 / 99.00배]", "헤드샷! [ALD:",
                               "헤드샷! [ALD: 머리 규칙 통과 / 2.00배] ", "Arrow hits NPC Head [Head]"})
        check(!routeALDHeadshotNotification(true, ald, ald.base, message), "body/node/arbitrary prefix diagnostic forwards");
    for (std::uintptr_t address : {ald.base - 1, ald.base, ald.base + 1, ald.base + ald.bytes - 1, ald.base + ald.bytes})
        check(routeALDHeadshotNotification(true, ald, address, "헤드샷!") == ald.contains(address), "routing respects exact image bounds");
    std::cout << "PASS: " << checks << " ALD notification source/text routing checks\n";
}
