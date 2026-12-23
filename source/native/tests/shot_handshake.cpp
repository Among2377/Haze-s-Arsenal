// B1: Papyrus fallback shot handshake (main thread checks first, the VM only claims the armed token).
#include "../src/ShotHandshake.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
using ufg::ShotHandshake;
using S = ShotHandshake::Settle;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
int main() {
    std::uint32_t t = 0;
    ShotHandshake h;
    check(!h.claim(7) && h.settle(7, false, [] { return true; }, false, t) == S::idle, "idle: nothing armed, nothing to claim");
    // Normal fallback shot: armed, claimed by the VM once, committed on the main thread.
    h.arm(7);
    check(h.settle(7, false, [] { return true; }, false, t) == S::waiting, "armed and still valid: keep waiting");
    check(!h.claim(8) && h.claim(7) && !h.claim(7), "VM claims only the armed token, once");
    check(h.settle(7, false, [] { return true; }, false, t) == S::commit && t == 7, "claim -> commit");
    check(h.settle(7, true, [] { return true; }, false, t) == S::idle, "settled: idle again");
    // Shot became invalid before the VM asked: revoked, the VM is then refused.
    h.arm(9);
    check(h.settle(9, false, [] { return false; }, false, t) == S::revoked && !h.claim(9), "invalid -> revoked, later claim refused");
    // Completion without any claim (script never asked): final settle revokes -> not fired.
    h.arm(10);
    check(h.settle(10, false, [] { return true; }, true, t) == S::revoked, "final without claim -> revoked");
    // Claimed but the magazine already moved on (cancelled/other token): stale, nothing applied.
    h.arm(11); h.claim(11);
    check(h.settle(12, false, [] { return true; }, false, t) == S::stale, "claim for an old token -> stale");
    h.arm(13); h.claim(13);
    check(h.settle(13, true, [] { return true; }, true, t) == S::stale, "claim for an already authorized shot -> stale");
    // Token 0 is never valid.
    h.arm(0);
    check(!h.claim(0), "token 0 never claimable");
    // Race: VM claims while the main thread tries to revoke. Exactly one side wins, every time.
    for (int i = 0; i < 2000; ++i) {
        ShotHandshake r; r.arm(42); bool claimed = false; S outcome = S::idle; std::uint32_t tok = 0;
        std::thread vm([&] { claimed = r.claim(42); });
        std::thread main([&] { outcome = r.settle(42, false, [] { return false; }, true, tok); });
        vm.join(); main.join();
        check((claimed && outcome == S::commit) || (!claimed && outcome == S::revoked), "claim/revoke race: one winner, consistent");
    }
    std::printf("%d shot handshake checks passed\n", checks);
}
