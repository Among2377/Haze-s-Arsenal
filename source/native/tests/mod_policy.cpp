// weapon modification policy (ModPolicy.h) against the real exported
// table: `mod_policy <HazeWeaponMods.txt>`.
#include "../src/ModPolicy.h"
#include "../src/ModMagazine.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
using namespace hazeMods;
static std::size_t row(unsigned local){auto r=rowOfLocal(local);assert(r);return *r;}
static Catalog load(const char* path){
 Catalog c;std::ifstream in(path,std::ios::binary);assert(in);std::string line;
 while(std::getline(in,line))parseLine(c,line);
 return c;
}
static Catalog fromLines(std::initializer_list<const char*> lines){Catalog c;for(auto l:lines)parseLine(c,l);return c;}
static void realTable(const Catalog& c){
 assert(c.versionOk&&c.rejectedLines==0&&c.parts.size()==31);   // part_043 MG magazine   // part_039~042   // scopes 014/016 and generic dot 019 deleted
 std::size_t usable=0;for(const auto& p:c.parts)usable+=p.usable;
 assert(usable==31);                                             // G19 scopes; one suppressor item (018/020), per-type suppressors and generic dot retired
 for(const char* id:{"part_014","part_016","part_019"})assert(!c.find(id));   // replaced by scope parts 035~037
 for(const char* id:{"part_035","part_036","part_037"}){const auto& p=c.parts[*c.find(id)];bool sr=false,dmr=false,flag=false;
  for(const auto& e:p.effects){sr|=e.field==Field::adsZoomSniper&&e.value==8.f;dmr|=e.field==Field::adsZoomDmr&&e.value==6.f;flag|=e.field==Field::sniperScope;}
  assert(sr&&dmr&&flag);}
 for(std::size_t i=0;i<c.parts.size();++i)assert((c.parts[i].item>=0x3500&&c.parts[i].item<=0x3514)||(c.parts[i].item>=0x3530&&c.parts[i].item<=0x3546));   // 0x3546   // r9: new block after the kits (0x3520/21); 0x3542~0x3545
 assert(c.parts[*c.find("demo_magazine")].item==0x3500&&c.parts[*c.find("part_017")].item==0x3511);
 for(const auto& p:c.parts)assert(!p.description.empty());
 // suppressor (silent flag) and dot sight (zoom +0.25); deleted variant guns take no part.
 {   // generic dot deleted
  // one suppressor item - part_018 (others) / part_020 (sniper rifles), the model follows the gun.
  for(const char* id:{"part_021","part_022","part_023","part_024","part_025","part_026","part_027","part_028","part_029","part_038"})assert(!c.find(id));   // deleted
  const auto sup=*c.find("part_018"),dot=*c.find("part_030"),srSup=*c.find("part_020");
  assert(c.parts[sup].item==0x3512&&c.parts[dot].item==0x3539&&c.parts[sup].slot==Slot::muzzle&&c.parts[dot].slot==Slot::mount);
  assert(c.parts[srSup].item==0x3514&&c.parts[srSup].slot==Slot::muzzle);
  for(unsigned local:{0x801u,0x1000u,0x1015u,0x101Fu,0x1023u,0x1027u,0x100Bu,0x1013u,0x100Eu,0x1020u,0x1022u})assert(c.parts[sup].allowed[*rowOfLocal(local)]&&!c.parts[srSup].allowed[*rowOfLocal(local)]);
  for(unsigned local:{0x1005u,0x1011u,0x1012u,0x102Cu})assert(c.parts[srSup].allowed[*rowOfLocal(local)]&&!c.parts[sup].allowed[*rowOfLocal(local)]);
  assert(c.parts[sup].allowed[*rowOfLocal(0x1010)]&&!c.parts[srSup].allowed[*rowOfLocal(0x1010)]);   // r6 user: SVD takes the suppressor (DMR item)
  for(unsigned local:{0x1004u,0x1016u,0x1023u})assert(c.parts[*c.find("part_032")].allowed[*rowOfLocal(local)]);   // r6: AK47/AK74 EOTech, AUG sights (effect only)
  for(unsigned local:{0x1020u,0x1022u})assert(c.parts[*c.find("part_034")].allowed[*rowOfLocal(local)]);              // r6: SCAR-H/G3SG1 ACOG
  assert(c.parts[*c.find("part_035")].allowed[*rowOfLocal(0x1017)]&&c.parts[*c.find("part_036")].allowed[*rowOfLocal(0x1017)]);   // r6: Barrett scopes (effect only)
  const auto d4=*c.find("part_033");for(unsigned local:{0x1013u,0x100Cu,0x101Du,0x1024u})assert(!c.parts[d4].allowed[*rowOfLocal(local)]);   // no aimpoint
  assert(!c.parts[*c.find("part_037")].allowed[*rowOfLocal(0x100E)]&&!c.parts[*c.find("part_036")].allowed[*rowOfLocal(0x1023)]);   // G28 no PSO; AUG no sight
  for(unsigned local:{0x801u,0x1000u,0x100Cu,0x102Bu})assert(c.parts[dot].allowed[*rowOfLocal(local)]);
  for(unsigned local:{0x1001u,0x1006u,0x102Au})assert(!rowOfLocal(local)&&hazeRegistry::removed(local));
  Loadout l;l.parts[static_cast<std::size_t>(Slot::muzzle)]=static_cast<std::int16_t>(sup);l.parts[static_cast<std::size_t>(Slot::mount)]=static_cast<std::int16_t>(dot);
  auto m=combine(c,l);assert(m&&m->silent&&!m->sniperScope&&m->adsZoomAdd==0.5f);   // user: dot +0.5x, move -2%; suppressor recoil -5%, bloom +5%
  assert(std::fabs(adsMagnification(1.5f,*m)-2.f)<1e-5f);
  assert(std::fabs(m->multiplier(Field::moveSpeed)-.95f)<1e-5f&&std::fabs(m->multiplier(Field::adsMaxSpread)-.95f)<1e-5f&&std::fabs(m->multiplier(Field::bloom)-1.10f)<1e-5f);   // user file: suppressor bloom +10%
  assert(std::fabs(m->multiplier(Field::damage)-.85f)<1e-5f&&std::fabs(m->multiplier(Field::recoil)-.95f)<1e-5f);
  {Loadout s;s.parts[static_cast<std::size_t>(Slot::muzzle)]=static_cast<std::int16_t>(srSup);auto x=combine(c,s);assert(x&&x->silent&&std::fabs(x->multiplier(Field::damage)-.95f)<1e-5f&&std::fabs(x->multiplier(Field::moveSpeed)-.95f)<1e-5f);}   // user: SR damage -5%, move -5%
  Loadout none_;auto n=combine(c,none_);assert(n&&!n->silent&&n->adsZoomAdd==0.f&&adsMagnification(1.5f,*n)==1.5f);
  assert(fromLines({"VERSION|1","PART|0|x|muzzle|1|1|x","EFFECT|0|silent|pct|5"}).rejectedLines==1);
  assert(fromLines({"VERSION|1","PART|0|x|mount|1|1|x","EFFECT|0|ads_zoom|add|0.25"}).rejectedLines==0);
  assert(fromLines({"VERSION|1","PART|0|x|mount|1|1|x","EFFECT|0|recoil|add|1"}).rejectedLines==1);}
 assert(c.parts[*c.find("part_006")].description=="산탄의 탄퍼짐이 감소합니다.");
 {   // (user file): new parts keep fresh ids/items; the retired ids stay absent
  for(const char* id:{"part_014","part_016","part_019","part_021"})assert(!c.find(id));
  const auto sl=*c.find("part_039"),sa=*c.find("part_040"),hs=*c.find("part_041"),hb=*c.find("part_042");
  assert(sl==26&&sa==27&&hs==28&&hb==29);   // appended: older indexes unchanged
  assert(c.parts[sl].item==0x3542&&c.parts[sa].item==0x3543&&c.parts[hs].item==0x3544&&c.parts[hb].item==0x3545);
  assert(c.parts[sl].slot==Slot::magazine&&c.parts[sa].slot==Slot::stock&&c.parts[hs].slot==Slot::stock&&c.parts[hb].slot==Slot::barrel);
  for(std::size_t r=0;r<hazeRegistry::originals;++r)assert(c.parts[sl].allowed[r]==(variants[r].id==0x1019||variants[r].id==0x1021));   // revolvers only
  auto one=[&](std::size_t part,Slot slot){Loadout l;l.parts[static_cast<std::size_t>(slot)]=static_cast<std::int16_t>(part);return *combine(c,l);};
  const auto loader=one(sl,Slot::magazine);assert(loader.speedLoader&&!loader.silent&&!loader.sniperScope&&loader.multiplier(Field::recoil)==1.f);
  const auto shock=one(sa,Slot::stock);assert(!shock.speedLoader&&std::fabs(shock.multiplier(Field::recovery)-1.3f)<1e-5f&&std::fabs(shock.multiplier(Field::maxSpread)-1.1f)<1e-5f);
  assert(std::fabs(shock.multiplier(Field::recoil)-.95f)<1e-5f&&std::fabs(shock.multiplier(Field::bloom)-.95f)<1e-5f);
  const auto heavy=one(hb,Slot::barrel);assert(std::fabs(heavy.multiplier(Field::moveSpeed)-.9f)<1e-5f&&std::fabs(heavy.multiplier(Field::recovery)-1.2f)<1e-5f);   // custom_field_001 = move speed
  assert(std::fabs(heavy.multiplier(Field::maxSpread)-.9f)<1e-5f&&std::fabs(heavy.multiplier(Field::bloom)-.9f)<1e-5f&&std::fabs(heavy.multiplier(Field::recoil)-.9f)<1e-5f);   // heavy barrel recoil -10
  const auto stock=one(hs,Slot::stock);assert(std::fabs(stock.multiplier(Field::recoil)-.9f)<1e-5f&&std::fabs(stock.multiplier(Field::adsMaxSpread)-.9f)<1e-5f&&std::fabs(stock.multiplier(Field::moveSpeed)-.92f)<1e-5f);
  assert(fromLines({"VERSION|1","PART|0|x|magazine|1|1|x","EFFECT|0|speed_loader|flag|1"}).rejectedLines==0);
  assert(fromLines({"VERSION|1","PART|0|x|magazine|1|1|x","EFFECT|0|speed_loader|pct|5"}).rejectedLines==1);
  // projectile_speed - percent only, -75..+300 per line
  assert(fromLines({"VERSION|1","PART|0|x|barrel|1|1|x","EFFECT|0|projectile_speed|pct|50"}).rejectedLines==0);
  assert(fromLines({"VERSION|1","PART|0|x|barrel|1|1|x","EFFECT|0|projectile_speed|pct|-75"}).rejectedLines==0);
  assert(fromLines({"VERSION|1","PART|0|x|barrel|1|1|x","EFFECT|0|projectile_speed|pct|301"}).rejectedLines==1);
  assert(fromLines({"VERSION|1","PART|0|x|barrel|1|1|x","EFFECT|0|projectile_speed|pct|-80"}).rejectedLines==1);
  assert(fromLines({"VERSION|1","PART|0|x|barrel|1|1|x","EFFECT|0|projectile_speed|add|1"}).rejectedLines==1);
  // recoil_horizontal - percent like recoil (add / set / flag refused)
  assert(fromLines({"VERSION|1","PART|0|x|stock|1|1|x","EFFECT|0|recoil|pct|-5","EFFECT|0|recoil_horizontal|pct|-5"}).rejectedLines==0);
  assert(fromLines({"VERSION|1","PART|0|x|stock|1|1|x","EFFECT|0|recoil_horizontal|add|1"}).rejectedLines==1);
  assert(fromLines({"VERSION|1","PART|0|x|stock|1|1|x","EFFECT|0|recoil_horizontal|flag|1"}).rejectedLines==1);
  assert(!combine(c,Loadout{})->speedLoader);
 }
 // Every RPM part targets self-loading guns only (no bolt / pump cycling).
 for(const auto& p:c.parts)for(const auto& e:p.effects)if(e.field==Field::rpm)
  for(std::size_t r=0;r<hazeRegistry::originals;++r)if(p.allowed[r])assert(hazeRegistry::defaults(variants[r]).action==hazeRegistry::Action::selfLoading);
 // Latest user file (5): AR/SMG +20%; Saiga base 15. Other capacities unchanged.
 const std::map<std::pair<std::string,unsigned>,int> expect{
  {{"demo_magazine",0x801},36},{{"part_001",0x100B},36},{{"part_001",0x1029},85},{{"part_001",0x1026},30},{{"part_004",0x1010},13},
  {{"part_004",0x1017},6},{{"part_004",0x102D},38},{{"part_002",0x1007},10},{{"part_002",0x1008},21},{{"part_003",0x1011},6},
  {{"part_003",0x1005},13},{{"part_005",0x101A},27},{{"part_005",0x1024},20},{{"part_017",0x101B},10},{{"part_017",0x101E},8},
  {{"part_043",0x1030},300}};
 for(const auto& [k,want]:expect){
  Loadout l;const auto r=row(k.second);
  assert(canInstall(c,l,r,k.first)==Refusal::none);
  const auto i=*c.find(k.first);l.parts[static_cast<std::size_t>(c.parts[i].slot)]=static_cast<std::int16_t>(i);
  const auto m=combine(c,l);assert(m&&capacity(variants[r].capacity,*m)==want);
 }
 // Revolvers have no magazine part; choke is not for rifles; tube only for shell loaders.
 assert(canInstall(c,{},row(0x1019),"part_002")==Refusal::notAllowed&&canInstall(c,{},row(0x801),"part_006")==Refusal::notAllowed);
 assert(canInstall(c,{},row(0x101A),"part_017")==Refusal::notAllowed&&canInstall(c,{},row(0x1014+1),"part_017")==Refusal::notAllowed);
 assert(canInstall(c,{},row(0x100A),"part_035")==Refusal::none);
 assert(canInstall(c,{},row(0x1003),"part_001")==Refusal::notAllowed);   // no P90 extended magazine
 assert(canInstall(c,{},row(0x1003),"part_008")==Refusal::none);   // P90 takes the flash hider
 for(auto id:{"part_010","part_011"})assert(canInstall(c,{},row(0x102E),id)==Refusal::notAllowed);
 {   // 대용량 탄창(MG) part_043 / 0x3546 on M249 and Minigun, capacity +50 %, move -10 %
  assert(canInstall(c,{},row(0x102E),"part_043")==Refusal::none&&canInstall(c,{},row(0x102E),"demo_magazine")==Refusal::notAllowed);
  for(unsigned local:{0x801u,0x102Fu,0x1003u})assert(canInstall(c,{},row(local),"part_043")==Refusal::notAllowed);
  Loadout l;const auto i=*c.find("part_043");assert(c.parts[i].item==0x3546);l.parts[static_cast<std::size_t>(c.parts[i].slot)]=static_cast<std::int16_t>(i);
  const auto m=combine(c,l);assert(m&&capacity(variants[row(0x102E)].capacity,*m)==150&&std::fabs(m->multiplier(Field::moveSpeed)-0.9f)<1e-4f);}   // no M249 sharp-shooter / rifled barrel
 // HK416 full build: AR magazine + compensator + sharp-shooter barrel + tactical stock.
 Loadout l;const auto hk=row(0x801);
 for(auto id:{"demo_magazine","part_009","part_010","part_013"}){
  assert(canInstall(c,l,hk,id)==Refusal::none);const auto i=*c.find(id);l.parts[static_cast<std::size_t>(c.parts[i].slot)]=static_cast<std::int16_t>(i);
 }
 // F5: an occupied slot swaps (old part returns); the same part again is refused.
 assert(canInstall(c,l,hk,"part_008")==Refusal::none&&canInstall(c,l,hk,"part_011")==Refusal::none&&canInstall(c,l,hk,"part_009")==Refusal::samePart);
 auto m=combine(c,l);assert(m&&m->modCount==4&&l.count()==4);
 auto near=[](float a,float b){return std::fabs(a-b)<1e-4f;};
 assert(near(m->multiplier(Field::recoil),0.85f));               // revision6: -5 -5 -5 = -15 % (summed); tactical stock back to -5
 assert(near(m->multiplier(Field::maxSpread),0.75f)&&near(m->multiplier(Field::bloom),0.9f));
 assert(near(m->multiplier(Field::damage),1.f)&&near(m->multiplier(Field::moveSpeed),0.9f)&&near(m->multiplier(Field::adsMaxSpread),0.95f));   // tactical stock move -2, ADS -5; compensator move -3 (was -5)
 assert(near(m->multiplier(Field::rpm),0.85f)&&capacity(30,*m)==36&&!m->adsZoom&&!m->sniperScope);
 assert(displayName("Haze HK416 (T2)",m->modCount)=="Haze HK416 (T2) [Mod 4]"&&displayName("Haze HK416 (T2)",0)=="Haze HK416 (T2)");
 assert(canRemove(l,Slot::mount)==Refusal::emptySlot&&canRemove(l,Slot::stock)==Refusal::none);
 // Choke = both pellet axes -15 %; duckbill vertical -25 / horizontal +25 (user).
 Loadout sg;const auto r870=row(0x101B);const auto choke=*c.find("part_006");sg.parts[static_cast<std::size_t>(Slot::muzzle)]=static_cast<std::int16_t>(choke);
 m=combine(c,sg);assert(m&&near(m->multiplier(Field::pelletH),0.85f)&&near(m->multiplier(Field::pelletV),0.85f)&&near(m->multiplier(Field::recoil),1.2f));
 {Loadout duck;duck.parts[static_cast<std::size_t>(Slot::muzzle)]=static_cast<std::int16_t>(*c.find("part_007"));
  const auto d=combine(c,duck);assert(d&&near(d->multiplier(Field::pelletH),1.25f)&&near(d->multiplier(Field::pelletV),0.75f));}
 assert(canInstall(c,sg,r870,"part_007")==Refusal::none&&canInstall(c,sg,r870,"part_006")==Refusal::samePart&&canInstall(c,sg,r870,"part_017")==Refusal::none);
 // A part that is no longer usable stays installed but has no effect.
 auto off=c;off.parts[choke].usable=false;assert(effective(off,sg,r870).count()==0&&effective(c,sg,r870).count()==1);
 // Latest user targets: four previously missing guns add six steps (36 total).
 std::size_t bases=0,steps=0;for(std::size_t r=0;r<hazeRegistry::originals;++r){bases+=c.baseTier[r]!=0;for(const auto& s:c.tiers[r])steps+=s.present;}
 assert(bases==45&&steps==37);   // BASE 102E (T3), 102F (T3 since)
 {Modifiers upgraded;Loadout g3;g3.tier=3;applyTier(c,g3,row(0x1022),upgraded);
  assert(near(3.f*upgraded.multiplier(Field::spread),2.2f));}
 {Modifiers upgraded;Loadout mosin;mosin.tier=2;applyTier(c,mosin,row(0x1011),upgraded);
  assert(near(20.f*upgraded.multiplier(Field::criticalBase),30.f));
  mosin.tier=3;Modifiers third;applyTier(c,mosin,row(0x1011),third);
  assert(near(20.f*third.multiplier(Field::criticalBase),40.f));}
 assert(std::fabs(c.tiers[row(0x801)][3].factor[static_cast<std::size_t>(Field::damage)]-22.f/21.f)<1e-5f);
 for(auto local:{0x101Cu,0x101Du,0x101Eu,0x1022u})assert(canUpgrade(c,{},row(local))==Upgrade::ok);
 assert(canUpgrade(c,{},row(0x1004))==Upgrade::ok&&canUpgrade(c,{},row(0x1005))==Upgrade::maxTier);
 // Removed / foreign gun: nothing allowed for an out-of-range row.
 assert(canInstall(c,{},hazeRegistry::originals,"part_009")==Refusal::notAllowed);
}
static void parsing(){
 // Malformed lines are rejected one by one; a broken part never becomes usable.
 auto c=fromLines({"VERSION|1","PART|0|a|muzzle|1|10|A","EFFECT|0|recoil|pct|-10","EFFECT|0|recoil|pct|abc","ALLOW|0|801",
                   "PART|1|b|nowhere|1|10|B","PART|1|b|barrel|1|-5|B","PART|1|b|barrel|1|5|B","EFFECT|1|recoil|set|1","ALLOW|1|801,ZZZ",
                   "PART|2|a|stock|1|5|dup","EFFECT|9|recoil|pct|1","GARBAGE|x","PART|2|c|stock|1|5|C","EFFECT|2|capacity|add|3","EFFECT|2|capacity|pct|10","ALLOW|2|1014"});
 assert(c.versionOk&&c.parts.size()==3);
 assert(!c.parts[0].usable&&c.parts[0].effects.size()==1&&c.parts[0].allowed[row(0x801)]);    // bad EFFECT poisons the part
 assert(!c.parts[1].usable&&c.parts[1].effects.empty());                                     // set on recoil + bad ALLOW
 assert(!c.parts[2].usable&&c.parts[2].effects.size()==2);                                   // retired 0x1014 not allowed
 assert(c.rejectedLines==9&&!c.valid());
 assert(!fromLines({"VERSION|2"}).versionOk);
 // F9 confirmed order: fixed add, then percent, then round: (7+3)*1.33 = 13.3 -> 13; (30+3)*1.2 = 39.6 -> 40.
 auto mix=fromLines({"VERSION|1","PART|0|tube|barrel|1|0|T","EFFECT|0|capacity|add|3","ALLOW|0|101B","PART|1|mag|magazine|1|0|M","EFFECT|1|capacity|pct|33","ALLOW|1|101B"});
 assert(mix.rejectedLines==0);
 Loadout l;l.parts[static_cast<std::size_t>(Slot::barrel)]=0;
 assert(canInstall(mix,l,row(0x101B),"mag")==Refusal::none);
 l.parts[static_cast<std::size_t>(Slot::magazine)]=1;
 {auto both=combine(mix,l);assert(both&&capacity(7,*both)==13);}
 {Modifiers order;order.capacityAdd=3;order.percent[static_cast<std::size_t>(Field::capacity)]=20;assert(capacity(30,order)==40);}
 // Two zoom setters cannot combine.
 auto zoom=fromLines({"VERSION|1","PART|0|z1|mount|1|0|Z","EFFECT|0|ads_zoom|set|6","ALLOW|0|100A","PART|1|z2|stock|1|0|Z2","EFFECT|1|ads_zoom|set|8","ALLOW|1|100A"});
 Loadout z;z.parts[static_cast<std::size_t>(Slot::mount)]=0;assert(canInstall(zoom,z,row(0x100A),"z2")==Refusal::mixedOperators);
 // Percent floor: a summed -150 % never goes negative.
 Modifiers m;m.percent[static_cast<std::size_t>(Field::recoil)]=-150;assert(m.multiplier(Field::recoil)==0.f);
 assert(capacity(5,m)==5);
 Modifiers big;big.percent[static_cast<std::size_t>(Field::capacity)]=-100;assert(capacity(5,big)==1);
}
// Magazine owners: owner 0 = slot ledger (unmodified copies), owner > 0 = modified instance.
static void owners(){
 std::array<ufg::Magazine,4> bank{};for(auto& m:bank)m.capacity=30;
 std::map<std::uint32_t,ufg::Magazine> store;auto at=[&](std::uint32_t id)->ufg::Magazine&{return store[id];};
 ufg::Magazine cur=bank[0];std::size_t active=0;std::uint32_t activeId=0;
 cur.loaded=25;                                                   // unmodified HK416 in hand
 // Equip the modified HK416 (same slot, instance 7, capacity 40): shared slot keeps 25.
 store[7].capacity=40;store[7].loaded=0;
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,7,40,at)&&activeId==7&&cur.capacity==40&&cur.loaded==0&&bank[0].loaded==25);
 cur.loaded=38;
 // Back to the unmodified copy: instance keeps 38, the copy gets its 25 back at capacity 30.
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,0,0,at)&&activeId==0&&cur.loaded==25&&cur.capacity==30&&store[7].loaded==38);
 // Another gun type, then the instance again: sequence keeps rising, rounds preserved.
 const auto seq=cur.sequence;
 assert(hazeMods::selectOwner(cur,bank,active,activeId,2,0,0,at)&&active==2&&cur.sequence>seq);
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,7,40,at)&&cur.loaded==38&&cur.capacity==40);
 // Same owner: no-op.
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,7,40,at)&&cur.loaded==38);
 // (review C M-1): an owed tube afterload close survives switching away and back.
 cur.needsCycle=true;cur.afterLoadOwed=true;
 assert(hazeMods::selectOwner(cur,bank,active,activeId,2,0,0,at)&&!cur.afterLoadOwed&&store[7].afterLoadOwed);
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,7,40,at)&&cur.needsCycle&&cur.afterLoadOwed);
 cur.needsCycle=false;cur.afterLoadOwed=false;
 // An authorized shot finishes against its owner first.
 cur.pending=5;cur.authorized=true;assert(!hazeMods::selectOwner(cur,bank,active,activeId,0,0,0,at)&&activeId==7);
 assert(!hazeMods::resetForChangedParts(cur,30));
 cur.pending=0;cur.authorized=false;
 // Parts changed on the held gun: empty at the new capacity (inventory ammo untouched).
 assert(hazeMods::resetForChangedParts(cur,30)&&cur.loaded==0&&cur.capacity==30&&!cur.needsCycle);
 // Overflow above a smaller capacity is dropped when leaving.
 cur.capacity=40;cur.loaded=40;store[9].capacity=10;
 assert(hazeMods::selectOwner(cur,bank,active,activeId,1,9,10,at)&&store[7].loaded==40&&cur.capacity==10);
 assert(!hazeMods::selectOwner(cur,bank,active,activeId,4,0,0,at));            // out of range
}
// Tier targets: BASE/TIER lines, one step at a time, factor = target/base, set before percent.
static void tiers(){
 auto large=fromLines({"VERSION|1","BASE|801|2","TIER|801|3|damage|65535|21","TIER|801|3|rpm|5000|750"});
 assert(large.valid()&&large.rejectedLines==0);
 auto hugeFactor=fromLines({"VERSION|1","BASE|801|2","TIER|801|3|pellet_h|180|1e-37"});
 assert(!hugeFactor.valid()&&hugeFactor.rejectedLines==1);
 auto invalidField=fromLines({"VERSION|1","BASE|801|2","TIER|801|3|recoil|11|2"});
 assert(!invalidField.valid()&&invalidField.rejectedLines==1);
 auto c=fromLines({"VERSION|1","BASE|1004|1","BASE|801|2","BASE|1005|3",
  "TIER|1004|2|damage|22|20","TIER|1004|2|spread|2.35|2.5","TIER|1004|3|damage|24|20",
  "TIER|801|3|damage|22|21","TIER|801|3|max_spread|2.9|3.2",
  "TIER|1004|1|damage|30|20","TIER|1005|3|damage|60|50","TIER|1004|2|damage|23|20","TIER|801|3|capacity|40|30","TIER|9999|3|damage|1|1",
  "PART|0|stock|stock|1|0|S","EFFECT|0|recoil|pct|-15","EFFECT|0|damage|pct|10","ALLOW|0|1004,801"});
 assert(c.rejectedLines==5);                                // tier<=base, at base 3, duplicate field, non-tier field, unknown gun
 const auto ak=row(0x1004),hk=row(0x801),l118=row(0x1005);
 assert(c.baseTier[ak]==1&&c.baseTier[hk]==2&&c.baseTier[l118]==3);
 Loadout l;
 assert(canUpgrade(c,l,ak)==Upgrade::ok&&currentTier(c,l,ak)==1);
 l.tier=2;assert(canUpgrade(c,l,ak)==Upgrade::ok);l.tier=3;assert(canUpgrade(c,l,ak)==Upgrade::maxTier);
 assert(canUpgrade(c,{},l118)==Upgrade::maxTier&&canUpgrade(c,{},row(0x100A))==Upgrade::unknownGun);
 auto noT2=fromLines({"VERSION|1","BASE|1007|1","TIER|1007|3|damage|15|13"});
 assert(canUpgrade(noT2,{},row(0x1007))==Upgrade::noTarget);  // T2 missing: no skipping to T3
 auto near=[](float a,float b){return std::fabs(a-b)<1e-4f;};
 // T2 AK: damage 22/20, spread 2.35/2.5; parts add their percent AFTER the tier factor.
 Loadout ak2;ak2.tier=2;ak2.parts[static_cast<std::size_t>(Slot::stock)]=0;
 auto m=combine(c,ak2);assert(m);applyTier(c,ak2,ak,*m);
 assert(near(m->multiplier(Field::damage),1.1f*1.1f)&&near(m->multiplier(Field::spread),0.94f)&&near(m->multiplier(Field::recoil),0.85f));
 // T3 does not inherit T2's spread (field not entered for T3 = the gun's own value).
 Loadout ak3;ak3.tier=3;Modifiers m3;applyTier(c,ak3,ak,m3);assert(near(m3.multiplier(Field::damage),1.2f)&&near(m3.multiplier(Field::spread),1.f));
 assert(!m3.neutral()&&Modifiers{}.neutral());
 // Original tier: no factor.
 Modifiers m0;applyTier(c,{},hk,m0);assert(m0.neutral());
 // Names: tier renames (T1)->(T2); parts count stays the only [Mod N].
 assert(displayName("Haze AK47 (T1)",0,1,2)=="Haze AK47 (T2)"&&displayName("Haze AK47 (T1)",2,1,3)=="Haze AK47 (T3) [Mod 2]");
 assert(displayName("Haze HK416 (T2)",1,2,0)=="Haze HK416 (T2) [Mod 1]"&&displayName("Haze AK47 (T1)",0,1,1)=="Haze AK47 (T1)");
}
// F3: parts changed while the window paused the game, then another gun was chosen; F6 overflow.
static void transitions(){
 std::array<ufg::Magazine,4> bank{};for(auto& m:bank)m.capacity=30;
 std::map<std::uint32_t,ufg::Magazine> store;auto at=[&](std::uint32_t id)->ufg::Magazine&{return store[id];};
 ufg::Magazine cur;cur.capacity=40;std::size_t active=0;std::uint32_t activeId=7;store[7].capacity=40;
 cur.loaded=25;                                           // instance 7 held with 25 rounds
 bool pending7=true;store[7].loaded=0;                    // parts changed in the window: store emptied + marked
 // Plugin order: the pending mark empties the WORKING magazine before any switch stores it.
 if(activeId&&pending7){assert(hazeMods::resetForChangedParts(cur,40));pending7=false;}
 assert(hazeMods::selectOwner(cur,bank,active,activeId,1,0,0,at)&&store[7].loaded==0);   // other gun chosen
 assert(hazeMods::selectOwner(cur,bank,active,activeId,0,7,40,at)&&cur.loaded==0);      // back: stays empty
 // F6: the perk allowance is set before restore, so 48/40 survives a load.
 ufg::Magazine loadedSave;loadedSave.capacity=40;loadedSave.overflowLimit=8;loadedSave.restore(48,1,0,false);assert(loadedSave.loaded==48);
 ufg::Magazine noAllowance;noAllowance.capacity=40;noAllowance.restore(48,1,0,false);assert(noAllowance.loaded==40);
}
int main(int argc,char** argv){
 parsing();owners();tiers();transitions();
 if(argc<2){std::cerr<<"usage: mod_policy <HazeWeaponMods.txt>\n";return 2;}
 realTable(load(argv[1]));
 std::cout<<"mod policy passed\n";
}
