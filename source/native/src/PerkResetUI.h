#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "../../shared/HazeText.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "PerkResetDialogPolicy.h"
#include <array>
#include <charconv>
#include <string>
#include <string_view>

namespace hazePerkResetUI {
using Policy = ufg::PerkResetDialogPolicy;
using Ticket = Policy::Ticket;
using Phase = Policy::Phase;
using Failure = Policy::Failure;
inline Policy policy;
// These two members are accessed only from UI tasks and the engine UI callback.
inline RE::BSTSmartPointer<RE::IMessageBoxCallback> ownedCallback;
inline Ticket ownedTicket{};
inline std::atomic<Ticket> createdTicket{};
inline std::atomic<Ticket> openingTicket{};
inline std::array<std::atomic<unsigned>, 6> immediateReports{};

inline std::int32_t rejected(Failure reason) {
    const auto code = static_cast<std::int32_t>(reason);
    const auto index = static_cast<unsigned>(-code - 1);
    if (index < immediateReports.size() && immediateReports[index].fetch_add(1) < 4)
        SKSE::log::warn("Haze perk reset confirmation ticket={} stage=request-rejected failure={}", policy.currentTicket(), code);
    return code;
}

inline void emit(const char* eventName, Ticket ticket, float value) {
    const auto text = std::to_string(ticket);
    SKSE::ModCallbackEvent event{eventName, text.c_str(), value, nullptr};
    if (auto source = SKSE::GetModCallbackEventSource()) source->SendEvent(&event);
}
inline void failed(Ticket ticket, Failure reason, const char* stage) {
    if (!policy.markFailed(ticket, reason)) return;
    SKSE::log::warn("Haze perk reset confirmation ticket={} stage={} failure={} mechanism=engine-messagebox privateSkyUIState=unused",
                    ticket, stage, static_cast<std::int32_t>(reason));
    emit("HazePerkResetConfirmationFailed", ticket, static_cast<float>(reason));
}

// Never unlock SkyUI or hide/select another message. A displayed owned box is
// left to the engine's Escape/Cancel handling after its ticket is invalidated.
// Only a non-active owned queue entry is removed. Keep the final callback ref
// outside the spinlock so neither destruction nor external callbacks run there.
inline void cleanupOwnedUI(Ticket ticket) {
    if (!ticket || ticket != ownedTicket || !ownedCallback) return;
    auto ui = RE::UI::GetSingleton();
    auto menu = ui ? ui->GetMenu<RE::MessageBoxMenu>() : nullptr;
    const bool menuActive = ui && ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME) &&
                            menu && menu->GetRuntimeData().isPopulated;
    bool activeOwned = false;
    {
        const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
        auto& queue = RE::MessageBoxMenu::GetQueue();
        RE::MessageBoxData* own = nullptr;
        for (auto data : queue) if (data && data->callback.get() == ownedCallback.get()) { own = data; break; }
        activeOwned = own && !queue.empty() && queue.back() == own && menuActive;
        if (own && !activeOwned) RE::MessageBoxMenu::RemoveMessageFromQueue(own);
    }
    if (!activeOwned) { ownedCallback.reset(); ownedTicket = 0; }
}
inline void cancelOwned(Ticket ticket) {
    const auto cancelled = policy.cancel(ticket);
    if (!cancelled.ownedDialog) return;
    if (auto tasks = SKSE::GetTaskInterface()) tasks->AddUITask([ticket] { cleanupOwnedUI(ticket); });
}
inline void invalidate() { cancelOwned(policy.currentTicket()); }

