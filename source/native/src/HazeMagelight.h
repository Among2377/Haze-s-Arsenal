#pragma once
// (1.1): Haze's web UI host is Magelight UI (1.12+), not PrismaUI.
// MagelightHost implements the PrismaUI V1 interface Haze was written against on top of Magelight's v4 C API
// (MagelightUI_API.h, MIT, Severause), so the call sites stay as they were; only the acquisition changes:
//   PRISMA_UI_API::RequestPluginAPI<IVPrismaUI1>()  ->  hazeUI::acquire("<modId>", "<display name>")
// Each DLL (UFGNative, HazeSmoothCamCrosshair) registers its own Magelight mod.
// Mapping and the differences it hides:
//  - Pages stay in Data/PrismaUI/views/<name>/ (each folder is self-contained) and go to Magelight as absolute paths.
//  - View kind by page name: HazeModWorkbench / HazeWeaponWheel are input pages (Panel layer, take UI mode); every other page
//    is a click-through HUD page (Hud layer, never takes UI mode).
//  - CreateView before the renderer exists (NotReady) is retried on later calls; until then the handle records show/hide,
//    order and listeners and applies them on creation.
//  - JS listeners: Magelight calls them on its render/page thread; the callback is copied and run on the game thread
//    (PostGameTask), never inline (SKSE AddTask from there can hang).
//  - Focus(view, pause) = RequestUIMode(pause | no text-entry gate | pass polled keys | reclaim); Unfocus = ReleaseUIMode.
//    The no-text-entry gate keeps ControlMap::textEntryCount at 0, which Haze reads as "another window is open".
//  - Magelight can end UI mode on its own (its toggle key, a load, render death): the owner hears it through
//    setExitHandler(view, fn) on the game thread. Haze's own Esc / B handling is unchanged.
//  - HasAnyActiveFocus = Magelight UI mode, or a PrismaUI view focused by another mod when PrismaUI is also installed.
#include "PrismaUI_API.h"
#include "MagelightUI_API.h"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace hazeUI {
namespace ml = MAGELIGHT_API;
inline constexpr std::uint32_t kMinHost = ml::PackVersion(1, 12, 0);
using ExitFn = void (*)();

class MagelightHost final : public PRISMA_UI_API::IVPrismaUI1 {
public:
    struct Listener { std::string name; PRISMA_UI_API::JSListenerCallback cb = nullptr; };
    struct Slot {
        std::string name, path;
        PRISMA_UI_API::OnDomReadyCallback domReady = nullptr;
        ml::ViewId real = 0;
        bool visible = true, failed = false, interactive = false;
        int order = 0, scroll = 40;
        std::vector<Listener*> listeners;   // leaked on purpose: Magelight keeps the user pointer for the process
        ExitFn onExit = nullptr;
    };
    const ml::MagelightApi4* api = nullptr;
    ml::ModId mod = 0;
    std::string modId;
    std::mutex lock;
    std::vector<std::unique_ptr<Slot>> slots;   // public handle = index + 1
    std::atomic<PrismaView> focused{0};
    std::atomic_bool entered{false};
    PRISMA_UI_API::IVPrismaUI1* prisma = nullptr;   // another host for other mods' focus only

