#include "../src/AmmoMaterialRepair.h"
#include <cassert>
#include <iostream>
#include <unordered_set>
#include <vector>
struct Keyword {unsigned id;};
struct Ammo {
    std::unordered_set<Keyword*> tags;
    unsigned adds=0;
    bool refuse=false;
    bool HasKeyword(Keyword* k) const {return tags.contains(k);}
    void AddKeyword(Keyword* k){++adds;if(!refuse)tags.insert(k);}
};
struct Notice {Ammo* ammo;Keyword* keyword;std::size_t caliber;bool silver;hazeAmmoMaterialRepair::Event event;};
int main(){
    Keyword normal{0x80b},silver{0x80a},external{0x9000};
    std::array<Ammo,10> storage{};
    std::array<Ammo*,5> stds{},silvers{};
    for(unsigned c=0;c<5;++c){stds[c]=&storage[2*c];silvers[c]=&storage[2*c+1];}
    for(auto& ammo:storage)ammo.tags.insert(&external);
    std::vector<Notice> notices;
    auto observe=[&](Ammo* a,Keyword* k,std::size_t c,bool s,hazeAmmoMaterialRepair::Event e){notices.push_back({a,k,c,s,e});};
    auto first=hazeAmmoMaterialRepair::ensure(stds,silvers,&normal,&silver,observe);
    assert(first.checked==10&&first.missing==10&&first.restored==10&&first.failed==0&&first.unavailable==0);
    for(unsigned c=0;c<5;++c){assert(stds[c]->HasKeyword(&normal));assert(silvers[c]->HasKeyword(&silver));assert(!stds[c]->HasKeyword(&silver));assert(!silvers[c]->HasKeyword(&normal));}
    for(auto& ammo:storage)assert(ammo.tags.size()==2&&ammo.HasKeyword(&external)&&ammo.adds==1);
    assert(notices.size()==10);
    for(unsigned i=0;i<10;++i){assert(notices[i].caliber==i/2&&notices[i].silver==bool(i%2));}
    notices.clear();auto again=hazeAmmoMaterialRepair::ensure(stds,silvers,&normal,&silver,observe);
    assert(again.checked==10&&again.missing==0&&again.restored==0&&notices.empty());
    for(auto& ammo:storage)assert(ammo.adds==1);
    // Reproduce the observed session: AR material remains, all other materials absent.
    for(unsigned c=1;c<5;++c){stds[c]->tags.erase(&normal);silvers[c]->tags.erase(&silver);}
    auto observed=hazeAmmoMaterialRepair::ensure(stds,silvers,&normal,&silver,observe);
    assert(observed.checked==10&&observed.restored==8&&observed.failed==0&&observed.unavailable==0);
    for(auto& ammo:storage)assert(ammo.HasKeyword(&external));
    // Missing records or missing typed keyword lookups never cause null dereferences.
    auto invalidStds=stds;invalidStds[2]=nullptr;notices.clear();
    auto unavailable=hazeAmmoMaterialRepair::ensure(invalidStds,silvers,&normal,(Keyword*)nullptr,observe);
    assert(unavailable.checked==4&&unavailable.unavailable==6&&unavailable.restored==0&&notices.size()==6);
    for(auto n:notices)assert(n.event==hazeAmmoMaterialRepair::Event::unavailable);
    // A failed engine AddKeyword is detectable and does not erase unrelated tags.
    stds[3]->tags.erase(&normal);stds[3]->refuse=true;notices.clear();
    auto failed=hazeAmmoMaterialRepair::ensure(stds,silvers,&normal,&silver,observe);
    assert(failed.checked==10&&failed.missing==1&&failed.failed==1&&failed.restored==0&&notices.size()==1);
    assert(stds[3]->HasKeyword(&external));
    // Preserve an existing opposite material rather than deleting another mod's keyword.
    stds[3]->refuse=false;stds[3]->tags.insert(&silver);
    auto opposite=hazeAmmoMaterialRepair::ensure(stds,silvers,&normal,&silver,observe);
    assert(opposite.restored==1&&stds[3]->HasKeyword(&normal)&&stds[3]->HasKeyword(&silver)&&stds[3]->HasKeyword(&external));
    std::cout << "PASS: all ten; observed eight missing; idempotent; other keywords retained; null forms; refused add." << std::endl;
}
