#include "../src/GameplaySettingsPolicy.h"
#include "../src/SettingsPolicy.h"
#include "../src/PricePolicy.h"
#include "../src/PartItemPolicy.h"
#include "../src/UpgradeKitPolicy.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <vector>
int checks=0;
void check(bool pass,const char* name){if(!pass){std::fprintf(stderr,"FAIL %s\n",name);std::exit(1);}++checks;}
int main(){
 using namespace hazeGameplaySettings;
 std::vector<float> v(64,0.f);
 v[4]=1;v[5]=.92f;v[10]=45;v[12]=v[13]=1;v[14]=v[15]=1;v[18]=v[21]=v[30]=1;
 v[27]=5;v[34]=60;v[35]=10;std::fill(v.begin()+36,v.begin()+48,-1.f);
 v[60]=1;v[61]=100;v[62]=1;v[63]=50;
 check(ufg::settingsReady(v),"new default packet accepted");
 check(ufg::settingsRejectIndex(v)==-1,"valid packet has no reject index");
 {std::vector<float> zero(64,0.f);check(ufg::settingsAllZero(zero)&&ufg::settingsRejectIndex(zero)==4,"all-zero packet reports HUD scale first");}
 {auto x=v;x[5]=0;check(ufg::settingsRejectIndex(x)==5&&!ufg::settingsAllZero(x),"bad opacity index reported");}
 {auto x=v;x[17]=99;check(ufg::settingsRejectIndex(x)==17,"bad crosshair style index reported");}
 {auto x=v;x[61]=200;check(ufg::settingsRejectIndex(x)==61,"bad tail index reported");}
 {auto x=v;x[40]=std::numeric_limits<float>::quiet_NaN();check(ufg::settingsRejectIndex(x)==40,"nonfinite index reported");}
 {std::vector<float> odd(13,1.f);check(ufg::settingsRejectIndex(odd)==-2,"unsupported size reported");}
 check(std::string_view(ufg::settingsFieldName(4))=="HUD scale","field name");
 const auto base=read(v);check(base.parts==1&&base.effectsPercent==100&&base.pitch&&base.pitchPercent==50,"new tail defaults include user-approved half pitch");
 for(unsigned size:{12,14,19,22,24,25,29,31,34,35,36,60}){
  const std::span<const float> old(v.data(),size);
  check(ufg::settingsReady(old),"previous packet ABI accepted");
  const auto defaults=read(old);check(defaults.parts==1&&defaults.effectsPercent==100&&defaults.pitch&&defaults.pitchPercent==50,"previous packet restores all new default values");
 }
 for(unsigned i=60;i<64;++i){auto bad=v;bad[i]=std::numeric_limits<float>::quiet_NaN();check(!ufg::settingsReady(bad),"nonfinite new value rejected");}
 for(float bad:{0.f,.09f,10.01f}){auto x=v;x[60]=bad;check(!ufg::settingsReady(x),"part multiplier out of range rejected");}
 for(unsigned i:{61,63})for(float bad:{-1.f,100.01f}){auto x=v;x[i]=bad;check(!ufg::settingsReady(x),"percentage out of range rejected");}
 for(float bad:{-1.f,.5f,2.f}){auto x=v;x[62]=bad;check(!ufg::settingsReady(x),"nonboolean pitch toggle rejected");}
 for(float parts:{.1f,1.f,10.f})for(float percent:{0.f,50.f,100.f}){
  auto x=v;x[60]=parts;x[61]=x[63]=percent;x[62]=0;
  check(ufg::settingsReady(x),"new inclusive boundaries accepted including mute and off");
  const auto applied=read(x);check(applied.parts==parts&&applied.effectsPercent==percent&&!applied.pitch&&applied.pitchPercent==percent,"accepted values reach actual Native tail policy");
 }
 check(gain(0)==0&&gain(100)==1&&gain(50)==.5f,"effects mute default and half gain");
 check(gain(-20)==0&&gain(200)==1&&gain(std::numeric_limits<float>::quiet_NaN())==1,"internal percentage fallback bounded");
 for(float angle:{-90.f,-20.f,-10.f,0.f,10.f,20.f,90.f}){
  const auto original=std::clamp(angle,-20.f,20.f);
  check(pitchDegrees(angle,true,100)==original,"explicit full strength preserves old bounded pitch");
  check(pitchDegrees(angle,true,50)==original*.5f,"half strength reduces bounded root pitch");
  check(pitchDegrees(angle,Values{}.pitch,Values{}.pitchPercent)==original*.5f,"initial and legacy fallback pitch use user-approved half strength");
  check(pitchDegrees(angle,false,100)==0&&pitchDegrees(angle,true,0)==0,"off and zero strength grant no pitch");
 }
 check(pitchDegrees(std::numeric_limits<float>::quiet_NaN(),true,100)==0,"invalid camera pitch does not write a NaN");
 check(hazePartItems::catalog.size()==24&&hazeUpgradeKits::catalog.size()==2,"all physical parts and both tier kits included");
 for(const auto& part:hazePartItems::catalog){
  const auto original=static_cast<int>(part.value);
  check(hazePrices::scaled(original,1)==original,"part default restores fixed base");
  check(hazePrices::scaled(original,2)==original*2,"part multiplier uses fixed authored base");
 }
 for(const auto& kit:hazeUpgradeKits::catalog){
  check(hazePrices::scaled(kit.value,1)==kit.value&&hazePrices::scaled(kit.value,2)==kit.value*2,"T2 T3 kit prices use same part multiplier");
 }
 // an unbindable reload key changes only that cell; the rest of the packet is accepted
 {
  auto x=v;x[10]=257;check(!ufg::settingsReady(x),"mouse button reload key alone used to reject the packet");
  check(ufg::repairReloadKey(x,19)&&x[10]==19&&ufg::settingsReady(x),"mouse button reload key -> key in use, packet accepted");
  x[10]=-1;check(ufg::repairReloadKey(x,300)&&x[10]==45&&ufg::settingsReady(x),"unset reload key with no bindable key in use -> default X");
  x[10]=1;check(ufg::repairReloadKey(x,45)&&x[10]==45,"Esc reload key repaired");
  x[10]=19;check(!ufg::repairReloadKey(x,45)&&x[10]==19,"bindable reload key untouched");
  x[10]=std::numeric_limits<float>::quiet_NaN();check(ufg::repairReloadKey(x,45)&&x[10]==45,"NaN reload key repaired");
 }
 std::printf("gameplay settings: %d checks passed\n",checks);
}
