#include "AdsPolicy.h"
#include "AimPredict.h"
#include "AdsViewPolicy.h"
#include "ReticleSettings.h"
#include "../../marksmanship/src/PowerPolicy.h"
#include <cassert>
#include <limits>
#include <sstream>
int main(){
 using namespace hazeADS;
 State ads;ViewLease view;float fov=80;ZoomLease zoom;
 // Ordinary FP ADS: same hold/toggle, FOV and stamina policies, no view hop.
 ads.edge(true,Mode::hold,true,42);assert(ads.active);assert(view.begin(0,false));
 assert(view.advance(0,true,true,.016).ready);
 zoom.update(ads.active,fov,4);assert(fov<25);
 float stamina=100;stamina-=staminaUse(.25,10,stamina);assert(stamina==97.5f);
 ads.edge(false,Mode::hold,false,0);assert(!ads.active&&ads.userExits==1);
 view.advance(0,false,true,.016);assert(!view.active());zoom.update(false,fov);assert(fov==80);
 ads.reset();ads.edge(true,Mode::toggle,true,42);ads.edge(false,Mode::toggle,false,0);assert(ads.active);
 ads.edge(true,Mode::toggle,true,42);assert(!ads.active);
 // Scope TP->FP (the overlay is first person) is an owned view hop. Charge uses a logical ADS source,
 // so entering/leaving that scope is never mistaken for a manual view switch.
 view.reset();assert(view.begin(9,true));
 assert(view.advance(9,true,true,0).action==ViewAction::firstPerson);
 assert(!view.ready(9));assert(view.advance(0,true,true,.016).ready);
 haze::marksmanship::DeadEyeCharge charge;
 assert(!charge.input(true,true,0,0));assert(!charge.input(true,true,2.1,0));
 assert(charge.input(false,true,2.2,0));
 assert(view.advance(0,false,true,.016).action==ViewAction::thirdPerson);
 view.advance(9,false,true,.016);assert(!view.active());
 // Eligibility cancellation drains no more stamina and cannot become a
 // charged release. Foreign cameras win; the view lease only owes restoration.
 ads.reset();ads.edge(true,Mode::hold,true,42);ads.advance(.016,Mode::hold,5,false,42);assert(!ads.active);
 charge.reset();charge.input(true,true,0,9);charge.interrupt();assert(!charge.input(false,true,3,9));
 assert(suppressNativeZoom(true,0,42,42)&&suppressNativeZoom(true,9,42,42));
 assert(!suppressNativeZoom(true,8,42,42)&&!suppressNativeZoom(false,0,42,42));
 // (견착/ADS 혼용): tap / hold decision.
 {
  ShoulderMix m;assert(m.mode(Mode::toggle)==Mode::toggle&&m.mode(Mode::hold)==Mode::hold);
  m.press(7);assert(m.pending()&&m.mode(Mode::toggle)==Mode::hold);
  assert(m.advance(.016,true,true,7)==ShoulderMix::Kind::shoulder&&m.provisional&&m.mode(Mode::toggle)==Mode::hold);   // at once
  m.advance(.1,true,true,7);m.release();
  assert(m.kind==ShoulderMix::Kind::first&&m.switched&&!m.provisional&&m.mode(Mode::hold)==Mode::toggle);           // tap -> ADS
  m.press(7);m.advance(.016,true,true,7);m.advance(.2,true,true,7);assert(m.provisional);
  m.advance(.06,true,true,7);assert(!m.provisional);
  m.release();assert(m.kind==ShoulderMix::Kind::shoulder&&!m.switched);         // a hold: the exit is the State edge
  m.press(7);m.advance(.3,true,false,7);assert(m.pending());m.release();assert(m.kind==ShoulderMix::Kind::none);
  m.press(7);m.advance(.1,true,false,7);m.release();                             // tap while still sprinting: waits
  assert(m.advance(.2,true,false,7)==ShoulderMix::Kind::none&&m.pending());
  assert(m.advance(.2,true,true,7)==ShoulderMix::Kind::first&&!m.switched);
  m.press(7);m.advance(.2,true,false,7);assert(m.advance(.016,true,true,7)==ShoulderMix::Kind::shoulder&&m.provisional);
  m.advance(.06,true,true,7);assert(!m.provisional);                             // the tap window counts from the press
  m.press(7);m.advance(.3,true,false,7);assert(m.advance(.016,true,true,7)==ShoulderMix::Kind::shoulder&&!m.provisional);
  m.press(7);m.release();for(int i=0;i<3;++i)m.advance(.2,true,false,7);assert(!m.pending()&&m.kind==ShoulderMix::Kind::none);
  m.press(7);assert(m.advance(.3,true,true,8)==ShoulderMix::Kind::none&&!m.pending());   // weapon changed
  m.press(7);assert(m.advance(.3,false,true,7)==ShoulderMix::Kind::none&&!m.pending());  // left third person / option off
  m.press(7);m.advance(.016,true,true,7);m.advance(.016,false,true,7);assert(!m.provisional);m.release();assert(m.kind==ShoulderMix::Kind::shoulder);
  m.press(7);m.advance(.05,true,false,7,true);m.release();                       // R01: tap during a DRAWSETTLE draw
  for(int i=0;i<10;++i)assert(m.advance(.25,true,false,7,true)==ShoulderMix::Kind::none&&m.pending());   // grace not spent
  assert(m.advance(.016,true,true,7,false)==ShoulderMix::Kind::first);
  m.press(7);m.advance(std::numeric_limits<double>::quiet_NaN(),true,false,7);assert(m.pending()&&m.held==0);
  std::istringstream a("[ShoulderAds]\r\nbEnabled=1\r\n[Other]\nbEnabled=0\n");assert(shoulderMixSetting(a,false));
  std::istringstream b("\xEF\xBB\xBF[ShoulderAds]\n bEnabled = 0 \n");assert(!shoulderMixSetting(b,true));
  std::istringstream c("[ShoulderAds]\nbEnabled=2\n;bEnabled=1\n");assert(shoulderMixSetting(c,true));
 }
 // ADS predicted aim point - setting and the pre-rolled spread pair.
 {
  std::istringstream a("[AimPredict]\nbEnabled=1\n[ShoulderAds]\nbEnabled=0\n");assert(sectionFlag(a,"[AimPredict]","bEnabled",false));
  std::istringstream b("[AimPredict]\nbEnabled=0\n");assert(!sectionFlag(b,"[AimPredict]","bEnabled",true));
  std::istringstream c("[Other]\nbEnabled=1\n");assert(!sectionFlag(c,"[AimPredict]","bEnabled",false));
  float u=.1f,v=.2f;hazeAimPredict::draw(true,u,v);assert(u==.1f&&v==.2f&&hazeAimPredict::seeded.load());   // first: seeds with this pair
  float u2=.7f,v2=.8f;hazeAimPredict::draw(true,u2,v2);assert(u2==.1f&&v2==.2f&&hazeAimPredict::u.load()==.7f&&hazeAimPredict::v.load()==.8f);   // shot = shown pair
  float u3=.3f,v3=.4f;hazeAimPredict::draw(false,u3,v3);assert(u3==.3f&&v3==.4f&&hazeAimPredict::u.load()==.7f);   // not predicting: untouched
  // MCM number reader (range-checked, other sections / junk keep the current value).
  std::istringstream n1("[AdsEyeRelief]\nbEnabled=1\nfDistance=18.5\n[AimPredict]\nfAdsSpread=30\n");
  assert(std::fabs(sectionNumber(n1,"[AdsEyeRelief]","fDistance",12.f,3.f,40.f)-18.5f)<1e-4f);
  std::istringstream n2("[AdsEyeRelief]\nfDistance=99\n");assert(sectionNumber(n2,"[AdsEyeRelief]","fDistance",12.f,3.f,40.f)==12.f);
  std::istringstream n3("[AdsEyeRelief]\nfDistance=abc\n");assert(sectionNumber(n3,"[AdsEyeRelief]","fDistance",12.f,3.f,40.f)==12.f);
  std::istringstream n4("[Other]\nfDistance=20\n");assert(sectionNumber(n4,"[AdsEyeRelief]","fDistance",12.f,3.f,40.f)==12.f);
  std::istringstream n5("[AimPredict]\r\nfAdsSpread = 25.0 \r\n");assert(std::fabs(sectionNumber(n5,"[AimPredict]","fAdsSpread",50.f,0.f,100.f)-25.f)<1e-4f);
  // review L11: the kick was removed with the dead AimPredict fields; idle() clears the predicted weapon.
  hazeAimPredict::weapon.store(7);hazeAimPredict::idle();assert(hazeAimPredict::weapon.load()==0);
 }
}
