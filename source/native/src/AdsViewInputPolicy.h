#pragma once
#include <array>
#include <cstdint>
#include <string_view>
namespace hazeADS {
constexpr bool viewAction(std::string_view name){return name=="Toggle POV"||name=="Zoom In"||name=="Zoom Out";}
// Each engine receiver owns its own swallowed gesture. An up after ADS ends
// must not reach a receiver that did not receive the down. Wheel down events
// have no paired up; a fresh down outside ADS retires that old gesture.
struct ViewInputFence {
 std::array<std::uint64_t,16> keys{};unsigned count=0;
 void reset(){count=0;}
 bool consume(bool locked,std::string_view action,std::uint64_t key,bool down,bool up){
  if(!viewAction(action))return false;
  unsigned at=0;while(at<count&&keys[at]!=key)++at;
  const bool had=at<count;
  if(!locked&&down){if(had)keys[at]=keys[--count];return false;}
  if(locked&&!had&&!up&&count<keys.size())keys[count++]=key;
  if(up&&had)keys[at]=keys[--count];
  return locked||had;
 }
};
}
