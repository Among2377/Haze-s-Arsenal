// the Papyrus fallback shot as one transaction, wired to the
// real consumers (ShotHandshake, Magazine, playerLaunchAllowed via launchEligible, ModMagazine reset/selectOwner, the
// saved view, the graph generation and equip session gates). Plugin's engine-bound steps are written out as the same
// calls Plugin makes (PreLoadGame, cancel/settleArmed, commitAuthorization, save record).
// the empty pump's stroke through save/load and owner switch to the next live shot.
// the Quick Draw refill readies a pump shotgun (owed stroke skipped).
#include "../src/ShotHandshake.h"
#include "../src/ShotTransaction.h"
#include "../src/ShotSave.h"
#include "../src/GraphEpoch.h"
#include "../src/Magazine.h"
#include "../src/ModMagazine.h"
#include "../src/ShotgunCatalog.h"
#include "../src/ShotgunFeedPolicy.h"
#include "../src/HudModel.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <thread>
using namespace ufg;
static int checks = 0;
static void check(bool ok, const char* what = "step") { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
static ShotReceipt receiptFor(std::uint32_t token, std::uint32_t gun, std::uint32_t ammo) {
    ShotReceipt r{}; r.token = token; r.weapon = gun; r.ammo = ammo; r.expected = 8; r.mismatch = false; r.launches = 0; return r;
}
// The SavedV3 fields Serialization writes and the restore it does (capacity/allowance set first, as Plugin does).
struct Record { int loaded; std::uint32_t sequence, shots; bool fault, needsCycle, cycleBlocked; };
static Record record(const Magazine& m) { return {m.loaded, m.sequence, m.shots, m.fault, m.needsCycle, m.cycleBlocked}; }
static Magazine restored(const Record& r, int capacity, int allowance) {
    Magazine m; m.capacity = capacity; m.overflowLimit = allowance; m.restore(r.loaded, r.sequence, r.shots, r.fault, r.needsCycle, r.cycleBlocked); return m;
}
int main() {
    constexpr std::uint32_t gun = 0x101B, ammo = 0x2810;
    // --- C11-F01: prepare -> VM claim -> Fire (launch) BEFORE the main thread settles ---
    {
        constexpr std::uint64_t session = 77;
        Magazine mag; mag.capacity = 7; mag.loaded = 2;
        ShotHandshake hs; ShotTransaction tx;
        const auto token = mag.request(10, .5);
        check(token != 0, "shot requested");
        tx.publish({token, gun, ammo, session, true, mag.loaded - 1});  // prepareAuthorization
        hs.arm(token);
        check(!launchEligible(tx.read(), session, gun, ammo, receiptFor(token, gun, ammo)), "not launchable before the claim");
        check(hs.claim(token)); tx.markClaimed(token);                   // VM AuthorizeShot
        const auto at = tx.read();
        check(launchEligible(at, session, gun, ammo, receiptFor(token, gun, ammo)), "VM launch before settle: shotgun gate allows");
        check(roundsAfterLaunch(at, session) == 1 && mag.loaded == 2, "VM launch before settle: rounds-after = 1 (magazine not yet committed)");
        check(!launchEligible(at, session, gun + 1, ammo, receiptFor(token, gun + 1, ammo)) && !launchEligible(at, session, gun, ammo + 1, receiptFor(token, gun, ammo + 1)),
              "another weapon/ammo is not this transaction");
        std::uint32_t t = 0;                                             // main settle
        check(hs.settle(mag.pending, mag.authorized, [] { return true; }, false, t) == ShotHandshake::Settle::commit && mag.authorize(t), "settle commits");
        check(mag.loaded == roundsAfterLaunch(tx.read(), session), "after settle the magazine equals the launch-time snapshot");
        check(mag.finish(token, 1) && (tx.retire(token), tx.read().token == 0), "finish retires the transaction");
        check(roundsAfterLaunch(tx.read(), session) == -1, "no transaction: rounds-after unknown");
    }
    // --- native path: commit marks the transaction before the synchronous launch ---
    {
        Magazine mag; mag.capacity = 30; mag.loaded = 30; ShotTransaction tx;
        const auto token = mag.request(30, .1);
        tx.publish({token, gun, ammo, 5, true, mag.loaded - 1});
        check(mag.authorize(token)); tx.markClaimed(token);
        check(launchEligible(tx.read(), 5, gun, ammo, receiptFor(token, gun, ammo)) && roundsAfterLaunch(tx.read(), 5) == mag.loaded, "native: gate and count agree with the magazine");
    }
    // --- C11-F01: a revoked (unclaimed) shot never becomes launchable ---
    {
        Magazine mag; mag.capacity = 7; mag.loaded = 3; ShotHandshake hs; ShotTransaction tx;
        const auto token = mag.request(10, .5);
        tx.publish({token, gun, ammo, 1, true, mag.loaded - 1}); hs.arm(token);
        std::uint32_t t = 0;
        check(hs.settle(mag.pending, mag.authorized, [] { return false; }, false, t) == ShotHandshake::Settle::revoked, "invalid shot revoked");
        check(!hs.claim(token) && !launchEligible(tx.read(), 1, gun, ammo, receiptFor(token, gun, ammo)), "revoked: VM refused, not launchable");
    }
    // --- C12-F01: PreLoadGame / session boundary ---
    {
        std::uint64_t fireSession = 77; bool sessionActive = true;
        auto published = [&] { return sessionActive ? fireSession : 0; };   // Plugin publishSession()
        auto preLoadGame = [&](Magazine& mag, ShotHandshake& hs, ShotTransaction& tx) {   // PapyrusMessages kPreLoadGame
            ++fireSession; sessionActive = false;                          // session=false; publishSession();
            mag.cancel(); std::uint32_t t = 0;                             // cancel("loading") -> settleArmed(true)
            if (hs.settle(mag.pending, mag.authorized, [] { return true; }, true, t) == ShotHandshake::Settle::commit && mag.authorize(t)) tx.markClaimed(t);
            mag.invalidateUnstarted();
            tx.clear();                                                    // C-13: shotTx.clear() at the end of PreLoadGame
        };
        {   // claimed, not launched yet
            Magazine mag; mag.capacity = 7; mag.loaded = 3; ShotHandshake hs; ShotTransaction tx;
            const auto token = mag.request(100, .1); const auto receipt = receiptFor(token, gun, ammo);
            tx.publish({token, gun, ammo, published(), true, mag.loaded - 1}); hs.arm(token); check(hs.claim(token)); tx.markClaimed(token);
            preLoadGame(mag, hs, tx);
            hazeShotgun::PlayerLaunchLease lease;
            const auto s = tx.read();
            check(!lease.claim(s.session, gun, s.token, launchEligible(s, published(), gun, ammo, receipt)), "PreLoadGame: a claimed shot not yet launched is no longer launchable");
            check(roundsAfterLaunch(s, published()) == -1, "PreLoadGame: no rounds-after snapshot");
        }
        {   // claimed and launched before PreLoadGame: the launch happened once; nothing can launch it again afterwards
            fireSession = 80; sessionActive = true;
            Magazine mag; mag.capacity = 7; mag.loaded = 3; ShotHandshake hs; ShotTransaction tx; hazeShotgun::PlayerLaunchLease lease;
            const auto token = mag.request(100, .1); auto receipt = receiptFor(token, gun, ammo);
            tx.publish({token, gun, ammo, published(), true, mag.loaded - 1}); hs.arm(token); check(hs.claim(token)); tx.markClaimed(token);
            check(lease.claim(tx.read().session, gun, token, launchEligible(tx.read(), published(), gun, ammo, receipt)), "launched before the boundary");
            for (int i = 0; i < 8; ++i) receipt.observe(gun, ammo);
            preLoadGame(mag, hs, tx);
            const auto s = tx.read();
            check(!lease.claim(s.session, gun, token, launchEligible(s, published(), gun, ammo, receipt)), "after PreLoadGame a late gate call is refused");
        }
        {   // defence in depth: a snapshot that was NOT cleared still never matches another session
            fireSession = 90; sessionActive = true;
            ShotTransaction tx; const std::uint32_t token = 4321;
            tx.publish({token, gun, ammo, published(), true, 2}); tx.markClaimed(token);
            const auto receipt = receiptFor(token, gun, ammo);
            check(launchEligible(tx.read(), published(), gun, ammo, receipt), "same session: launchable");
            sessionActive = false;                                          // PreLoadGame / revert / failed startup
            check(!launchEligible(tx.read(), published(), gun, ammo, receipt) && roundsAfterLaunch(tx.read(), published()) == -1, "no active session: refused");
            ++fireSession; sessionActive = true;                            // the next session starts
            check(!launchEligible(tx.read(), published(), gun, ammo, receipt) && roundsAfterLaunch(tx.read(), published()) == -1, "old session's snapshot refused in the new session");
            ShotTransaction fresh; fresh.publish({token + 1, gun, ammo, published(), true, 1}); fresh.markClaimed(token + 1);
            check(launchEligible(fresh.read(), published(), gun, ammo, receiptFor(token + 1, gun, ammo)), "positive control: a shot of the new session is launchable");
        }
    }
    // --- C11-F02: destructive change after a VM claim must settle first ---
    {
        Magazine mag; mag.capacity = 7; mag.loaded = 3; ShotHandshake hs;
        const auto token = mag.request(10, .5); hs.arm(token); check(hs.claim(token));
        Magazine wrong = mag; check(hazeMods::resetForChangedParts(wrong, 7) && wrong.pending == 0, "control: reset before settle erases the claimed shot");
        std::uint32_t t = 0;
        check(hs.settle(mag.pending, mag.authorized, [] { return true; }, true, t) == ShotHandshake::Settle::commit && mag.authorize(t), "settle before the change commits the claim");
        check(!hazeMods::resetForChangedParts(mag, 7) && mag.pending == token && mag.authorized, "reset refused while the claimed shot is in flight");
    }
    {
        Magazine mag; mag.capacity = 7; mag.loaded = 3; ShotHandshake hs;
        const auto token = mag.request(10, .5); hs.arm(token);            // armed, not claimed
        std::uint32_t t = 0;
        check(hs.settle(mag.pending, mag.authorized, [] { return true; }, true, t) == ShotHandshake::Settle::revoked, "unclaimed shot revoked before the change");
        mag.invalidateUnstarted();
        check(!hs.claim(token) && hazeMods::resetForChangedParts(mag, 7), "then the change proceeds and the VM can no longer fire it");
    }
    // --- C12-F02: a save before the shot's completion records it as completed (ShotSave.h savedView) ---
    {   // pump: the obligation finishChecked adds after a fired shell
        Magazine mag; mag.capacity = 7; mag.loaded = 3; const auto token = mag.request(100, .1); check(mag.authorize(token));
        const auto plain = record(mag);
        check(plain.loaded == 2 && !plain.needsCycle && restored(plain, 7, 0).request(100, .1) != 0, "control: recording the live magazine loses the pump obligation");
        const auto view = savedView(mag, CycleAction::pump);
        check(view.loaded == 2 && view.needsCycle && !view.cycleBlocked && view.pending == 0 && view.shots == mag.shots + 1, "pump: saved as completed, pump required");
        auto back = restored(record(view), 7, 0);
        check(back.needsCycle && back.request(100, .1) == 0, "pump: after restore the next shot needs the pump");
        check(mag.pending == token && mag.authorized && !mag.needsCycle, "the live magazine is untouched");
    }
    {   // bolt: rounds remain -> cycle; last round -> none (same rule as finishChecked)
        Magazine a; a.capacity = 5; a.loaded = 3; check(a.authorize(a.request(100, .1)));
        check(savedView(a, CycleAction::bolt).needsCycle, "bolt with rounds left: cycle required");
        Magazine b; b.capacity = 5; b.loaded = 1; check(b.authorize(b.request(100, .1)));
        check(!savedView(b, CycleAction::bolt).needsCycle && savedView(b, CycleAction::bolt).loaded == 0, "bolt last round: nothing to cycle");
        Magazine c; c.capacity = 30; c.loaded = 30; check(c.authorize(c.request(100, .1)));
        const auto v = savedView(c, CycleAction::none);
        check(v.loaded == 29 && !v.needsCycle && v.pending == 0, "automatic: only the completion itself");
    }
    {   // overflow: unequip deferred the trim; the saved view applies it (shared non-default slot and modified instance)
        Magazine mag; mag.capacity = 7; mag.overflowLimit = 3; mag.loaded = 10;
        const auto token = mag.request(100, .1); check(mag.authorize(token)); mag.unequip();
        check(mag.discardOverflowOnFinish && mag.loaded == 9, "unequip during the shot defers the trim");
        const auto plain = record(mag);
        std::array<Magazine, 2> bank{}; bank[1] = restored(plain, 7, 3); Magazine active; active.capacity = 7;
        std::size_t index = 0; std::uint32_t owner = 0; Magazine unused;
        check(hazeMods::selectOwner(active, bank, index, owner, 1, 0, 7, [&](std::uint32_t) -> Magazine& { return unused; }) && active.loaded == 9,
              "control: recording the live magazine keeps 9 rounds in a 7-round slot");
        const auto view = savedView(mag, CycleAction::none);
        check(view.loaded == 7 && !view.discardOverflowOnFinish, "saved view applies the deferred trim");
        bank[1] = restored(record(view), 7, 3); active = Magazine{}; active.capacity = 7; index = 0; owner = 0;
        check(hazeMods::selectOwner(active, bank, index, owner, 1, 0, 7, [&](std::uint32_t) -> Magazine& { return unused; }) && active.loaded == 7,
              "shared slot re-selected after restore: 7");
        Magazine instance = restored(record(view), 7, 3); Magazine current; current.capacity = 30; std::size_t slot = 0; std::uint32_t id = 0;
        check(hazeMods::selectOwner(current, bank, slot, id, 1, 5, 7, [&](std::uint32_t) -> Magazine& { return instance; }) && current.loaded == 7,
              "modified instance re-selected after restore: 7");
    }
    {   // not fired / nothing in flight: recorded as is (restore drops an unclaimed pending shot; nothing is refunded)
        Magazine armed; armed.capacity = 7; armed.loaded = 4; armed.request(100, .1);
        const auto v = savedView(armed, CycleAction::pump);
        check(v.loaded == 4 && !v.needsCycle && restored(record(v), 7, 0).loaded == 4, "unauthorized pending shot: loaded kept, no obligation");
        Magazine idle; idle.capacity = 7; idle.loaded = 5; idle.needsCycle = true;
        const auto w = savedView(idle, CycleAction::pump);
        check(w.loaded == 5 && w.needsCycle && w.shots == idle.shots, "no shot in flight: unchanged");
    }
    // --- C13-O01: an empty pump keeps the stroke it owes across load and owner switch ---
    {
        namespace sg = hazeShotgun;
        constexpr unsigned rem870 = 0x101B, l118 = 0x1005;   // pump, bolt
        check(sg::isPump(rem870) && !sg::isPump(l118), "pump and bolt rows");
        const auto spec = sg::specification(rem870);
        const sg::Context ctx{2, gun, sg::View::FirstPerson, true};
        auto noStore = [](std::uint32_t) -> Magazine& { static Magazine unused; return unused; };
        Magazine live; live.capacity = 7; live.loaded = 1;
        const auto token = live.request(10, .1); check(live.authorize(token), "final shell authorized");
        const auto saved = savedView(live, CycleAction::pump);
        check(saved.loaded == 0 && saved.needsCycle && !saved.cycleBlocked, "saved: empty tube, stroke owed");
        // Serialization load: restore with the bolt-only flag, then the existing explicit pump override
        auto sharedLoad = [](const Magazine& s) {
            std::array<Magazine, 2> bank{}; bank[1].capacity = 7;
            bank[1].restore(s.loaded, s.sequence, s.shots, s.fault, false, s.cycleBlocked);
            bank[1].needsCycle = s.needsCycle; bank[1].cycleBlocked = bank[1].needsCycle && s.cycleBlocked;
            return bank;
        };
        {
            auto bank = sharedLoad(saved); Magazine cur; std::size_t at = 0; std::uint32_t id = 0;
            check(hazeMods::selectOwner(cur, bank, at, id, 1, 0, 7, noStore) && cur.loaded == 0 && !cur.needsCycle,
                  "control: the C-13 call (no pump flag) drops the stroke on the first selection after load");
        }
        auto bank = sharedLoad(saved); Magazine cur; std::size_t at = 0; std::uint32_t id = 0;
        check(hazeMods::selectOwner(cur, bank, at, id, 1, 0, 7, noStore, sg::isPump(rem870)), "shared pump selected");
        check(cur.loaded == 0 && cur.needsCycle && !cur.cycleBlocked, "shared: stroke kept with an empty tube");
        sg::PumpState pump; pump.restore(sg::ActionType::Pump, cur.needsCycle, ctx);   // syncWeapon after selectOwner
        check(pump.required() && cur.request(10, .1) == 0, "pump required; the empty gun still cannot fire");
        check(hudStatus(cur.loaded, 10, true, false, false, cur.needsCycle) == HudStatus::empty, "HUD still shows empty");
        // the empty stroke runs as after a live final shell: startReload cycle gate, pump proof, tryCompleteReload
        check(!(cur.fault || cur.pending || cur.reloading || !cur.needsCycle), "startReload cycle gate open");
        const auto stroke = pump.begin(ctx); check(stroke.generation != 0 && pump.complete(stroke, ctx), "empty stroke proved");
        cur.needsCycle = cur.cycleBlocked = false; cur.cancel(); cur.needsCycle = false;
        // reload from empty re-establishes the obligation (startReload shell branch); the reload exit keeps it
        sg::ReloadState reload;
        check(reload.start(ctx, sg::ReloadType::ShellByShell, cur.loaded, cur.capacity, 10), "empty reload starts");
        if (cur.loaded == 0 && sg::pumpAction(spec)) { cur.needsCycle = true; cur.cycleBlocked = false; pump.restore(sg::ActionType::Pump, true, ctx); }
        const auto shell = reload.beginInsertion(ctx, cur.loaded, cur.capacity, 10); cur.reloading = true;
        check(reload.insert(shell, ctx, cur.loaded, cur.capacity, 10) && cur.loaded == 1, "shell inserted");
        reload.cancel(); cur.cancel();
        cur.needsCycle = sg::pumpAfterShellLoad(spec, cur.needsCycle); cur.cycleBlocked = false; pump.restore(sg::ActionType::Pump, cur.needsCycle, ctx);
        check(cur.request(10, .1) == 0 && !sg::fireAllowed(ctx, reload, pump), "no live shot before the chambering stroke");
        const auto chamber = pump.begin(ctx); check(chamber.generation != 0 && pump.complete(chamber, ctx), "chambering stroke proved");
        cur.needsCycle = cur.cycleBlocked = false; cur.cancel(); cur.needsCycle = false;
        check(sg::fireAllowed(ctx, reload, pump) && cur.request(10, .1) != 0, "live shot after the stroke");
        // modified instance: ModRuntime::load restores, then keeps the pump stroke (proven ammo); then selectOwner
        Magazine instance; instance.capacity = 7;
        instance.restore(saved.loaded, saved.sequence, saved.shots, saved.fault, saved.needsCycle, saved.cycleBlocked);
        check(!instance.needsCycle, "control: restore alone drops it (bolt rule unchanged)");
        hazeMods::keepPumpObligation(instance, saved.needsCycle, saved.cycleBlocked);
        std::array<Magazine, 2> slots{}; Magazine held; std::size_t slot = 0; std::uint32_t owner = 0;
        check(hazeMods::selectOwner(held, slots, slot, owner, 1, 5, 7, [&](std::uint32_t) -> Magazine& { return instance; }, true)
              && held.loaded == 0 && held.needsCycle && !held.cycleBlocked, "modified: stroke kept through load and selection");
    }
    {   // live: the final shell completes (finishChecked), switch to a rifle and back before the stroke
        auto noStore = [](std::uint32_t) -> Magazine& { static Magazine unused; return unused; };
        std::array<Magazine, 2> bank{}; bank[0].capacity = 30; bank[0].loaded = 30;
        Magazine cur; cur.capacity = 7; cur.loaded = 1; std::size_t at = 1; std::uint32_t id = 0;
        const auto t = cur.request(10, .1); check(cur.authorize(t) && cur.finish(t, 1), "final shell completed");
        cur.needsCycle = true; cur.cycleBlocked = false;
        check(hazeMods::selectOwner(cur, bank, at, id, 0, 0, 0, noStore, false) && cur.loaded == 30, "switched to the rifle");
        auto control = cur; auto controlBank = bank; std::size_t controlAt = at; std::uint32_t controlId = id;
        check(hazeMods::selectOwner(control, controlBank, controlAt, controlId, 1, 0, 0, noStore) && !control.needsCycle, "control: the C-13 call drops it");
        // Magazine::cancel on the switch marks an owed stroke blocked: it waits for a fresh primary click (resumeBoltClick)
        check(hazeMods::selectOwner(cur, bank, at, id, 1, 0, 0, noStore, true) && cur.loaded == 0 && cur.needsCycle && cur.cycleBlocked,
              "switched back: the stroke is still owed, resumed by the next click");
        std::array<Magazine, 2> loadedBank{}; loadedBank[0].capacity = 30; loadedBank[0].loaded = 30;
        Magazine three; three.capacity = 7; three.loaded = 3; three.needsCycle = true; std::size_t li = 1; std::uint32_t lid = 0;
        check(hazeMods::selectOwner(three, loadedBank, li, lid, 0, 0, 0, noStore, false) && hazeMods::selectOwner(three, loadedBank, li, lid, 1, 0, 0, noStore, true)
              && three.loaded == 3 && three.needsCycle && three.cycleBlocked, "same rule as a pump with rounds left");
        // a stroke blocked by an ADS/bash interruption stays blocked: it waits for the player's manual stroke (Update)
        std::array<Magazine, 2> blocked{}; blocked[1].capacity = 7; blocked[1].needsCycle = true; blocked[1].cycleBlocked = true;
        Magazine b; std::size_t bi = 0; std::uint32_t bid = 0;
        check(hazeMods::selectOwner(b, blocked, bi, bid, 1, 0, 0, noStore, true) && b.needsCycle && b.cycleBlocked, "blocked stroke kept blocked");
    }
    {   // unchanged: an empty bolt owes nothing; with rounds left the pump flag changes nothing; nothing saved, nothing owed
        auto noStore = [](std::uint32_t) -> Magazine& { static Magazine unused; return unused; };
        std::array<Magazine, 2> bolt{}; bolt[1].capacity = 10; bolt[1].needsCycle = true;
        Magazine e; std::size_t ei = 0; std::uint32_t eid = 0;
        check(hazeMods::selectOwner(e, bolt, ei, eid, 1, 0, 0, noStore, hazeShotgun::isPump(0x1005)) && !e.needsCycle, "empty bolt: nothing to cycle");
        std::array<Magazine, 2> withRounds{}; withRounds[1].capacity = 7; withRounds[1].loaded = 3; withRounds[1].needsCycle = withRounds[1].cycleBlocked = true;
        auto copy = withRounds; Magazine a, b; std::size_t ia = 0, ib = 0; std::uint32_t ida = 0, idb = 0;
        check(hazeMods::selectOwner(a, withRounds, ia, ida, 1, 0, 0, noStore, true) && hazeMods::selectOwner(b, copy, ib, idb, 1, 0, 0, noStore, false),
              "pump with rounds selected both ways");
        check(a.loaded == 3 && a.needsCycle && a.cycleBlocked && b.loaded == 3 && b.needsCycle && b.cycleBlocked && a.sequence == b.sequence,
              "with rounds left the flag changes nothing");
        Magazine none; none.capacity = 7; hazeMods::keepPumpObligation(none, false, true);
        check(!none.needsCycle && !none.cycleBlocked, "nothing saved: nothing owed");
    }
    // ---: the Quick Draw refill readies a pump shotgun; an owed stroke is skipped ---
    {
        namespace sg = hazeShotgun;
        const auto rem = sg::specification(0x101B), m1887 = sg::specification(0x101E), m1014 = sg::specification(0x101D);
        const sg::Context ctx{2, gun, sg::View::FirstPerson, true};
        const sg::ReloadState idle;
        auto quickDraw = [&](Magazine& m, sg::PumpState& pump, const sg::ShotgunSpec* spec, int amount) {   // quickRefill task
            m.refillUpToCapacity(10, amount);
            if (sg::quickDrawSkipsPump(spec, m.needsCycle, m.cycling)) { m.needsCycle = m.cycleBlocked = false; pump.restore(spec->action, false, ctx); }
        };
        auto finalShell = [&](Magazine& m, sg::PumpState& pump) {   // fire, finishChecked: pump obligation
            const auto t = m.request(10, .1); check(m.authorize(t) && m.finish(t, 1), "shell fired");
            m.needsCycle = true; m.cycleBlocked = false; check(pump.committedShot(sg::ActionType::Pump, ctx), "stroke owed");
        };
        {   // final shell, a TK dodge interrupts the owed stroke (interruptReload: blocked), Quick Draw adds 1
            Magazine m; m.capacity = 7; m.loaded = 1; sg::PumpState pump; pump.restore(sg::ActionType::Pump, false, ctx);
            finalShell(m, pump); m.cycleBlocked = m.needsCycle; m.cancel();
            check(m.request(10, .1) == 0 && !sg::fireAllowed(ctx, idle, pump), "before: empty, stroke owed");
            quickDraw(m, pump, rem, 1); m.advance(1);
            check(m.loaded == 1 && !m.needsCycle && !m.cycleBlocked && !pump.required(), "Quick Draw: shell in, stroke skipped");
            check(sg::fireAllowed(ctx, idle, pump) && m.request(10, .1) != 0, "the next press fires without a stroke");
        }
        {   // shells left (M1887), stroke owed after a shot, Quick Draw tops up and readies
            Magazine m; m.capacity = 5; m.loaded = 3; sg::PumpState pump; pump.restore(sg::ActionType::Pump, false, ctx);
            finalShell(m, pump); quickDraw(m, pump, m1887, 2); m.advance(1);
            check(m.loaded == 4 && !m.needsCycle && sg::fireAllowed(ctx, idle, pump) && m.request(10, .1) != 0, "M1887: topped up and fires");
            Magazine control; control.capacity = 5; control.loaded = 2; control.needsCycle = true; control.refillUpToCapacity(10, 2);
            check(control.needsCycle && control.request(10, .1) == 0, "control: the refill alone keeps the stroke (C-15 rule)");
        }
        {   // a full tube with an owed stroke: nothing to add, the stroke is still skipped
            Magazine m; m.capacity = 7; m.loaded = 7; m.needsCycle = true; sg::PumpState pump; pump.restore(sg::ActionType::Pump, true, ctx);
            quickDraw(m, pump, rem, 1);
            check(m.loaded == 7 && !m.needsCycle && !pump.required(), "full tube: stroke skipped");
        }
        {   // a stroke already running is left to finish; its completion clears the obligation
            Magazine m; m.capacity = 7; m.loaded = 2; m.needsCycle = true; m.cycling = m.reloading = true;
            sg::PumpState pump; pump.restore(sg::ActionType::Pump, true, ctx); const auto token = pump.begin(ctx);
            quickDraw(m, pump, rem, 1);
            check(m.loaded == 3 && m.needsCycle && pump.active() && pump.complete(token, ctx), "running stroke untouched, completes normally");
        }
        {   // non-pump shell shotgun (M1014) and nothing owed: refill only
            Magazine m; m.capacity = 8; m.loaded = 2; sg::PumpState pump;
            quickDraw(m, pump, m1014, 2);
            check(m.loaded == 4 && !m.needsCycle && !sg::quickDrawSkipsPump(m1014, true, false), "M1014: refill only");
            check(!sg::quickDrawSkipsPump(rem, false, false), "pump with nothing owed: nothing to skip");
        }
    }
    // --- seqlock: readers never see a mix of two published shots ---
    {
        ShotTransaction tx; std::atomic<bool> stop{false}; std::atomic<int> torn{0};
        std::thread reader([&] { while (!stop) { const auto s = tx.read(); if (s.token && (s.weapon != s.token + 1 || s.ammo != s.token + 2 || s.loadedAfter != static_cast<int>(s.token % 50))) ++torn; } });
        for (std::uint32_t i = 1; i < 200000; ++i) tx.publish({i, i + 1, i + 2, i, true, static_cast<int>(i % 50)});
        stop = true; reader.join();
        check(torn == 0, "no torn transaction read under concurrent publish");
    }
    // --- C11-F03: a deferred graph event keeps the action it was received in ---
    {
        hazeGraphEpoch::Mirror m; m.bump();
        const auto received = m.receive();
        check(hazeGraphEpoch::current(received, m.generation), "no change before processing: event accepted");
        m.bump(); m.bump();
        check(!hazeGraphEpoch::current(received, m.generation), "cancel + new reload: A's late event rejected");
        const auto b = m.receive(); m.bump();
        check(!hazeGraphEpoch::current(b, m.generation), "load or interrupt boundary: event rejected");
        check(hazeGraphEpoch::current(m.receive(), m.generation), "event of the current action accepted");
    }
    // --- C12-H02: a deferred equip event keeps the session it was received in ---
    {
        check(hazeGraphEpoch::sessionCurrent(77, 77), "same session: handled");
        check(!hazeGraphEpoch::sessionCurrent(77, 79), "handled after a load boundary: dropped");
        check(!hazeGraphEpoch::sessionCurrent(0, 79), "received while no session was active, handled in a new one: dropped");
    }
    std::printf("%d shot transaction checks passed\n", checks);
}
