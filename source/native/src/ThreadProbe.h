#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <atomic>
// (G21-F03, diagnostic only): which thread runs the player's launch/hit/bash hooks, where the
// existing perks cast spells and change actor values directly. Bounded to the first 3 samples per path and
// thread kind (main / other); no behaviour change. Remove once the threading question is answered.
// (diagnostic only): also the save/load/revert callbacks (with the Papyrus VM's frozen
// flag at save time), the VM's AuthorizeShot, and the threads delivering equip and animation graph events. Evidence for
// the thread contract game test T7; nothing here changes behaviour.
namespace hazeThreadProbe {
enum Path : unsigned { launch, hit, bash, save, load, revert, authorize, equipEvent, graphEvent, count };
inline std::atomic_uint samples[count][2]{};
inline bool take(Path path, std::uint32_t& id, std::uint32_t& mainId, bool& onMain) {
 auto main = RE::Main::GetSingleton();
 id = GetCurrentThreadId(); mainId = main ? main->threadID : 0u; onMain = main && main->threadID == id;
 auto& seen = samples[path][onMain ? 0u : 1u];
 return seen.load(std::memory_order_relaxed) < 3 && seen.fetch_add(1, std::memory_order_relaxed) < 3;
}
inline constexpr const char* names[count]{"launch", "hit", "bash", "save", "load", "revert", "authorize", "equipEvent", "graphEvent"};
inline void sample(Path path) {
 std::uint32_t id = 0, mainId = 0; bool onMain = false;
 if (!take(path, id, mainId, onMain)) return;
 HAZE_DIAG_INFO("Haze thread probe path={} thread={} main={} onMain={}", names[path], id, mainId, onMain);
}
// Save callback: also whether the Papyrus VM reports itself frozen (SkyrimVM isFrozen, read without its lock: a
// diagnostic value only). A frozen VM at save time would mean no AuthorizeShot can run during the save.
inline void sampleSave() {
 std::uint32_t id = 0, mainId = 0; bool onMain = false;
 if (!take(save, id, mainId, onMain)) return;
 auto vm = RE::SkyrimVM::GetSingleton();
 const auto frozen = vm ? vm->GetVMRuntimeData().isFrozen : 0u;
 HAZE_DIAG_INFO("Haze thread probe path=save thread={} main={} onMain={} vmFrozen={}", id, mainId, onMain, frozen);
}
}
