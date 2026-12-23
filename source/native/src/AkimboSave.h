#pragma once
#include "Magazine.h"
#include <algorithm>
#include <cstdint>
namespace hazeAkimbo {
// The exact v3 UFGX left-magazine suffix; HAKL wraps it in weapon/ammo IDs.
// No runtime pointers, transient reload/authorization, or inferred ammo type.
struct SavedMagazine {std::int32_t loaded=0;std::uint32_t sequence=0,shots=0,flags=0;};
struct SavedLeft {std::uint32_t weapon=0;SavedMagazine magazine;std::uint32_t ammo=0;};
static_assert(sizeof(SavedMagazine)==16&&sizeof(SavedLeft)==24);
inline SavedMagazine saveMagazine(const ufg::Magazine& m,bool reset=false){return {reset?0:m.loaded,m.sequence,m.shots,m.fault?1u:0u};}
inline void restoreMagazine(ufg::Magazine& m,SavedMagazine saved,bool provenAmmo,std::uint32_t previous=0){
 m.restore(provenAmmo?saved.loaded:0,std::max(previous,saved.sequence),saved.shots,(saved.flags&1u)!=0);
}
}
