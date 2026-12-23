#pragma once
// inventory icon of a class-changed instance (R4, e.g.
// a SCAR-H with an assault receiver). The optional Haze icons (InventoryInjector rules, Interface/HazeArsenal/InventoryIcons.swf)
// assign the icon per weapon FORM; InventoryInjector has no per-instance condition. This SKSE inventory callback sets the same
// iconSource / iconLabel fields on the item entry of an instance whose class differs from its gun's own. Installed only when
// the icon file and InventoryInjector are present. Reads only (hazeModRuntime under its recursive lock).
#include "ModRuntime.h"
#include "DiagLog.h"
#include <filesystem>

namespace hazeClassIcons {
inline bool installed = false;
inline unsigned applied = 0;
// Labels of HazeArsenal/InventoryIcons.swf (the optional icon module's InventoryInjector rules).
inline const char* label(unsigned cls) {
    static constexpr const char* names[]{"AssaultRifle", "SMG", "Pistol", "DMR", "BoltAction", "Shotgun"};
    return cls < 6 ? names[cls] : nullptr;
}
// InventoryInjector reads keywords from the FORM, so its form rule won over the entry. The class icon
// stays on the entry as hazeIconSource / hazeIconLabel and is put back after _global.InventoryIconSetter.processList.
inline unsigned wrapLogs = 0;
inline void reapply(const RE::GFxValue& list) {
    RE::GFxValue entries; if (!list.IsObject()) return;
    if (list.IsArray()) entries = list; else if (!list.GetMember("_entryList", &entries) || !entries.IsArray()) return;
    for (std::uint32_t i = 0, n = entries.GetArraySize(); i < n; ++i) {
        RE::GFxValue e, label, source; if (!entries.GetElement(i, &e) || !e.IsObject()) continue;
        if (!e.GetMember("hazeIconLabel", &label) || !label.IsString()) continue;
        e.SetMember("iconLabel", label); if (e.GetMember("hazeIconSource", &source) && source.IsString()) e.SetMember("iconSource", source);
    }
}
// InventoryInjector replaces _global.InventoryIconSetter.prototype.processList (a method of the setter
// instance), so the wrap sits on the prototype and calls the original on the same `this`.
inline unsigned callLogs = 0;
class ProcessListWrap : public RE::GFxFunctionHandler {
public:
    void Call(Params& a) override {
        if (!a.thisPtr || !a.thisPtr->IsObject()) return;
        RE::GFxValue result; a.thisPtr->Invoke("hazeProcessListOriginal", &result, a.args, a.argCount);
        if (a.retVal) *a.retVal = result;
        for (std::uint32_t i = 0; i < a.argCount; ++i) reapply(a.args[i]);
        if (hazeDiagOn() && callLogs++ < 8) SKSE::log::info("Class icon: processList ran - class icons put back");
    }
};
inline void wrapProcessList(RE::GFxMovieView* view) {
    if (!view) return;
    RE::GFxValue setter, mark, original; if (!view->GetVariable(&setter, "_global.InventoryIconSetter.prototype") || !setter.IsObject()) {
        if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: InventoryIconSetter.prototype not found - not wrapped"); return; }
    if (setter.GetMember("hazeProcessListOriginal", &mark) && !mark.IsUndefined()) return;   // this movie is wrapped
    if (!setter.GetMember("processList", &original) || original.IsUndefined()) { if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: prototype.processList not found - not wrapped"); return; }
    static RE::GPtr<ProcessListWrap> handler{new ProcessListWrap};
    RE::GFxValue fn; view->CreateFunction(&fn, handler.get());
    setter.SetMember("hazeProcessListOriginal", original); setter.SetMember("processList", fn);
    if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: InventoryIconSetter.prototype.processList wrapped (class icons after the rules)");
}
// InventoryInjector draws the icon in InventoryListEntry.formatItemIcon from the entry's iconSource /
// iconLabel, and Improved caches the icon pass (the processList wrap ran once in eight menus) - the class icon goes on the
// entry object right before every draw.
inline unsigned drawLogs = 0;
inline bool fixEntry(RE::GFxValue e) {
    RE::GFxValue label, source; if (!e.IsObject() || !e.GetMember("hazeIconLabel", &label) || !label.IsString()) return false;
    e.SetMember("iconLabel", label); if (e.GetMember("hazeIconSource", &source) && source.IsString()) e.SetMember("iconSource", source);
    return true;
}
class FormatIconWrap : public RE::GFxFunctionHandler {
public:
    void Call(Params& a) override {
        if (!a.thisPtr || !a.thisPtr->IsObject()) return;
        bool fixed = false; for (std::uint32_t i = 0; i < a.argCount; ++i) fixed |= fixEntry(a.args[i]);
        RE::GFxValue result; a.thisPtr->Invoke("hazeFormatItemIconOriginal", &result, a.args, a.argCount);
        if (a.retVal) *a.retVal = result;
        if (fixed && hazeDiagOn() && drawLogs++ < 8) SKSE::log::info("Class icon: formatItemIcon drew a class icon");
    }
};
inline void wrapFormatIcon(RE::GFxMovieView* view) {
    if (!view) return;
    RE::GFxValue proto, mark, original; if (!view->GetVariable(&proto, "_global.InventoryListEntry.prototype") || !proto.IsObject()) {
        if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: InventoryListEntry.prototype not found - draw not wrapped"); return; }
    if (proto.GetMember("hazeFormatItemIconOriginal", &mark) && !mark.IsUndefined()) return;
    if (!proto.GetMember("formatItemIcon", &original) || original.IsUndefined()) { if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: formatItemIcon not found - draw not wrapped"); return; }
    static RE::GPtr<FormatIconWrap> handler{new FormatIconWrap};
    RE::GFxValue fn; view->CreateFunction(&fn, handler.get());
    proto.SetMember("hazeFormatItemIconOriginal", original); proto.SetMember("formatItemIcon", fn);
    if (hazeDiagOn() && wrapLogs++ < 8) SKSE::log::info("Class icon: InventoryListEntry.prototype.formatItemIcon wrapped");
}
inline void onItem(RE::GFxMovieView* view, RE::GFxValue* object, RE::InventoryEntryData* item) {
    if (!installed || !object || !object->IsObject() || !item || !item->object || !item->extraLists) return;
    const auto weapon = item->object->As<RE::TESObjectWEAP>(); if (!weapon) return;
    std::scoped_lock guard(hazeModRuntime::lock);
    const auto row = hazeModRuntime::rowOf(weapon); if (!row) return;
    for (auto x : *item->extraLists) {
        const auto in = hazeModRuntime::find(hazeModRuntime::idOf(x)); if (!in) continue;
        const auto cls = hazeModRuntime::modifiersOf(*in).cls;
        if (!cls || *cls >= hazeInstance::classCount) return;
        const auto slot = hazeRegistry::slotOf(weapon);
        const unsigned own = slot ? hazePacks::classOf(*slot, hazeModRuntime::gunRow(weapon, *row).cal) : hazeModRuntime::gunRow(weapon, *row).cal;
        if (*cls == own) return;
        const char* l = label(*cls); if (!l) return;
        // InventoryInjector sets icons later (SkyUI processList) by its rules, matched on the entry's members. A
        // keyword on the entry selects the core file's last rules (HazeInstanceClass_<tag>, later rules win).
        static constexpr const char* tags[]{"AR", "SMG", "HG", "DMR", "SR", "SG"};
        const std::string keyword = std::string("HazeInstanceClass_") + tags[*cls];
        RE::GFxValue keywords; object->GetMember("keywords", &keywords);
        if (!keywords.IsObject() && view) { view->CreateObject(&keywords); object->SetMember("keywords", keywords); }
        if (keywords.IsObject()) keywords.SetMember(keyword.c_str(), true);
        // review L6: the "Shotgun" label lives in ShotgunIcons.swf (without InventoryInjector's rules)
        const char* source = *cls == 5 ? "HazeArsenal/ShotgunIcons.swf" : "HazeArsenal/InventoryIcons.swf";
        object->SetMember("iconSource", source);
        object->SetMember("iconLabel", l);
        object->SetMember("hazeIconSource", source); object->SetMember("hazeIconLabel", l);   // put back after the rules
        wrapProcessList(view); wrapFormatIcon(view);
        if (hazeDiagOn() && applied++ < 8) SKSE::log::info("Class icon: {:08X} instance class {} -> {} (keyword {})", weapon->GetFormID(), *cls, l, keyword);
        return;
    }
}
inline void install() {
    std::error_code ec;
    const bool icons = std::filesystem::exists("Data/Interface/HazeArsenal/InventoryIcons.swf", ec);
    const bool injector = std::filesystem::exists("Data/SKSE/Plugins/InventoryInjector.dll", ec);
    auto scaleform = SKSE::GetScaleformInterface();
    installed = icons && injector && scaleform;
    if (installed) scaleform->Register(onItem);
    SKSE::log::info("Class icons for class-changed guns: {} (icons {}, InventoryInjector {})", installed ? "on" : "off", icons, injector);
}
}
