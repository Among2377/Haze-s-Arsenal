#pragma once
#include "ShotTransaction.h"
namespace hazeAkimbo {
// Bound once during runtime setup. The reader supplies the already-existing
// claimed transaction of the current session, so hand ownership cannot outlive
// a token, equip-owner transition, save/load boundary, or completed shot.
using ShotReader=ufg::ShotSnapshot(*)();
inline ShotReader readShot=nullptr;
inline bool leftFor(std::uint32_t weapon){
 const auto shot=readShot?readShot():ufg::ShotSnapshot{};
 return shot.token&&shot.claimed&&shot.ready&&shot.weapon==weapon&&shot.left;
}
}