inline void observeUI(Ticket ticket) {
    if (!policy.active(ticket)) return;
    auto ui = RE::UI::GetSingleton();
    if (!ui || !ui->IsMenuOpen(RE::JournalMenu::MENU_NAME)) {
        cancelOwned(ticket);
        emit("HazePerkResetConfirmationResult", ticket, 0.f);
        return;
    }
    auto menu = ui->GetMenu<RE::MessageBoxMenu>();
    const bool menuOpen = ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME);
    const bool populated = menu && menu->GetRuntimeData().isPopulated;
    const bool movie = menu && menu->uiMovie;
    bool present = false, visible = false;
    {
        const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
        const auto& queue = RE::MessageBoxMenu::GetQueue();
        for (auto data : queue)
            if (data && ownedTicket == ticket && data->callback.get() == ownedCallback.get()) { present = true; break; }
        visible = present && !queue.empty() && queue.back() &&
                  queue.back()->callback.get() == ownedCallback.get();
    }
    if (policy.observeDisplay(ticket, {menuOpen, populated, movie, visible, openingTicket.load() == ticket}))
        HAZE_DIAG_INFO("Haze perk reset confirmation ticket={} stage=shown open=1 populated=1 ownCallback=1", ticket);
    else if (!present && ownedTicket == ticket)
        failed(ticket, Failure::notDisplayed, "owned-queue-entry-missing");
}

class Choice final : public RE::IMessageBoxCallback {
public:
    explicit Choice(Ticket value) : ticket(value) {}
    void Run(std::uint8_t button) override {
        if (button > 1) {
            cancelOwned(ticket);
            emit("HazePerkResetConfirmationResult", ticket, 0.f);
            return;
        }
        // Engine callback identity and prior observed display are both needed.
        // Merely enqueueing a window, or a public SkyUI close event, is no proof.
        if (!policy.recordResult(ticket, button == 0)) {
            if (policy.is(ticket, Phase::queued)) failed(ticket, Failure::notDisplayed, "callback-before-display-observation");
            return;
        }
        HAZE_DIAG_INFO("Haze perk reset confirmation ticket={} stage=result accepted={}", ticket, button == 0);
        emit("HazePerkResetConfirmationResult", ticket, button == 0 ? 1.f : 0.f);
    }
private:
    const Ticket ticket;
};

