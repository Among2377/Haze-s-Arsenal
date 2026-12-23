#include <cstdio>
#include <cstdlib>
#include <map>
#include <string_view>
namespace RE {
struct BGSSoundCategory{float volume=1;unsigned writes=0;void SetCategoryVolume(float value){volume=value;++writes;}};
struct TESDataHandler{
 std::map<unsigned,BGSSoundCategory> categories;inline static TESDataHandler* live=nullptr;
 static TESDataHandler* GetSingleton(){return live;}
 template<class T>T* LookupForm(unsigned local,std::string_view plugin){
  const auto found=categories.find(local);return plugin=="Haze_Arsenal.esp"&&found!=categories.end()?&found->second:nullptr;
 }
};
}
namespace SKSE::log {template<class...T>void warn(const char*,T...){}template<class...T>void info(const char*,T...){} }
#include "../src/EffectsVolume.h"
int checks=0;void check(bool pass,const char* name){if(!pass){std::fprintf(stderr,"FAIL %s\n",name);std::exit(1);}++checks;}
int main(){
 RE::TESDataHandler data;RE::TESDataHandler::live=&data;
 for(auto local:hazeEffectsVolume::categories)data.categories[local]={};
 data.categories[0x172A1]={.73f,0}; // Unowned/global category remains untouched.
 for(float percent:{100.f,50.f,0.f,100.f}){
  hazeEffectsVolume::apply(percent);
  for(auto local:hazeEffectsVolume::categories)check(data.categories[local].volume==percent*.01f,"actual effects bridge applies gain only to dedicated category");
  check(data.categories[0x172A1].volume==.73f&&data.categories[0x172A1].writes==0,"global effects and dialogue mix untouched");
 }
 data.categories.erase(0x3711);hazeEffectsVolume::apply(0);
 check(data.categories.size()==3&&data.categories[0x3710].volume==0,"missing optional category safely skips without modifying other forms");
 RE::TESDataHandler::live=nullptr;hazeEffectsVolume::apply(50);
 check(hazeEffectsVolume::percent==50,"pre-DataLoaded choice retained safely");
 std::printf("actual effects volume: %d checks passed\n",checks);
}
