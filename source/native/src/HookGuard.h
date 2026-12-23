#pragma once
// (1.0): no C++ exception leaves an engine hook. The hook body runs inside run(); an exception is logged
// (bounded) and the game's own function runs once - unless the body had already passed the call on (its forwarder marks
// that and keeps the game's answer, which is returned). Nested hook calls each keep their own record (thread-local
// pointer, restored on the way out). Same rule as the player update hook.
#include <SKSE/SKSE.h>
#include <atomic>
#include <exception>
#include <utility>

namespace hazeHook {
inline void report(const char* hook, const char* what) {
    static std::atomic_uint logs{0};
    if (logs.fetch_add(1, std::memory_order_relaxed) < 16)
        SKSE::log::error("Haze hook {}: exception stopped at the hook ({}); the game's own function result is used", hook, what);
}
template <class R> struct Forward { bool done = false; R value{}; };
struct Done { bool done = false; };
// Mark the call passed on (void hooks).
inline void mark(Done* d) { if (d) d->done = true; }
template <class R> inline R mark(Forward<R>* f, R value) { if (f) { f->done = true; f->value = value; } return value; }

template <class R, class Body, class Fallback>
R run(const char* hook, Forward<R>*& slot, Body&& body, Fallback&& fallback) {
    Forward<R> f; Forward<R>* outer = std::exchange(slot, &f);
    struct Restore { Forward<R>*& s; Forward<R>* o; ~Restore() { s = o; } } restore{slot, outer};
    try { return body(); } catch (const std::exception& e) { report(hook, e.what()); } catch (...) { report(hook, "unknown"); }
    if (f.done) return f.value;
    return fallback();
}
template <class Body, class Fallback>
void runVoid(const char* hook, Done*& slot, Body&& body, Fallback&& fallback) {
    Done d; Done* outer = std::exchange(slot, &d);
    struct Restore { Done*& s; Done* o; ~Restore() { s = o; } } restore{slot, outer};
    try { body(); return; } catch (const std::exception& e) { report(hook, e.what()); } catch (...) { report(hook, "unknown"); }
    if (!d.done) fallback();
}
}
