#pragma once
#include <RE/Skyrim.h>
#include <deque>
namespace SKSE {
namespace Translation {
inline bool available{true};
inline std::string cancelLabel{"Cancel"};
inline bool Translate(const std::string& key,std::string& result) {
    RE::contract(RE::queueLockDepth==0);RE::contract(key=="$Cancel");
    if(!available)return false;
    result=cancelLabel;return true;
}
}
namespace log {
template<class... A> void warn(const char*,A&&...) {}
template<class... A> void info(const char*,A&&...) {}
}
struct TaskInterface {
    std::deque<std::function<void()>> ui;
    void AddUITask(std::function<void()> f) { ui.push_back(std::move(f)); }
    void drain() { while(!ui.empty()) { auto f=std::move(ui.front());ui.pop_front();f(); } }
};
inline TaskInterface* tasks{};
inline TaskInterface* GetTaskInterface() { return tasks; }
struct ModCallbackEvent { const char* eventName; const char* strArg; float numArg; void* sender; };
struct EventSource {
    struct Event { std::string name,ticket;float result; };
    std::vector<Event> events;
    void SendEvent(ModCallbackEvent* e) { RE::contract(RE::queueLockDepth==0);events.push_back({e->eventName,e->strArg,e->numArg}); }
};
inline EventSource source;
inline EventSource* GetModCallbackEventSource() { return &source; }
}
