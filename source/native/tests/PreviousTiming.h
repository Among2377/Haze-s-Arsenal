#pragma once
namespace previousTiming {
struct Variant { unsigned id; const char* name; double firstLength,thirdLength,firstSound,thirdSound; const char* owner="UFG_Native.esp"; int capacity=30; ufg::FireMode mode=ufg::FireMode::automatic; unsigned cal=0; double rate=1; };
inline constexpr std::array<Variant,18> variants{{
  {0x801,"HK416 selected",1.300000,2.500000,0.233333,0.200000},
  {0x805,"B - DAR alternate",2.666667,2.500000,0.200000,0.200000},
  {0x806,"C - Skrub auto",1.300000,2.666667,0.233333,0.799999},
  {0x807,"D - Skrub pump",2.666667,4.500000,0.200000,3.966666},
  {0x808,"E - Skrub long",5.500000,2.666667,4.833333,0.799999},
  {0x1000,"M4 Spec-Ops",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",30,ufg::FireMode::automatic,0,1.1},
  {0x1001,"M4 Spec-Ops Suppressed",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",30,ufg::FireMode::automatic,0,1.1},
  {0x1003,"P90",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",50,ufg::FireMode::automatic,1,1.25},
  {0x1004,"AK47",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",30,ufg::FireMode::automatic,2,0.8},
  {0x1005,"L118A2",2.666667,2.5,0.2,0.2,"Haze_Arsenal.esp",10,ufg::FireMode::bolt,3,0.07},
  {0x1006,"L118A2 Suppressed",2.666667,2.5,0.2,0.2,"Haze_Arsenal.esp",10,ufg::FireMode::bolt,3,0.07},
  {0x1007,"Colt M1911",3.233333,2.666667,0.8,0.799999,"Haze_Arsenal.esp",7,ufg::FireMode::semi,4,0.4},
  {0x1008,"Beretta 92FS",3.233333,2.666667,0.8,0.799999,"Haze_Arsenal.esp",15,ufg::FireMode::semi,5,0.5},
  {0x1009,"Glock 19",3.233333,2.666667,0.8,0.799999,"Haze_Arsenal.esp",15,ufg::FireMode::semi,5,0.5},
  {0x100A,"EBR",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",20,ufg::FireMode::semi,3,0.3},
  {0x100B,"MP5",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",30,ufg::FireMode::automatic,5,1.0},
  {0x100C,"MP7",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",40,ufg::FireMode::automatic,6,1.2},
  {0x100D,"M16",1.3,2.5,0.233333,0.2,"Haze_Arsenal.esp",30,ufg::FireMode::automatic,0,0.833},
}};
struct ReloadTiming {double length,sound,attach=.666667;};
inline ReloadTiming reloadTiming(unsigned index,bool first,bool sneaking) {
    if(first&&index>=11&&index<=13)return {3.233333,.8,.06};
    if(first&&(index==9||index==10))return {2.666667,.2,1.1};
    if(first&&sneaking&&index==14)return {2.666667,.2,1.1};
    if((index==0||index>=5)&&first&&sneaking)return {2.666667,0.2};
    auto v=variants[index];return first?ReloadTiming{v.firstLength,v.firstSound}:ReloadTiming{v.thirdLength,v.thirdSound};
}
inline ReloadTiming cycleTiming(bool first,bool sneak) {
    return first?ReloadTiming{2.833333,2.0}:sneak?ReloadTiming{2.8,2.0}:ReloadTiming{2.4,1.6};
}
inline bool needsSneakRetry(unsigned index,bool pending,bool sneak,bool retried,bool attached,double elapsed,double attachAt=.666667) {
    return (index==0||index>=5)&&!pending&&sneak&&!retried&&!attached&&elapsed>=std::max(.9,attachAt+.2);
}
}
