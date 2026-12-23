#pragma once
#include <cstdint>
#include <mutex>
#include <optional>

namespace haze::marksmanship {
// VM workers publish only a scalar. Actors, globals and condition lists are
// touched by the existing game update thread, never by a Papyrus callback.
class RegistrationMailbox {
    std::mutex mutex;
    std::uint64_t generation=0;
    std::optional<int> reply;
public:
    std::uint64_t arm(){std::scoped_lock guard(mutex);reply.reset();return ++generation;}
    void invalidate(){std::scoped_lock guard(mutex);++generation;reply.reset();}
    void publish(std::uint64_t token,int result){std::scoped_lock guard(mutex);if(token==generation)reply=result;}
    std::optional<int> take(){std::scoped_lock guard(mutex);auto result=reply;reply.reset();return result;}
};
}
