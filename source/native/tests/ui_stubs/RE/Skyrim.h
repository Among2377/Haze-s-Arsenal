#pragma once
// Deterministic host stand-in for the verified engine MessageBox contract.
// Only this regression target includes this directory; production links CommonLib.
#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace RE {
inline void contract(bool value) { if(!value)std::abort(); }
using BSString = std::string;
using BSFixedString = std::string;
template<class T> using BSTArray = std::vector<T>;
template<class T> using BSTSmartPointer = std::shared_ptr<T>;
struct StaticFunctionTag {};
inline int queueLockDepth{};
struct BSSpinLock {};
struct BSSpinLockGuard { explicit BSSpinLockGuard(BSSpinLock&) { ++queueLockDepth; } ~BSSpinLockGuard() { --queueLockDepth; } };
struct IMessageBoxCallback { virtual ~IMessageBoxCallback() = default; virtual void Run(std::uint8_t) = 0; };
struct MessageBoxData { BSTSmartPointer<IMessageBoxCallback> callback; int cancelButtonIndex{-1}; bool isCancellable{}; };
struct JournalMenu { static constexpr auto MENU_NAME = "Journal Menu";std::shared_ptr<int> uiMovie{std::make_shared<int>(1)}; };
struct MessageBoxMenu {
    static constexpr auto MENU_NAME = "MessageBoxMenu";
    struct Data { bool isPopulated{}; } data;
    std::shared_ptr<int> uiMovie{std::make_shared<int>(1)};
    Data& GetRuntimeData() { return data; }
    static BSTArray<MessageBoxData*>& GetQueue() { static BSTArray<MessageBoxData*> q; return q; }
    static BSSpinLock& GetQueueLock() { static BSSpinLock lock; return lock; }
    static void RemoveMessageFromQueue(MessageBoxData* p) {
        contract(queueLockDepth>0);
        auto& q=GetQueue();auto pos=std::find(q.begin(),q.end(),p);contract(pos!=q.end());q.erase(pos);delete p;
    }
    inline static bool rejectCreate{};
    inline static int createCalls{};
    inline static BSTArray<BSString> lastButtons;
    static bool Create(BSString&,const BSTSmartPointer<IMessageBoxCallback>& cb,std::uint8_t,int,int,const BSTArray<BSString>& buttons) {
        contract(queueLockDepth==0);++createCalls;
        if(rejectCreate)return false;
        lastButtons=buttons;
        GetQueue().push_back(new MessageBoxData{cb});return true;
    }
};
struct UI {
    bool journalOpen{true},messageOpen{},journalAvailable{true};
    std::shared_ptr<MessageBoxMenu> box{std::make_shared<MessageBoxMenu>()};
    std::shared_ptr<JournalMenu> journal{std::make_shared<JournalMenu>()};
    static UI* GetSingleton() { return instance; }
    inline static UI* instance{};
    bool IsMenuOpen(std::string_view name) { contract(queueLockDepth==0);return name==JournalMenu::MENU_NAME?journalOpen:messageOpen; }
    template<class T> std::shared_ptr<T> GetMenu() {
        contract(queueLockDepth==0);
        if constexpr(std::is_same_v<T,JournalMenu>)return journalAvailable?journal:nullptr;
        else return box;
    }
};
}
