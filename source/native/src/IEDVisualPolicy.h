#pragma once
#include <cstdint>
namespace hazeIEDPolicy {
// No fallback to last-equipped identity: two copies are ambiguous even when
// only one is favorited, or when both happen to carry the same attachments.
constexpr bool unique(int total,int listed,int marked,bool validOwner) {
 return total==1&&listed==1&&marked==1&&validOwner;
}
}
