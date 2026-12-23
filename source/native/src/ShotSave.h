#pragma once
#include "Magazine.h"

// the magazine a save records. A shot that is authorized but whose completion has not been
// handled yet (the VM completion is still queued) is recorded as completed normally, with the real Magazine::finish
// (shot counted, a deferred unequip overflow trim applied) plus the action obligation finishChecked adds after a fired
// shot (pump: needsCycle, not blocked; bolt: needsCycle while rounds remain). The save format does not change, the
// live magazine is not touched, and no ammunition is refunded or re-fired: restore() drops pending/authorized anyway,
// so without this the loaded -1 would be saved without its obligations. Pure (tests/shot_transaction.cpp).
namespace ufg {
enum class CycleAction : unsigned char { none, bolt, pump };
inline Magazine savedView(Magazine m, CycleAction action) {
    if (!(m.pending && m.authorized)) return m;   // no fired shot in flight (an unclaimed pending shot is simply dropped)
    m.finish(m.pending, 1);
    if (action == CycleAction::pump) { m.needsCycle = true; m.cycleBlocked = false; }
    else if (action == CycleAction::bolt && m.loaded > 0) m.needsCycle = true;
    return m;
}
}
