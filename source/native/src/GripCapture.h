#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// (debug tool, off unless Data/SKSE/Plugins/HazeGripCapture.ini says Enabled=1): records the player's real
// third-person hand pose for the grip tool (docs/authoring/Haze_Weapon_Attachments_0995/3d/Haze_3인칭_손위치조정.html).
// When a gun is drawn in third person and the pose global (0 idle, 1 hip shot, 2 ADS) has been steady for one second, the
// world transforms of the gun model root and the arm / hand / finger nodes are appended once per (gun, pose) and game
// session to HazeGripCapture.jsonl next to UFGNative.log. Read-only on the scene; main thread, player only.
#include <chrono>
#include <fstream>
#include <set>
namespace hazeGripCapture {
inline bool loaded=false,enabled=false;
inline std::set<std::pair<RE::FormID,int>> done;
inline std::pair<RE::FormID,int> current{0,-1};
inline std::chrono::steady_clock::time_point since{};
inline void load(){
 loaded=true;std::ifstream in("Data/SKSE/Plugins/HazeGripCapture.ini");std::string line;
 while(std::getline(in,line))if(line.rfind("Enabled=1",0)==0)enabled=true;
 if(enabled)SKSE::log::info("Grip capture (debug) enabled: third-person poses go to HazeGripCapture.jsonl");
}
inline std::string xf(const RE::NiTransform& t){
 std::string s=std::format("{{\"t\":[{:.5f},{:.5f},{:.5f}],\"r\":[",t.translate.x,t.translate.y,t.translate.z);
 for(int i=0;i<3;++i)for(int j=0;j<3;++j)s+=std::format("{}{:.6f}",i||j?",":"",t.rotate.entry[i][j]);
 return s+std::format("],\"s\":{:.5f}}}",t.scale);
}
inline std::vector<std::string> names(){
 std::vector<std::string> out;
 for(const char* side:{"R","L"}){
  out.push_back(std::format("NPC {} UpperArm [{}Uar]",side,side));out.push_back(std::format("NPC {} Forearm [{}Lar]",side,side));
  out.push_back(std::format("NPC {} Hand [{}Hnd]",side,side));
  for(int f=0;f<5;++f)for(int k=0;k<3;++k)out.push_back(std::format("NPC {} Finger{}{} [{}F{}{}]",side,f,k,side,f,k));
 }
 out.push_back("WEAPON");out.push_back("Weapon");
 return out;
}
inline void update(RE::PlayerCharacter* player,float poseValue){
 if(!loaded)load();
 if(!enabled||!player)return;
 auto camera=RE::PlayerCamera::GetSingleton();
 auto weapon=player->GetEquippedObject(false);auto gun=weapon?weapon->As<RE::TESObjectWEAP>():nullptr;
 if(!camera||!camera->IsInThirdPerson()||!gun||!player->IsWeaponDrawn()){current={0,-1};return;}
 const std::pair<RE::FormID,int> key{gun->GetFormID(),static_cast<int>(poseValue+.5f)};
 const auto now=std::chrono::steady_clock::now();
 if(key!=current){current=key;since=now;return;}
 if(done.contains(key)||now-since<std::chrono::seconds(1))return;
 auto third=player->Get3D(false);auto biped=player->GetBiped(false).get();if(!third||!biped)return;
 RE::NiAVObject* root=nullptr;
 for(auto& object:biped->objects)if(object.item==gun&&object.partClone){root=object.partClone.get();break;}
 if(!root)return;
 done.insert(key);
 std::string line=std::format("{{\"weapon\":\"{:08X}\",\"name\":\"{}\",\"pose\":{},\"root\":{},\"rootParent\":\"{}\",\"nodes\":{{",gun->GetFormID(),
  gun->GetName(),key.second,xf(root->world),root->parent?root->parent->name.c_str():"");
 bool first=true;
 for(const auto& n:names())if(auto o=third->GetObjectByName(n)){line+=std::format("{}\"{}\":{}",first?"":",",n,xf(o->world));first=false;}
 line+="}}\n";
 auto path=SKSE::log::log_directory();if(!path)return;*path/="HazeGripCapture.jsonl";
 std::ofstream(*path,std::ios::app)<<line;
 HAZE_DIAG_INFO("Grip capture: {:08X} pose {} written",gun->GetFormID(),key.second);
}
}
