#pragma once
namespace ufg {
// Never bypass the engine's own deferral requirement, even on the main thread.
constexpr bool canUseImmediateFire(bool verified,bool mainThread,bool mustDefer,bool actorReady){
    return verified&&mainThread&&!mustDefer&&actorReady;
}
}
