#include "AdsViewInputPolicy.h"
#include "AdsPolicy.h"
#include <cassert>
#include <cmath>
int main(){
 using hazeADS::ViewInputFence;
 ViewInputFence f;
 assert(!f.consume(false,"Toggle POV",1,true,false));
 assert(f.consume(true,"Toggle POV",1,true,false));
 assert(f.consume(true,"Toggle POV",1,false,false));
 assert(f.consume(false,"Toggle POV",1,false,true)); // no orphan release
 assert(!f.consume(false,"Toggle POV",1,false,true));
 assert(!f.consume(true,"Right Attack/Block",2,true,false));
 assert(!f.consume(true,"Look",2,true,false));
 assert(f.consume(true,"Zoom Out",8,true,false));
 assert(!f.consume(false,"Zoom Out",8,true,false)); // wheel has no up
 assert(f.consume(true,"Zoom In",9,true,false));f.reset();
 assert(!f.consume(false,"Zoom In",9,false,true));
 {   // ADS sensitivity choice and mouse remainders
  hazeADS::Sensitivity v{.5f,.25f,.8f,.3f};
  assert(v.pick(true,2.f)==.5f&&v.pick(true,4.f)==.25f&&v.pick(false,1.f)==.8f&&v.pick(false,6.f)==.3f);
  hazeADS::Sensitivity bad{9.f,0.f,NAN,1.f};assert(bad.pick(true,1.f)==2.f&&bad.pick(true,8.f)==.05f&&bad.pick(false,1.f)==1.f);
  hazeADS::MouseCarry c;int sum=0;for(int i=0;i<10;++i)sum+=c.scale(1,0,.1f)[0];assert(sum==1);
  {   // the vertical ratio = wanted / engine (clamped, bad values = 1), the vertical factor keeps its own remainder
   using hazeADS::verticalCorrection;using hazeADS::verticalWanted;
   assert(std::fabs(verticalCorrection(1.f,.85f)-1.f/.85f)<1e-5f&&verticalCorrection(1.f,1.f)==1.f&&std::fabs(verticalCorrection(.85f,.85f)-1.f)<1e-6f);
   assert(verticalWanted(std::nanf(""))==1.f&&verticalWanted(-1.f)==1.f&&verticalWanted(0.f)==1.f&&verticalWanted(3.f)==2.f&&verticalWanted(.1f)==.5f);
   assert(verticalCorrection(1.f,0.f)==1.f&&verticalCorrection(1.f,std::nanf(""))==1.f&&verticalCorrection(2.f,.1f)==4.f);
   hazeADS::MouseCarry vc;int sx=0,sy=0;for(int i=0;i<20;++i){const auto q=vc.scale(1,1,.1f,.2f);sx+=q[0];sy+=q[1];}assert(sx==2&&sy==4);
  }
  c.reset();auto o=c.scale(10,-10,.5f);assert(o[0]==5&&o[1]==-5);
 }
 for(unsigned receiver=0;receiver<3;++receiver){
  ViewInputFence own;
  assert(own.consume(true,"Toggle POV",0x200000001ull,true,false));
  assert(own.consume(false,"Toggle POV",0x200000001ull,false,true));
 }
}
