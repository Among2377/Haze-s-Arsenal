// CIF "Extra" (equipment collision) never selects anatomy.
#include "LocationalResolution.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
using namespace hazeLocation;
int main(){
 const std::vector<std::string> extra{"Extra"},none;
 // Weapon/shield mesh names that contain body tokens: unknown, no multiplier change.
 for(const char* node:{"WarAxeHead","SteelShieldBody","BowArm","DaggerNeck","Torch Hand","SPINE1"}){
  const auto r=resolve(node,"",extra);
  assert(r.region==Region::unknown&&r.detail==DetailRegion::none);
  for(unsigned c=0;c<6;++c)assert(resolvedMultiplier(c,false,r,Helmet::none,false,false)==multiplier(c,false,Region::unknown,Helmet::none,false,false));
 }
 // Before the fix these resolved by name: head / torso / arms.
 assert(classify("WarAxeHead")==Region::head&&classify("SteelShieldBody")==Region::torso&&classify("BowArm")==Region::arms);
 // A real body group alongside Extra keeps the CIF anatomy result.
 assert(resolve("NPC L Hand [LHnd]","ArmLeft",std::vector<std::string>{"ArmLeftLower","ArmLeft","Extra"}).detail==DetailRegion::leftHand);
 assert(resolve("NPC Head [Head]","",std::vector<std::string>{"Extra","Head"}).region==Region::head);
 // No CIF keys at all (non-CIF caller): legacy name classification is unchanged.
 assert(resolve("NPC Head [Head]","",none).region==Region::head);
 assert(resolve("WarAxeHead","",none).region==Region::head);
 std::cout<<"CIF Extra equipment nodes stay unknown; anatomy and legacy paths unchanged\n";
}
