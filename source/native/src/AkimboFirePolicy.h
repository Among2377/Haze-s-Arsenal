#pragma once
#include "AkimboPolicy.h"
namespace hazeAkimbo {
using Mask=unsigned;
inline constexpr Mask bit(Hand hand){return 1u<<static_cast<unsigned>(hand);}
inline constexpr bool ordinaryView(int view){return view==0||view==9;}
inline constexpr unsigned fireAction(Mask mask){return mask==3?5:mask==1?1:mask==2?2:0;}
// V6: both pistols laid on their sides while firing (MCM). The canted clip sets answer to the plain
// value + 10 (11 / 12 / 15), 10 = the short hold after the last shot; reload (3 / 4) and rest (0) keep their values.
inline constexpr unsigned cantedOffset=10;
inline constexpr unsigned visualAction(Mask mask,bool canted,bool hold){const auto plain=fireAction(mask);return !canted?plain:plain?plain+cantedOffset:hold?cantedOffset:0u;}
inline constexpr Hand firstHand(Mask mask){return mask&1?Hand::right:Hand::left;}
struct ReadyEvent {Mask hands=0;int view=-1;};
inline std::optional<ReadyEvent> readyEvent(std::string_view tag){
 if(tag=="hazeakimboreadyr")return ReadyEvent{1,9};
 if(tag=="hazeakimboreadyl")return ReadyEvent{2,9};
 if(tag=="hazeakimboreadyb")return ReadyEvent{3,9};
 if(tag=="hazeakimboreadyfpr")return ReadyEvent{1,0};
 if(tag=="hazeakimboreadyfpl")return ReadyEvent{2,0};
 if(tag=="hazeakimboreadyfpb")return ReadyEvent{3,0};
 return {};
}
struct FirePreparation {
 static constexpr double timeout=.35;
 PreparationContext owner;Mask requested=0,visual=0;
 bool active=false,ready=false,retry=false;unsigned retries=0;double age=0;
 using Progress=Preparation::Progress;
 void clear(){*this={};}
 void begin(PreparationContext context,Mask fire,Mask pose){clear();owner=context;requested=fire&3;visual=pose&3;active=ordinaryView(context.view)&&requested&&(visual&requested)==requested;}
 bool ack(ReadyEvent event,PreparationContext context){
  if(!active||ready||owner!=context||event.view!=owner.view||event.hands!=visual)return false;
  ready=true;return true;
 }
 void window(PreparationContext context){if(active&&!ready&&owner==context&&retries<2)retry=true;}
 bool takeRetry(){if(!active||ready||!retry||retries>=2)return false;retry=false;++retries;return true;}
 Progress advance(double dt,PreparationContext context,bool valid){
  if(!active||owner!=context||!valid||!ordinaryView(context.view)||!std::isfinite(dt)||dt<0)return Progress::invalid;
  age+=dt;if(age>timeout)return Progress::expired;
  return ready?Progress::acknowledged:Progress::waiting;
 }
};
// A gesture pair owns one bounded queue, never two engine calls in flight.
// Native can drain both synchronously in one update; the VM fallback must wait
// for the first existing receipt before taking the second hand.
struct Burst {
 PreparationContext owner;Mask requested=0,pending=0,attempted=0,confirmed=0,visual=0;bool active=false;
 void clear(){*this={};}
 void begin(PreparationContext context,Mask fire,Mask pose){clear();owner=context;requested=pending=fire&3;visual=pose&3;active=pending!=0;}
 bool matches(PreparationContext context)const{return active&&owner==context;}
 std::optional<Hand> take(bool inFlight){if(!active||inFlight||!pending)return {};auto hand=firstHand(pending);pending&=~bit(hand);attempted|=bit(hand);return hand;}
 bool confirm(Hand hand){const auto mask=bit(hand);if(!active||!(attempted&mask)||(confirmed&mask))return false;confirmed|=mask;return true;}
};
struct Playback {
 static constexpr double cantedHold=1.0;   // seconds the canted pose stays after the last shot
 std::array<double,2> remaining{};double held=0;
 void clear(){remaining={};held=0;}
 void advance(double dt){if(!std::isfinite(dt)||dt<0){clear();return;}for(auto& value:remaining)value=std::max(0.0,value-dt);held=std::max(0.0,held-dt);}
 bool holding()const{return held>0;}
 void shot(Mask mask){if(mask&3)held=cantedHold;for(unsigned i=0;i<2;++i)if(mask&(1u<<i))remaining[i]=.20;}
 Mask mask()const{return (remaining[0]>0?1u:0u)|(remaining[1]>0?2u:0u);}
};
inline Mask takePresses(Presses& presses,bool rightReady,bool leftReady){
 Mask result=0;
 if(rightReady&&presses.age[0]>=0){result|=1;presses.age[0]=-1;}
 if(leftReady&&presses.age[1]>=0){result|=2;presses.age[1]=-1;}
 return result;
}
}
