#include "WidowmakerPolicy.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace haze::marksmanship;
int main(){
 unsigned n=0;auto check=[&](bool v,const char* why){++n;if(!v){std::cerr<<why<<'\n';std::exit(1);}};
 check(sniperAimEligible(true,true,false,false),"normal crossbow primary aim qualifies without IsBlocking");
 check(!sniperAimEligible(false,true,false,false),"drawn gun alone does not qualify");
 check(!sniperAimEligible(true,false,false,false),"holstered does not qualify");
 check(!sniperAimEligible(true,true,true,false),"reload, cycle, bash or pending shot cancels charge");
 check(!sniperAimEligible(true,true,false,true),"death, sprint, swim or dodge cancels charge");
 WidowmakerWindow w;
 check(!w.update(10,true),"aim starts without instant proc");
 check(!w.update(12.999,true),"three full seconds required");
 check(w.update(13,true)&&w.active(13),"proc at three seconds");
 check(w.active(16.999)&&!w.active(17),"four-second buff has exact exclusive expiry");
 check(!w.update(13.1,false)&&w.active(13.1),"release to shoot keeps earned buff");
 check(!w.update(15,true),"re-aim starts charge");
 check(!w.update(16.9,true),"no repeated activation during buff");
 check(w.update(18,true),"three-second re-aim after release can proc after previous expiry");
 w.clear();check(!w.active(18)&&!w.charging,"equip combat-end load clear previous buff");
 check(!w.update(20,true)&&!w.update(22,false)&&!w.update(22.1,true),"interrupted aim restarts");
 check(!w.update(25,false)&&!w.active(25),"not aiming at threshold never procs");
 check(!w.update(30,true),"new charge starts");w.interrupt();
 check(!w.update(33,true)&&!w.update(35.999,true)&&w.update(36,true),"menu reload interruption requires a fresh three seconds");
 check(!w.update(40,true)&&!w.update(42.999,true)&&w.update(43,true),"continuous aim recharges after four-second window");
 check(!w.update(std::numeric_limits<double>::quiet_NaN(),true)&&!w.charging,"invalid clock cannot proc");
 // Compare game updates at low/high rates, no dependence on IsBlocking.
 for(unsigned hz:{15u,30u,60u,144u}){
  w.clear();unsigned procs=0;double first=0;
  for(unsigned i=0;i<=hz*8;++i){double t=double(i)/hz;if(w.update(t,true)){++procs;if(procs==1)first=t;}}
  check(procs==1&&first==3,"stable one activation by eight seconds at every frame rate");
 }
 std::cout<<"PASS: "<<n<<" Widowmaker input and timing checks\n";
}