    // ---- setup -------------------------------------------------------------------------------
    bool start(const char* id, const char* display) {
        api = ml::RequestApi4();
        if (!api) { SKSE::log::warn("{}: Magelight UI not loaded (Magelight.dll): Haze UI pages unavailable", id); return false; }
        modId = id;
        ml::ModDesc d{};
        d.size = sizeof(d); d.modId = modId.c_str(); d.displayName = display;
        d.modVersion = ml::PackVersion(1, 1, 0); d.minHostVersion = kMinHost;
        d.callbackThread = ml::CallbackThread::GameThread; d.onEvent = &MagelightHost::event; d.user = this;
        const auto r = api->RegisterMod(&d, &mod);
        if (r != ml::Result::Ok) {
            SKSE::log::warn("{}: Magelight UI {} refused the mod ({}); needs 1.12.0+", id, api->hostVersion ? api->hostVersion : "?", int(r));
            api = nullptr; mod = 0; return false;
        }
        prisma = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
        SKSE::log::info("{}: Magelight UI {} (page thread {}), PrismaUI {}", id, api->hostVersion ? api->hostVersion : "?",
            api->QueryCapability("pagethread"), prisma ? "also loaded (focus check only)" : "absent");
        return true;
    }
    static std::string pagePath(const char* rel) {
        wchar_t buf[MAX_PATH]{};
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        auto p = std::filesystem::path(buf).parent_path() / L"Data" / L"PrismaUI" / L"views" / std::filesystem::u8path(rel ? rel : "");
        const auto u = p.u8string();
        return std::string(reinterpret_cast<const char*>(u.data()), u.size());
    }
    static bool inputPage(const std::string& name) { return name == "HazeModWorkbench" || name == "HazeWeaponWheel"; }

    Slot* slot(PrismaView v) { return v && v <= slots.size() ? slots[v - 1].get() : nullptr; }
    // Creates the Magelight view when the renderer is ready; applies what was recorded meanwhile. Caller holds lock.
    bool ensure(Slot& s) {
        if (s.real) return true;
        if (!api || s.failed) return false;
        ml::ViewDesc d{};
        d.size = sizeof(d); d.name = s.name.c_str(); d.htmlPath = s.path.c_str(); d.anchor = ml::Anchor::TopLeft;
        d.fullscreen = true; d.clickThrough = !s.interactive; d.startVisible = s.visible;
        d.layer = s.interactive ? ml::Layer::Panel : ml::Layer::Hud; d.uiScale = 0.0f; d.onDomReady = s.domReady;
        ml::ViewId v = 0;
        const auto r = api->CreateViewEx(mod, &d, &v);
        if (r == ml::Result::NotReady) return false;
        if (r != ml::Result::Ok || !v) {
            s.failed = true;
            const char* why = api->GetLastErrorMessage ? api->GetLastErrorMessage(mod) : "";
            SKSE::log::error("{}: Magelight view {} refused ({}): {}", modId, s.name, int(r), why ? why : "");
            return false;
        }
        s.real = v;
        api->SetViewOrder(v, static_cast<std::uint64_t>(std::max(s.order, 0)));
        if (s.scroll != 40) api->SetScrollStep(v, s.scroll);
        for (auto* l : s.listeners) api->RegisterJSListenerEx(v, l->name.c_str(), &MagelightHost::listen, l);
        SKSE::log::info("{}: Magelight view {} created ({})", modId, s.name, s.interactive ? "input page" : "HUD");
        return true;
    }
    ml::ViewId real(PrismaView v) { std::scoped_lock g(lock); auto s = slot(v); return s && ensure(*s) ? s->real : 0; }

    // ---- callbacks -----------------------------------------------------------------------------
    struct Job { PRISMA_UI_API::JSListenerCallback cb; std::string arg; };
    static void runJob(void* user) { std::unique_ptr<Job> j(static_cast<Job*>(user)); if (j->cb) j->cb(j->arg.c_str()); }
    static void listen(ml::ViewId, const char* arg, void* user);
    static void event(const ml::EventData* ev, void* user) {
        auto* h = static_cast<MagelightHost*>(user);
        if (!ev || !h) return;
        PrismaView v = 0;
        {
            std::scoped_lock g(h->lock);
            for (std::size_t i = 0; i < h->slots.size(); ++i) if (h->slots[i]->real && h->slots[i]->real == ev->view) v = i + 1;
        }
        switch (ev->type) {
        case ml::Event::UIModeEntered:
            if (v && v == h->focused.load()) h->entered = true;
            break;
        case ml::Event::UIModeExited:
        case ml::Event::UIModeRefused:
            // Only an exit Haze did not ask for: Unfocus clears focused first, and a stale exit of an earlier focus
            // (before UIModeEntered of the new one) is ignored.
            if (v && v == h->focused.load() && (h->entered.load() || ev->type == ml::Event::UIModeRefused)) {
                h->focused = 0; h->entered = false;
                ExitFn fn = nullptr;
                { std::scoped_lock g(h->lock); if (auto s = h->slot(v)) fn = s->onExit; }
                SKSE::log::info("{}: Magelight ended UI mode of {} ({})", h->modId, v, ev->detail ? ev->detail : "");
                if (fn) fn();
            }
            break;
        case ml::Event::ViewLoadFailed:
            SKSE::log::error("{}: page load failed: {}", h->modId, ev->detail ? ev->detail : "");
            break;
        case ml::Event::ConsoleMessage:
            if (ev->x >= 2) { static std::atomic<unsigned> n{0}; if (n++ < 32) SKSE::log::warn("{}: page error: {}", h->modId, ev->detail ? ev->detail : ""); }
            break;
        case ml::Event::RenderDead:
            SKSE::log::error("{}: Magelight overlay disabled itself (render fault): Haze UI pages off this session", h->modId);
            break;
        default: break;
        }
    }

