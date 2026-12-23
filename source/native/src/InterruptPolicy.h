#pragma once
#include <string_view>
namespace ufg {
// A fresh press resumes ONLY an interrupted bolt. Reload remains magazine-only.
inline bool resumeBoltClick(bool down,bool fresh,bool bolt,bool usable,bool busy,bool needed,bool blocked) {
    return down&&fresh&&bolt&&usable&&!busy&&needed&&blocked;
}

inline bool dodgeStart(std::string_view tag){return tag=="tkdr_dodgestart"||tag=="tkdodgeforward"||tag=="tkdodgeback"||tag=="tkdodgeleft"||tag=="tkdodgeright";}
inline bool externalInterrupt(std::string_view tag){return dodgeStart(tag)||tag=="staggerstart"||tag=="weaponsheathe"||tag=="bashstart";}
}
