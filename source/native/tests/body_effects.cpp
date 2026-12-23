// perk-driven body-hit add-on decisions (pure policy). Unknown never fires.
#include "../src/BodyEffectPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace hazeEffects;
// Example shape only (a future perk would fill this): pistol leg hit -> slow.
static Spec pistolLegSlow(){Spec s;s.enabled=true;s.kind=Kind::slow;s.parts=bit(Part::legs);s.classes=1u<<2;s.chance=.5f;s.magnitude=30;s.duration=3;s.cooldown=6;s.spell=0x123;return s;}
static Conditions legHit(unsigned cls=2){Conditions c;c.partKnown=true;c.part=Part::legs;c.cls=cls;c.wear=hazeHit::ArmorClass::none;c.critical=Tri::no;c.sneak=Tri::no;c.blockKnown=true;return c;}
static void filters(){
 const auto s=pistolLegSlow();const auto c=legHit();
 assert(decide(Spec{},c,0)==Reason::off);                       // default request is OFF
 {auto y=s;y.kind=Kind::none;assert(decide(y,c,0)==Reason::invalidSpec);}
 assert(decide(s,c,.49f)==Reason::fire&&decide(s,c,.5f)==Reason::chance);
 for(float bad:{-0.1f,1.f,std::numeric_limits<float>::quiet_NaN()})assert(decide(s,c,bad)==Reason::chance);
 {auto x=c;x.partKnown=false;assert(decide(s,x,0)==Reason::partUnknown);}   // unconfirmed CIF location
 {auto x=c;x.part=Part::arms;assert(decide(s,x,0)==Reason::part);}
 {auto x=c;x.cls=3;assert(decide(s,x,0)==Reason::cls);x.cls=6;assert(decide(s,x,0)==Reason::cls);}
 // parts=0 / classes=0: the perk does not care (even an unknown location passes).
 {auto y=s;y.parts=0;y.classes=0;auto x=c;x.partKnown=false;x.cls=6;assert(decide(y,x,0)==Reason::fire);}
 {auto y=s;y.immune=Immune::dragon|Immune::essential;auto x=c;x.immune=Immune::essential;assert(decide(y,x,0)==Reason::immune);x.immune=Immune::undead;assert(decide(y,x,0)==Reason::fire);}
 {auto y=s;y.need=critical;auto x=c;assert(decide(y,x,0)==Reason::requirement);x.critical=Tri::unknown;assert(decide(y,x,0)==Reason::requirement);x.critical=Tri::yes;assert(decide(y,x,0)==Reason::fire);}
 {auto y=s;y.need=sneak;auto x=c;x.sneak=Tri::unknown;assert(decide(y,x,0)==Reason::requirement);x.sneak=Tri::yes;assert(decide(y,x,0)==Reason::fire);}
 {auto y=s;y.need=partUnarmored;auto x=c;assert(decide(y,x,0)==Reason::fire);
  for(auto w:{hazeHit::ArmorClass::unknown,hazeHit::ArmorClass::cloth,hazeHit::ArmorClass::light,hazeHit::ArmorClass::heavy,hazeHit::ArmorClass::mixed}){x.wear=w;assert(decide(y,x,0)==Reason::requirement);}}
 {auto y=s;y.need=partLightOrNone;auto x=c;for(auto w:{hazeHit::ArmorClass::none,hazeHit::ArmorClass::cloth,hazeHit::ArmorClass::light}){x.wear=w;assert(decide(y,x,0)==Reason::fire);}
  for(auto w:{hazeHit::ArmorClass::unknown,hazeHit::ArmorClass::heavy,hazeHit::ArmorClass::mixed}){x.wear=w;assert(decide(y,x,0)==Reason::requirement);}}
 {auto y=s;y.need=notBlocked;auto x=c;assert(decide(y,x,0)==Reason::fire);x.blockKnown=false;assert(decide(y,x,0)==Reason::requirement);x.blockKnown=true;x.block=hazeHit::Block::shield;assert(decide(y,x,0)==Reason::requirement);}
 for(auto mutate:{+[](Spec& y){y.chance=1.5f;},+[](Spec& y){y.duration=-1;},+[](Spec& y){y.duration=std::numeric_limits<float>::infinity();},+[](Spec& y){y.cooldown=std::nanf("");},+[](Spec& y){y.maxStacks=0;},+[](Spec& y){y.kind=Kind::count;}}){auto y=s;mutate(y);assert(decide(y,c,0)==Reason::invalidSpec);}
}
static void admission(){
 // Shotgun shell: 8 pellets x 2 targets, one perk request -> exactly one roll per target.
 hazeHit::ShotTargetOnce<64> once;Cooldowns<64> cd;
 auto s=pistolLegSlow();s.classes=1u<<5;s.chance=1;s.cooldown=0;
 int rolls=0,fired=0;auto roll=[&]{++rolls;return 0.f;};
 for(std::uint32_t target:{0x10u,0x11u})for(int pellet=0;pellet<8;++pellet)
  fired+=admit(s,legHit(5),500,target,1+pellet*.001,once,cd,roll)==Reason::fire;
 assert(fired==2&&rolls==2);
 // A pellet that fails the part filter does not consume the attempt; a later leg pellet can.
 {hazeHit::ShotTargetOnce<8> o;Cooldowns<8> k;int r=0;auto x=legHit(5);x.part=Part::torso;
  assert(admit(s,x,600,0x20,1,o,k,[&]{++r;return 0.f;})==Reason::part&&r==0);
  assert(admit(s,legHit(5),600,0x20,1.001,o,k,[&]{++r;return 0.f;})==Reason::fire&&r==1);}
 // A failed chance roll still consumes the shot (no re-roll from later pellets).
 {hazeHit::ShotTargetOnce<8> o;Cooldowns<8> k;auto y=s;y.chance=.5f;
  assert(admit(y,legHit(5),700,0x30,1,o,k,[]{return .9f;})==Reason::chance);
  assert(admit(y,legHit(5),700,0x30,1.001,o,k,[]{return 0.f;})==Reason::duplicate);
  assert(admit(y,legHit(5),701,0x30,1.2,o,k,[]{return 0.f;})==Reason::fire);}           // next shell rolls again
 // Two kinds on one shell/target are independent; cooldown per target x kind.
 {hazeHit::ShotTargetOnce<8> o;Cooldowns<8> k;auto a=s;a.cooldown=10;auto b=a;b.kind=Kind::knockdown;
  assert(admit(a,legHit(5),800,0x40,1,o,k,[]{return 0.f;})==Reason::fire&&admit(b,legHit(5),800,0x40,1,o,k,[]{return 0.f;})==Reason::fire);
  assert(admit(a,legHit(5),801,0x40,5,o,k,[]{return 0.f;})==Reason::cooldown);          // next shot, cooldown running
  assert(admit(a,legHit(5),802,0x40,11,o,k,[]{return 0.f;})==Reason::fire);}
 // Saturated once table: the add-on is skipped (damage is never asked).
 {hazeHit::ShotTargetOnce<1> o;Cooldowns<8> k;
  assert(admit(s,legHit(5),900,0x50,1,o,k,[]{return 0.f;})==Reason::fire);
  assert(admit(s,legHit(5),901,0x51,1.1,o,k,[]{return 0.f;})==Reason::duplicate&&o.refusedSaturated==1);}
 // Cooldown table saturation.
 {hazeHit::ShotTargetOnce<8> o;Cooldowns<1> k;auto a=s;a.cooldown=10;
  assert(admit(a,legHit(5),1,0x60,1,o,k,[]{return 0.f;})==Reason::fire);
  assert(admit(a,legHit(5),2,0x61,1,o,k,[]{return 0.f;})==Reason::cooldown&&k.refusedSaturated==1);}
 Requests<2> list;assert(list.add(s)&&list.add(s)&&!list.add(s)&&list.size==2);
}
static void cooldownsAndStacking(){
 Cooldowns<2> cd;
 assert(cd.start(1,Kind::slow,0,6)&&!cd.start(1,Kind::slow,5.9,6)&&cd.start(1,Kind::bleed,1,6)&&!cd.start(2,Kind::slow,1,6)&&cd.refusedSaturated==1);
 assert(cd.start(1,Kind::slow,6.0,6));
 assert(cd.start(3,Kind::slow,20,0)&&cd.ready(3,Kind::slow,20));
 assert(!cd.start(0,Kind::slow,0,1)&&!cd.start(1,Kind::none,0,1)&&!cd.start(4,Kind::slow,std::nan(""),1)&&!cd.start(4,Kind::slow,0,-1));
 cd.clear();assert(cd.start(2,Kind::slow,0,6)&&cd.refusedSaturated==0);
 assert(stacked(Stack::refresh,.5f,.3f,1,3)==.3f&&stacked(Stack::strongest,.5f,.3f,1,3)==.5f&&stacked(Stack::strongest,.2f,.3f,1,3)==.3f);
 assert(stacked(Stack::add,.3f,.3f,1,3)==.6f&&stacked(Stack::add,.9f,.3f,3,3)==.9f&&stacked(Stack::refresh,.5f,std::nanf(""),1,1)==.5f);
}
static void vanillaStagger(){
 assert(scaledStagger(.5f,1.5f)==.75f&&scaledStagger(.5f,1.f,.25f)==.75f);
 assert(scaledStagger(0,2)==0&&scaledStagger(0,2,.5f)==.5f);          // no stagger stays none unless a flat amount is added
 assert(scaledStagger(3,2)==4&&scaledStagger(5,2)==5);                 // capped; never lowers a value already above the cap
 assert(scaledStagger(.5f,std::nanf(""))==.5f&&scaledStagger(.5f,-1)==.5f&&scaledStagger(.5f,1,-1)==.5f);
 assert(std::isnan(scaledStagger(std::nanf(""),2)));
}
static void malformedRequests(){
 // F3: unsupported public representations must fail closed,
 // before an admission claim or a chance roll. These replace observation-only
 // checks of the previous candidate's ignored bits and malformed spell data.
 const auto base=pistolLegSlow();const auto c=legHit();
 for(auto mutate:{+[](Spec& s){s.need=1u<<15;},+[](Spec& s){s.immune=1u<<15;},
                  +[](Spec& s){s.parts=1u<<15;},+[](Spec& s){s.classes=1u<<7;},
                  +[](Spec& s){s.stack=static_cast<Stack>(255);},+[](Spec& s){s.kind=static_cast<Kind>(255);}}){
  auto s=base;mutate(s);assert(!s.valid()&&filter(s,c)==Reason::invalidSpec);
  hazeHit::ShotTargetOnce<2> once;Cooldowns<2> cds;int rolls=0;
  assert(admit(s,c,42,7,1,once,cds,[&]{++rolls;return 0.f;})==Reason::invalidSpec&&rolls==0);
  assert(admit(base,c,42,7,1,once,cds,[&]{++rolls;return 0.f;})==Reason::fire&&rolls==1);
 }
 // Every unsupported bit is rejected; known masks remain usable together.
 for(unsigned i=0;i<16;++i){
  auto s=base;s.need=std::uint16_t(1u<<i);assert(s.valid()==bool(s.need&knownRequirements));
  s=base;s.immune=std::uint16_t(1u<<i);assert(s.valid()==bool(s.immune&knownImmunities));
  s=base;s.parts=std::uint16_t(1u<<i);assert(s.valid()==bool(s.parts&knownParts));
 }
 for(unsigned i=0;i<8;++i){auto s=base;s.classes=std::uint8_t(1u<<i);assert(s.valid()==bool(s.classes&knownClasses));}
 {auto s=base;s.need=knownRequirements;s.immune=knownImmunities;s.parts=knownParts;s.classes=knownClasses;assert(s.valid());}
 for(Kind kind:{Kind::slow,Kind::weaken,Kind::bleed}){
  auto s=base;s.kind=kind;assert(s.valid());s.spell=0;assert(!s.valid());
  s=base;s.kind=kind;s.duration=0;assert(!s.valid());s=base;s.kind=kind;s.magnitude=0;assert(!s.valid());
 }
 for(Kind kind:{Kind::stamina,Kind::magicka}){auto s=base;s.kind=kind;s.spell=0;s.duration=0;assert(s.valid());s.magnitude=0;assert(!s.valid());}
 for(Kind kind:{Kind::castInterrupt,Kind::knockdown}){auto s=base;s.kind=kind;s.spell=0;s.duration=0;s.magnitude=0;assert(s.valid());}
 for(auto mutate:{+[](Conditions& x){x.part=static_cast<Part>(255);},+[](Conditions& x){x.cls=7;},
                  +[](Conditions& x){x.critical=static_cast<Tri>(255);},+[](Conditions& x){x.sneak=static_cast<Tri>(255);},
                  +[](Conditions& x){x.wear=static_cast<hazeHit::ArmorClass>(255);},
                  +[](Conditions& x){x.block=static_cast<hazeHit::Block>(255);},+[](Conditions& x){x.immune=1u<<15;}}){
  auto x=c;mutate(x);assert(!x.valid()&&filter(base,x)==Reason::invalidConditions);
  hazeHit::ShotTargetOnce<2> once;Cooldowns<2> cds;int rolls=0;
  assert(admit(base,x,42,7,1,once,cds,[&]{++rolls;return 0.f;})==Reason::invalidConditions&&rolls==0);
  assert(admit(base,c,42,7,1,once,cds,[&]{++rolls;return 0.f;})==Reason::fire&&rolls==1);
 }
 assert(bit(Part::count)==0&&bit(static_cast<Part>(255))==0);
 Requests<2> requests;assert(requests.boundedSize()==0);assert(requests.add(base));assert(requests.boundedSize()==1);
 requests.size=std::numeric_limits<std::size_t>::max();assert(requests.boundedSize()==2&&!requests.add(base));
 std::size_t visited=0;for(std::size_t i=0;i<requests.boundedSize();++i){(void)requests.items[i];++visited;}assert(visited==2);
 Requests<0> zero;zero.size=1;assert(zero.boundedSize()==0&&!zero.add(base));
}
static void finiteStacking(){
 const float big=std::numeric_limits<float>::max();
 // Rejection retains the existing finite strength; no guessed clamp/stack cap.
 assert(stacked(Stack::add,big,big,1,3)==big&&std::isfinite(stacked(Stack::add,big,big,1,3)));
 assert(stacked(Stack::add,big/4,big/4,1,3)==big/2);
 for(float invalid:{std::nanf(""),std::numeric_limits<float>::infinity(),-1.f}){
  assert(stacked(Stack::add,.5f,invalid,1,3)==.5f);
  assert(stacked(Stack::add,invalid,.5f,1,3)==.5f);
 }
 assert(stacked(static_cast<Stack>(255),.5f,.3f,1,3)==.5f);
 assert(stacked(Stack::add,.5f,.3f,1,0)==.5f);
 Cooldowns<2> cds;const double enormous=std::numeric_limits<double>::max();
 assert(!cds.ready(1,static_cast<Kind>(255),1)&&!cds.start(1,static_cast<Kind>(255),1,1));
 assert(!cds.ready(1,Kind::slow,std::nan(""))&&!cds.start(1,Kind::slow,-1,1));
 assert(!cds.start(1,Kind::slow,enormous,enormous)&&cds.rows[0].target==0);
}
int main(){
 filters();admission();cooldownsAndStacking();vanillaStagger();malformedRequests();finiteStacking();
 std::cout<<"body effects passed\n";
}
