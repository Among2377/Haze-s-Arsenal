// (main menu stall): source audit of the two rules that keep the startup lock order acyclic.
// 1. In message(), the part that holds the Plugin main lock registers no engine event sink and creates no PrismaUI view,
//    and registerStartupSinks() runs after that part. The module init()s it calls register nothing either.
// 2. A Plugin event sink takes the main lock in place only on the input path (delivered on the main thread); every other
//    sink hands the locked work to the main thread (onMain/AddTask).
// usage: HazeStartupSinksAuditTests <native src dir> [file holding the Plugin event sinks, default plugin/Events.inl]
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
static int checks = 0, failures = 0;
static void check(bool ok, const std::string& what) { ++checks; if (!ok) { ++failures; std::printf("FAILED %s\n", what.c_str()); } }
static std::string read(const std::string& path) {
    std::ifstream in(path, std::ios::binary); std::stringstream s; s << in.rdbuf();
    if (!in) { std::printf("cannot read %s\n", path.c_str()); std::exit(2); }
    return s.str();
}
// The brace-matched block that starts at the first '{' at or after `from` (without the braces' outside).
static std::string block(const std::string& t, std::size_t from) {
    const auto open = t.find('{', from); if (open == std::string::npos) return {};
    int depth = 0;
    for (auto i = open; i < t.size(); ++i) {
        if (t[i] == '{') ++depth; else if (t[i] == '}' && --depth == 0) return t.substr(open, i - open + 1);
    }
    return t.substr(open);
}
// The code that runs where it is written: lambdas handed to onMain(...) or AddTask(...) are removed.
static std::string synchronousPart(std::string b) {
    for (const char* call : {"onMain(", "AddTask("}) {
        for (auto at = b.find(call); at != std::string::npos; at = b.find(call, at + 1)) {
            const auto lambda = block(b, at); if (lambda.empty()) continue;
            const auto where = b.find(lambda, at); b.erase(where, lambda.size()); b.insert(where, "{/*deferred*/}");
        }
    }
    return b;
}
// A lock declaration (scoped_lock / lock_guard / unique_lock of any variable name) on the main lock `lock`.
static bool takesMainLock(const std::string& code) {
    for (const char* kind : {"scoped_lock", "lock_guard", "unique_lock"}) {
        for (auto at = code.find(kind); at != std::string::npos; at = code.find(kind, at + 1)) {
            const auto end = code.find(';', at);
            if (code.substr(at, end - at).find("(lock)") != std::string::npos) return true;
        }
    }
    return false;
}
int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: HazeStartupSinksAuditTests <src> [sinks file]\n"); return 2; }
    const std::string src = argv[1];
    // ---- rule 1 ----
    const auto msg = read(src + "/plugin/PapyrusMessages.inl");
    const auto at = msg.find("void message(SKSE::MessagingInterface::Message* m) {");
    check(at != std::string::npos, "message() found");
    const auto body = block(msg, at);
    const auto lockAt = body.find("std::scoped_lock guard(lock);");
    check(lockAt != std::string::npos, "message() takes the main lock");
    const auto lambdaAt = body.rfind("[&]{", lockAt);
    const std::string locked = lambdaAt != std::string::npos ? block(body, lambdaAt) : body.substr(lockAt);
    for (const char* forbidden : {"AddEventSink(", "AddEventSink<", "RemoveEventSink(", "CreateView(", "RegisterJSListener(",
                                  "hud::init()", "hazeHitMarker::init()", "hazeActionHUD::init()", "hazeSkillHUD::init()",
                                  "hazeScope::init()", "hazeMerchant::init()", "installEndlessDeaths()"})
        check(locked.find(forbidden) == std::string::npos, std::string("main-locked part of message() calls ") + forbidden);
    const auto after = lambdaAt != std::string::npos ? body.find("registerStartupSinks(due);", body.find(locked) + locked.size()) : std::string::npos;
    check(after != std::string::npos, "registerStartupSinks(due) runs after the main-locked part");
    for (const auto& [file, fn] : std::vector<std::pair<std::string, std::string>>{
             {"LocationalDamage.h", "inline void init(){"}, {"StoryBridge.h", "inline void init(){"},
             {"SupplyBridge.h", "inline void init(){"}, {"ModUI.h", "inline void init(){"}}) {
        const auto t = read(src + "/" + file); const auto f = t.find(fn);
        check(f != std::string::npos, file + " init() found");
        const auto b = block(t, f);
        for (const char* forbidden : {"AddEventSink", "CreateView(", "RegisterJSListener("})
            check(b.find(forbidden) == std::string::npos, file + " init() (called under the main lock) calls " + forbidden);
    }
    // ---- rule 2 ----
    const auto sinks = read(argc > 2 ? argv[2] : src + "/plugin/Events.inl");
    int found = 0;
    for (auto p = sinks.find("ProcessEvent("); p != std::string::npos; p = sinks.find("ProcessEvent(", p + 1)) {
        const auto close = sinks.find(')', p); const auto brace = sinks.find('{', p); const auto semi = sinks.find(';', p);
        if (brace == std::string::npos || (semi != std::string::npos && semi < brace)) continue;   // a declaration
        const auto signature = sinks.substr(p, close - p);
        const bool input = signature.find("InputEvent") != std::string::npos;
        const auto sync = synchronousPart(block(sinks, p));
        ++found;
        if (!input) check(!takesMainLock(sync), "sink takes the main lock in place: " + signature);
    }
    check(found >= 5, "Plugin event sinks found");
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