inline std::int32_t begin(RE::StaticFunctionTag*) {
    auto tasks = SKSE::GetTaskInterface();
    if (!tasks) return rejected(Failure::noTasks);
    const auto ticket = policy.request();
    if (!ticket) return rejected(Failure::alreadyPending);
    createdTicket.store(0); openingTicket.store(0);
    HAZE_DIAG_INFO("Haze perk reset confirmation ticket={} stage=requested mechanism=engine-messagebox privateSkyUIState=unused", ticket);
    tasks->AddUITask([ticket] {
        if (!policy.is(ticket, Phase::queued)) return;
        if (ownedTicket && ownedTicket != ticket) cleanupOwnedUI(ownedTicket);
        auto ui = RE::UI::GetSingleton();
        auto journal = ui ? ui->GetMenu<RE::JournalMenu>() : nullptr;
        if (!ui || !ui->IsMenuOpen(RE::JournalMenu::MENU_NAME) || !journal || !journal->uiMovie) {
            failed(ticket, Failure::noJournal, "journal-movie-unavailable"); return;
        }
        bool busy = ui->IsMenuOpen(RE::MessageBoxMenu::MENU_NAME);
        {
            const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
            busy = busy || !RE::MessageBoxMenu::GetQueue().empty();
        }
        if (busy) { failed(ticket, Failure::otherMessage, "other-message-active-or-queued"); return; }
        RE::BSString body{HZT("사격술 퍽을 초기화하고 투자한 퍽 포인트를 돌려받습니까? 사격술 레벨과 다른 스킬의 퍽은 유지됩니다.")};
        RE::BSTArray<RE::BSString> buttons;
        buttons.push_back(RE::BSString{HZT("초기화")});
        // Untarnished recognizes the current game's translated Cancel label,
        // while vanilla uses isCancellable/cancelButtonIndex below.
        std::string cancelLabel;
        if (!SKSE::Translation::Translate("$Cancel", cancelLabel) || cancelLabel.empty()) {
            cancelLabel = HZT("취소");
            SKSE::log::warn("Haze perk reset confirmation ticket={} stage=cancel-label translation=unavailable fallback=Haze-language", ticket);
        }
        buttons.push_back(RE::BSString{cancelLabel.c_str()});
        auto callback = RE::BSTSmartPointer<RE::IMessageBoxCallback>{new Choice(ticket)};
        if (!policy.is(ticket, Phase::queued)) return;
        if (!RE::MessageBoxMenu::Create(body, callback, 0, 4, 10, buttons)) {
            failed(ticket, Failure::createRejected, "engine-create-rejected"); return;
        }
        ownedCallback = std::move(callback); ownedTicket = ticket;
        bool configured = false;
        {
            const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
            for (auto data : RE::MessageBoxMenu::GetQueue()) {
                if (data && data->callback.get() == ownedCallback.get()) {
                    // Engine + vanilla MessageBox SWF contract: Escape/Pad B
                    // selects the cancel button. Never change foreign data.
                    data->cancelButtonIndex = 1;
                    data->isCancellable = true;
                    configured = true;
                    break;
                }
            }
        }
        if (!configured) { failed(ticket, Failure::notDisplayed, "created-own-data-missing"); cleanupOwnedUI(ticket); return; }
        createdTicket.store(ticket);
        HAZE_DIAG_INFO("Haze perk reset confirmation ticket={} stage=queued engineCreate=1 displayObserved=0", ticket);
        if (!policy.is(ticket, Phase::queued)) { cleanupOwnedUI(ticket); return; }
        observeUI(ticket);
    });
    return static_cast<std::int32_t>(ticket);
}
inline void observeMenu(const RE::BSFixedString& name, bool opening) {
    if (name != RE::MessageBoxMenu::MENU_NAME && name != RE::JournalMenu::MENU_NAME) return;
    const auto ticket = policy.currentTicket();
    if (!opening && name == RE::JournalMenu::MENU_NAME) { cancelOwned(ticket); return; }
    if (!policy.active(ticket)) return;
    // An already-populated old menu or an event predating Create cannot prove
    // that our new box was displayed. The movie and callback must also agree.
    if (opening && name == RE::MessageBoxMenu::MENU_NAME && createdTicket.load() == ticket)
        openingTicket.store(ticket);
    if (auto tasks = SKSE::GetTaskInterface()) tasks->AddUITask([ticket] { observeUI(ticket); });
}
inline std::int32_t status(RE::StaticFunctionTag*, std::int32_t ticket) {
    if (ticket <= 0) return 0;
    if (policy.active(static_cast<Ticket>(ticket)))
        if (auto tasks = SKSE::GetTaskInterface()) tasks->AddUITask([ticket] { observeUI(static_cast<Ticket>(ticket)); });
    return policy.status(static_cast<Ticket>(ticket));
}
inline bool consume(RE::StaticFunctionTag*, std::int32_t ticket, bool accepted) {
    return ticket > 0 && policy.consumeResult(static_cast<Ticket>(ticket), accepted);
}
inline void cancelTicket(RE::StaticFunctionTag*, std::int32_t ticket) { if (ticket > 0) cancelOwned(static_cast<Ticket>(ticket)); }

// Keep old native symbols for paired updates/saved scripts, but no shared SkyUI
// result sink is registered. New PEX uses the owned Int ticket API above.
inline bool request(RE::StaticFunctionTag* tag) { return begin(tag) > 0; }
inline bool shown(RE::StaticFunctionTag*) { return policy.shown(); }
inline bool wasFailed(RE::StaticFunctionTag*) { return policy.failed(); }
inline bool consumeResult(RE::StaticFunctionTag*, RE::BSFixedString value, float result) {
    if (result != 0.f && result != 1.f) return false;
    const std::string_view text{value.c_str()}; Ticket token{};
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), token);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && token && token <= Policy::maximumTicket && policy.consumeResult(token, result == 1.f);
}
inline void cancel(RE::StaticFunctionTag*) { invalidate(); }
inline void init() {}
}
