#include "../src/PerkResetDialogPolicy.h"
#include <cassert>
#include <iostream>

int main() {
    using P = ufg::PerkResetDialogPolicy;
    using Phase = P::Phase;
    int checks = 0;
    auto check = [&](bool value) { if (!value) std::abort(); ++checks; };
    P p;
    check(p.status(0) == 0 && p.currentTicket() == 0);
    auto first = p.request();
    check(first > 0 && first <= P::maximumTicket && p.status(first) == 1);
    check(p.request() == 0 && p.currentTicket() == first);
    check(!p.recordResult(first, true)); // Create/Invoke success alone is not display.
    check(!p.consumeResult(first, true));
    for (unsigned mask = 0; mask < 31; ++mask)
        check(!p.observeDisplay(first, {bool(mask&1), bool(mask&2), bool(mask&4), bool(mask&8), bool(mask&16)}));
    check(p.status(first) == 1);
    check(p.observeDisplay(first, {true,true,true,true,true}) && p.status(first) == 2);
    check(!p.observeDisplay(first, {true,true,true,true,true}));
    check(!p.recordResult(first+1, true));
    check(p.recordResult(first, true) && p.status(first) == 4);
    check(!p.recordResult(first, true) && !p.recordResult(first, false));
    check(!p.consumeResult(first, false));
    check(p.consumeResult(first, true) && p.status(first) == 5);
    check(!p.consumeResult(first, true));
    auto second = p.request();
    check(second > first && p.status(first) == 0);
    check(!p.cancel(first).ownedDialog && p.status(second) == 1);
    check(!p.markFailed(first, P::Failure::createRejected));
    check(p.cancel(second).ownedDialog && p.status(second) == 3);
    check(!p.recordResult(second, true) && !p.consumeResult(second, true));
    auto third = p.request();
    check(p.observeDisplay(third, {true,true,true,true,true}));
    check(p.cancel(third).ownedDialog && p.status(third) == 3);
    check(!p.recordResult(third, true)); // Menu/page/load invalidation wins over late Accept.
    for (auto reason : {P::Failure::noTasks,P::Failure::noJournal,P::Failure::otherMessage,
                        P::Failure::createRejected,P::Failure::notDisplayed,P::Failure::alreadyPending}) {
        const auto ticket = p.request();
        check(p.markFailed(ticket, reason));
        check(p.status(ticket) == static_cast<int>(reason));
        check(!p.markShown(ticket) && !p.recordResult(ticket, true));
        check(!p.consumeResult(ticket, true));
        check(!p.cancel(ticket).ownedDialog);
    }
    for (int i = 0; i < 10000; ++i) {
        const auto old = p.request();
        check(!p.recordResult(old,true));
        check(p.observeDisplay(old,{true,true,true,true,true}));
        check(p.recordResult(old,i%2==0));
        check(p.consumeResult(old,i%2==0));
        const auto current=p.request();
        check(!p.cancel(old).ownedDialog && p.status(current)==1);
        check(!p.recordResult(old,true) && !p.consumeResult(old,true));
        check(p.observeDisplay(current,{true,true,true,true,true}));
        check(!p.markFailed(old,P::Failure::notDisplayed));
        check(p.recordResult(current,true) && p.consumeResult(current,true));
        check(!p.consumeResult(current,true));
    }
    std::cout << "Perk reset owned-dialog policy: " << checks << " checks passed\n";
}
