#pragma once
#include <cstdint>
#include <mutex>
namespace ufg {
// One outstanding engine Fire transaction. VM workers publish only a receipt;
// the player update consumes it before scheduling the next shot.
class FireMailbox {
    std::mutex mutex;
    std::uint64_t epoch=0;
    std::uint32_t token=0;
    bool complete=false;
public:
    void arm(std::uint64_t e,std::uint32_t t){std::scoped_lock guard(mutex);epoch=e;token=t;complete=false;}
    void publish(std::uint64_t e,std::uint32_t t){std::scoped_lock guard(mutex);if(t&&e==epoch&&t==token)complete=true;}
    std::uint32_t take(std::uint64_t e){std::scoped_lock guard(mutex);if(e!=epoch||!complete)return 0;auto t=token;token=0;complete=false;return t;}
    void clear(){std::scoped_lock guard(mutex);token=0;complete=false;}
};
}
