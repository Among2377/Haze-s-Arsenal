#include "../src/AkimboScenePolicy.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
namespace S=hazeAkimboScene;
int checks=0;
void check(bool pass,const char* label){if(!pass){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}++checks;}
struct Node {
 std::string name;Node* parent=nullptr;std::vector<Node*> children;
 explicit Node(const char* n):name(n){}
 Node& add(Node& n){n.parent=this;children.push_back(&n);return n;}
};
Node* find(Node* n,std::string_view name){if(!n)return nullptr;if(n->name==name)return n;for(auto c:n->children)if(auto found=find(c,name))return found;return nullptr;}
const auto parent=[](Node* n){return n->parent;};
const auto name=[](Node* n){return std::string_view(n->name);};
const auto children=[](Node* n,auto visit){for(auto c:n->children)visit(c);};
int main(){
 check(S::hand("ADD")==S::Hand::right,"legacy ADD remains right");
 check(S::hand("ADDL")==S::Hand::left,"new ADDL explicitly selects left");
 for(auto bad:{"ADD_L","addl","VISUAL","SHOW","HIDE","FRAME",""})check(!S::hand(bad),"unrelated or unknown opcode is not an attachment");
 check(S::attachPrefix(S::Hand::right)=="HazeAttach|","legacy owned prefix unchanged");
 check(S::attachPrefix(S::Hand::left)=="HazeAttachL|","left clone ownership distinct from original and right");
 Node scene("Actor3D"),rHip("HazeRightHip"),lHip("HazeLeftHip"),iedR("HazeAkimboRightMuzzle"),iedL("HazeAkimboLeftMuzzle");
 scene.add(rHip).add(iedR);scene.add(lHip).add(iedL);
 Node rHand("RightHand"),biped("CrossbowPartClone"),original("OriginalModel"),oldMarker("HazeAkimboRightMuzzle");
 scene.add(rHand).add(biped).add(original).add(oldMarker);
 Node replacement("HazeVisual|Haze\\Akimbo\\M1911Right.nif"),right("HazeAkimboRightMuzzle");biped.add(replacement).add(right);
 Node lHand("LeftHand"),magic("NPC L MagicNode [LMag]"),leftRoot("HazeAkimboLeftRoot"),left("HazeAkimboLeftMuzzle");
 scene.add(lHand).add(magic).add(leftRoot).add(left);
 check(find(&scene,S::rightMarkerName)==&iedR&&find(&scene,S::leftMarkerName)==&iedL,"fixture exposes old whole-actor marker ambiguity");
 auto active=S::activeRightModel(&biped,children,name);
 check(active==&replacement,"replacement subtree selected over culled original marker");
 check(S::heldMarker(&scene,active,&magic,false,find,parent)==&right,"right muzzle ignores same-name IED and culled original");
 check(S::heldMarker(&scene,active,&magic,true,find,parent)==&left,"left muzzle uses actual magic subtree, not IED");
 check(S::underLeftMagic(&leftRoot,&scene,parent,name),"actual left model belongs to its holding magic node");
 check(!S::underLeftMagic(&iedL,&scene,parent,name),"left hip IED model is never an attachment target");
 check(S::heldMarker<Node>(&scene,nullptr,&magic,false,find,parent)==nullptr,"missing held right does not fall back to IED");
 check(S::heldMarker<Node>(&scene,active,nullptr,true,find,parent)==nullptr,"missing actual magic does not fall back to IED");
 Node noArtMagic("NPC L MagicNode [LMag]");scene.add(noArtMagic);
 check(S::heldMarker(&scene,active,&noArtMagic,true,find,parent)==nullptr,"not-yet-created art rejects instead of using body marker");
 Node fp("FirstPerson3D"),fpHand("LeftHand"),fpMagic("NPC L MagicNode [LMag]"),fpClone("HazeAkimboFirstPersonLeft"),fpLeftRoot("HazeAkimboLeftRoot"),fpLeft("HazeAkimboLeftMuzzle");
 fp.add(fpHand).add(fpMagic).add(fpClone).add(fpLeftRoot).add(fpLeft);
 Node fpRHand("RightHand"),fpBiped("CrossbowPartClone"),fpReplacement("HazeVisual|First"),fpRight("HazeAkimboRightMuzzle");fp.add(fpRHand).add(fpBiped).add(fpReplacement).add(fpRight);
 check(S::underLeftMagic(&fpLeftRoot,&fp,parent,name),"FP own clone shares actual holding-node ownership");
 check(!S::underLeftMagic(&fpLeftRoot,&scene,parent,name),"FP target cannot be reused for third person");
 check(!S::underLeftMagic(&leftRoot,&fp,parent,name),"third person target cannot be reused for first person");
 check(S::heldMarker(&fp,&fpReplacement,&fpMagic,true,find,parent)==&fpLeft,"FP left uses FP node");
 check(S::heldMarker(&fp,&fpReplacement,&fpMagic,false,find,parent)==&fpRight,"FP right uses FP biped replacement");
 check(S::heldMarker(&fp,&replacement,&magic,false,find,parent)==nullptr,"opposite-view right model rejected");
 check(S::heldMarker(&fp,&replacement,&magic,true,find,parent)==nullptr,"opposite-view magic rejected");
 // An observed engine FP ArtObject has the same checked ownership as our clone.
 Node observed("HazeAkimboLeftRoot");fpMagic.add(observed);
 check(S::underLeftMagic(&observed,&fp,parent,name),"observed engine FP model also allowed");
 Node detached("HazeAkimboLeftRoot");
 check(!S::underLeftMagic(&detached,&fp,parent,name),"detached old model is not a live target");
 check(!S::underLeftMagic<Node>(nullptr,&fp,parent,name)&&!S::underLeftMagic<Node>(&detached,nullptr,parent,name),"null and absent rigs reject");
 check(S::activeRightModel<Node>(nullptr,children,name)==nullptr,"null biped root rejected");
 Node plain("OriginalWeapon");check(S::activeRightModel(&plain,children,name)==&plain,"unchanged original model fallback remains available");
 check(!S::beneath<Node>(&plain,nullptr,parent),"no ancestor never authorizes a model");
 Node cycleA("CycleA"),cycleB("CycleB");cycleA.parent=&cycleB;cycleB.parent=&cycleA;
 check(!S::beneath(&cycleA,&scene,parent)&&!S::underLeftMagic(&cycleA,&scene,parent,name),"malformed parent cycles are bounded");
 S::ProbeBudget probe;const auto zero=S::ProbeBudget::Clock::time_point{};unsigned probes=0;
 for(unsigned ms=0;ms<1000;++ms)if(probe.acquire(zero+std::chrono::milliseconds(ms)))++probes;
 check(probes==4,"missing art lookup limited to four per second");
 check(!probe.acquire(zero+std::chrono::milliseconds(999)),"same context cannot repeatedly retry");
 probe.reset();check(probe.acquire(zero+std::chrono::milliseconds(999)),"new equip scene or session can immediately retry");
 std::printf("akimbo scene: %d checks passed\n",checks);
}