    // ---- IVPrismaUI1 -----------------------------------------------------------------------------
    PrismaView CreateView(const char* htmlPath, PRISMA_UI_API::OnDomReadyCallback onDomReady = nullptr) noexcept override {
        if (!api) return 0;
        std::scoped_lock g(lock);
        auto s = std::make_unique<Slot>();
        const std::string rel = htmlPath ? htmlPath : "";
        s->name = rel.substr(0, rel.find_first_of("/\\"));
        s->path = pagePath(htmlPath);
        s->domReady = onDomReady;
        s->interactive = inputPage(s->name);
        slots.push_back(std::move(s));
        const PrismaView v = slots.size();
        if (!ensure(*slots.back()) && slots.back()->failed) { return 0; }
        if (!slots.back()->real) SKSE::log::info("{}: Magelight not ready, view {} will be created later", modId, slots.back()->name);
        return v;
    }
    void Invoke(PrismaView view, const char* script, PRISMA_UI_API::JSCallback callback = nullptr) noexcept override {
        const auto v = real(view); if (!v || !script) return;
        if (!callback) { api->InvokeJS(v, script); return; }
        api->EvalJS(v, script, [](ml::ViewId, const char* result, const char*, void* user) {
            reinterpret_cast<PRISMA_UI_API::JSCallback>(user)(result ? result : ""); }, reinterpret_cast<void*>(callback));
    }
    void InteropCall(PrismaView view, const char* functionName, const char* argument) noexcept override {
        const auto v = real(view); if (v && functionName) api->InteropCall(v, functionName, argument ? argument : "");
    }
    void RegisterJSListener(PrismaView view, const char* functionName, PRISMA_UI_API::JSListenerCallback callback) noexcept override {
        if (!api || !functionName || !callback) return;
        std::scoped_lock g(lock);
        auto s = slot(view); if (!s) return;
        auto* l = new Listener{functionName, callback};
        s->listeners.push_back(l);
        if (s->real) api->RegisterJSListenerEx(s->real, l->name.c_str(), &MagelightHost::listen, l);
        else ensure(*s);
    }
    bool HasFocus(PrismaView view) noexcept override { return api && view && focused.load() == view && api->GetUIModeOwner() == mod; }
    bool Focus(PrismaView view, bool pauseGame = false, bool = false) noexcept override {
        const auto v = real(view); if (!v) return false;
        { std::scoped_lock g(lock); auto s = slot(view); if (!s || !s->interactive) return false; }
        focused = view; entered = false;
        const std::uint32_t flags = (pauseGame ? ml::kUIModeFlagPause : 0u) | ml::kUIModeFlagNoTextEntry |
                                    ml::kUIModeFlagPassPolledKeys | ml::kUIModeFlagReclaim;
        const auto r = api->RequestUIMode(v, flags);
        if (r == ml::Result::Ok) return true;
        focused = 0;
        const char* why = api->GetLastErrorMessage ? api->GetLastErrorMessage(mod) : "";
        SKSE::log::warn("{}: UI mode refused ({}): {}", modId, int(r), why ? why : "");
        return false;
    }
    void Unfocus(PrismaView view) noexcept override {
        if (!api || !view) return;
        PrismaView expected = view;
        if (focused.compare_exchange_strong(expected, 0)) { entered = false; api->ReleaseUIMode(mod); }
    }
    void Show(PrismaView view) noexcept override { setVisible(view, true); }
    void Hide(PrismaView view) noexcept override { setVisible(view, false); }
    void setVisible(PrismaView view, bool on) {
        if (!api) return;
        std::scoped_lock g(lock);
        auto s = slot(view); if (!s) return;
        s->visible = on;
        if (ensure(*s)) api->ShowView(s->real, on);
    }
    bool IsHidden(PrismaView view) noexcept override { std::scoped_lock g(lock); auto s = slot(view); return !s || !s->visible; }
    int GetScrollingPixelSize(PrismaView view) noexcept override { std::scoped_lock g(lock); auto s = slot(view); return s ? s->scroll : 40; }
    void SetScrollingPixelSize(PrismaView view, int pixelSize) noexcept override {
        std::scoped_lock g(lock); auto s = slot(view); if (!s) return;
        s->scroll = pixelSize; if (s->real) api->SetScrollStep(s->real, pixelSize);
    }
    bool IsValid(PrismaView view) noexcept override {
        std::scoped_lock g(lock); auto s = slot(view);
        return s && !s->failed && (!s->real || (api && api->IsViewValid(s->real)));
    }
    void Destroy(PrismaView view) noexcept override {
        std::scoped_lock g(lock); auto s = slot(view); if (!s) return;
        if (s->real && api) api->DestroyView(s->real);
        s->real = 0; s->failed = true;
    }
    void SetOrder(PrismaView view, int order) noexcept override {
        std::scoped_lock g(lock); auto s = slot(view); if (!s) return;
        s->order = order; if (s->real) api->SetViewOrder(s->real, static_cast<std::uint64_t>(std::max(order, 0)));
    }
    int GetOrder(PrismaView view) noexcept override { std::scoped_lock g(lock); auto s = slot(view); return s ? s->order : 0; }
    void CreateInspectorView(PrismaView) noexcept override {}
    void SetInspectorVisibility(PrismaView view, bool visible) noexcept override { const auto v = real(view); if (v) api->ShowInspector(v, visible); }
    bool IsInspectorVisible(PrismaView view) noexcept override {
        const auto v = real(view); bool on = false; if (v) api->IsInspectorVisible(v, &on); return on;
    }
    void SetInspectorBounds(PrismaView, float, float, unsigned int, unsigned int) noexcept override {}
    bool HasAnyActiveFocus() noexcept override { return (api && api->IsUIModeActive()) || (prisma && prisma->HasAnyActiveFocus()); }
};

inline MagelightHost& host() { static MagelightHost h; return h; }
inline void MagelightHost::listen(ml::ViewId, const char* arg, void* user) {
    auto* l = static_cast<Listener*>(user);
    if (!l || !l->cb) return;
    auto* job = new Job{l->cb, arg ? arg : ""};
    auto& h = host();
    if (h.api && h.api->PostGameTask && h.api->PostGameTask(&MagelightHost::runJob, job) == ml::Result::Ok) return;
    runJob(job);   // the host refused the post (shutting down): run it here as PrismaUI did
}
// The Haze UI host for this DLL (registered once), or nullptr when Magelight UI 1.12+ is missing.
inline PRISMA_UI_API::IVPrismaUI1* acquire(const char* modId, const char* display) {
    static std::once_flag once;
    static bool ok = false;
    std::call_once(once, [&] { ok = host().start(modId, display); });
    return ok ? &host() : nullptr;
}
// Called on the game thread when Magelight ends UI mode of this view by itself.
inline void setExitHandler(PrismaView view, ExitFn fn) {
    auto& h = host();
    std::scoped_lock g(h.lock);
    if (auto s = h.slot(view)) s->onExit = fn;
}
}  // namespace hazeUI
