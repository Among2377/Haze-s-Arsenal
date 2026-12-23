#pragma once
#include "IniCache.h"
#include "HazeMagelight.h"   // Magelight UI host (PrismaUI V1 interface)
#include "HudText.h"
#include "HudVisibility.h"
#include "VanillaAmmo.h"
#include <atomic>
#include <fstream>
#include <format>
#include <string>
namespace hud {
inline PRISMA_UI_API::IVPrismaUI1* api=nullptr;
inline PrismaView view=0;
inline std::atomic_bool domReady=false;
inline bool enabled=true,shown=false;
inline void (*onHidden)() = nullptr;
inline void (*onShown)() = nullptr;
inline int visibilityMode=0;
inline ufg::HudActivity activity;
inline double right=4,bottom=12,scale=1,opacity=.92;
// N2: MCM [HUD] iStyle 0-11 (hud.css data-style). Read with the reticle settings (load / menu close / MCM packet).
inline constexpr unsigned styleCount=12;
inline unsigned style=0;
inline std::string last;
struct Payload {
    int loaded=0,stock=0,status=0,capacity=0,overflow=0;
    unsigned variant=0;
    double right=0,bottom=0,scale=0,opacity=0;
    bool cycling=false;
    std::string ammoName,weaponName;
    int loadedRight=0,loadedLeft=0;bool akimbo=false;
    unsigned style=0;
};
inline Payload previous;
inline bool hasPrevious=false;
inline void readConfig() {
    std::ifstream in("Data/SKSE/Plugins/UFGHUD.ini");std::string line;
    while(std::getline(in,line)) {
        auto at=line.find('=');if(at==std::string::npos)continue;
        auto key=line.substr(0,at);key.erase(std::remove_if(key.begin(),key.end(),[](unsigned char c){return std::isspace(c);}),key.end());
        try {
            double v=std::stod(line.substr(at+1));if(!std::isfinite(v))continue;
            if(key=="Enabled")enabled=v!=0;
            if(key=="HideVanillaAmmo")vanillaAmmo::enabled=v!=0;
            if(key=="RightPercent")right=std::clamp(v,0.0,70.0);
            if(key=="BottomPercent")bottom=std::clamp(v,0.0,70.0);
            if(key=="Scale")scale=std::clamp(v,.6,1.8);
            if(key=="Opacity")opacity=std::clamp(v,.2,1.0);
        }catch(...){SKSE::log::warn("Invalid UFGHUD setting: {}",key);}
    }
}
inline void readStyle() {
    unsigned next=0;
    for(auto path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
        auto in=hazeIni::open(path);std::string line;bool section=false;
        while(std::getline(in,line)){
            if(line.starts_with("\xEF\xBB\xBF"))line.erase(0,3);
            line.erase(0,line.find_first_not_of(" \t"));
            if(const auto c=line.find_first_of(";#");c!=std::string::npos)line.erase(c);
            line.erase(line.find_last_not_of(" \t\r")+1);
            if(line.empty())continue;
            if(line.front()=='['){section=line=="[HUD]";continue;}
            const auto at=line.find('=');if(!section||at==std::string::npos)continue;
            auto key=line.substr(0,at);key.erase(key.find_last_not_of(" \t")+1);
            if(key!="iStyle")continue;
            char* end=nullptr;const auto text=line.substr(at+1);const long v=std::strtol(text.c_str(),&end,10);
            if(end&&end!=text.c_str()&&v>=0&&v<long(styleCount))next=unsigned(v);
        }
    }
    if(next!=style)SKSE::log::info("Ammo HUD style {} -> {}",style,next);
    style=next;
}
inline bool available() {return enabled&&api&&view&&domReady.load();}
inline void hide() {
    if(api&&view&&shown){if(onHidden)onHidden();api->InteropCall(view,"ufgHide","");api->Hide(view);shown=false;}
}
inline void init() {
    readConfig(); // Create the hidden view even when disabled so MCM can enable it later.
    api=hazeUI::acquire("HazeArsenal","Haze's Arsenal");
    if(!api){SKSE::log::warn("UFG HUD: Magelight UI unavailable; firearm remains active");return;}
    view=api->CreateView("UFGHUD/index.html",[](PrismaView){domReady.store(true);SKSE::log::info("UFG HUD DOM ready");});
    if(!view){SKSE::log::error("UFG HUD: CreateView failed");return;}
    api->Hide(view);api->SetOrder(view,0);
    SKSE::log::info("UFG HUD view created: {}",view);
}
inline void publish(int loaded,int stock,unsigned variant,int status,std::string_view ammoName,int capacity,std::string_view weaponName,bool cycling,int overflowLimit=0,int loadedRight=-1,int loadedLeft=-1) {
    if(!available())return;
    // Compare primitives before allocating JSON or escaping labels. Cache
    // strings by value; views into engine names must not outlive their call.
    const int overflow=std::clamp(overflowLimit,0,10);
    const bool akimbo=loadedLeft>=0;
    loadedRight=loadedRight<0?loaded:loadedRight;loadedLeft=std::max(0,loadedLeft);
    const bool same=hasPrevious&&previous.loaded==loaded&&previous.stock==stock&&previous.variant==variant&&previous.status==status&&
        previous.capacity==capacity&&previous.overflow==overflow&&previous.right==right&&previous.bottom==bottom&&
        previous.scale==scale&&previous.opacity==opacity&&previous.cycling==cycling&&previous.ammoName==ammoName&&previous.weaponName==weaponName&&previous.akimbo==akimbo&&previous.loadedRight==loadedRight&&previous.loadedLeft==loadedLeft&&previous.style==style;
    if(same){if(!shown){api->InteropCall(view,"ufgShow","");api->Show(view);shown=true;if(onShown)onShown();}return;}
    auto data=std::format("{{\"loaded\":{},\"capacity\":{},\"stock\":{},\"variant\":{},\"status\":{},\"right\":{:.2f},\"bottom\":{:.2f},\"scale\":{:.2f},\"opacity\":{:.2f}}}",loaded,capacity,stock,variant,status,right,bottom,scale,opacity);
    data.pop_back();data+=",\"ammoName\":"+ufg::jsonString(ammoName)+",\"weaponName\":"+ufg::jsonString(weaponName)+",\"cycling\":"+(cycling?"true":"false")+",\"overflowLimit\":"+std::to_string(std::clamp(overflowLimit,0,10))+"}";
    data.pop_back();data+=",\"akimbo\":"+std::string(akimbo?"true":"false")+",\"loadedRight\":"+std::to_string(loadedRight)+",\"loadedLeft\":"+std::to_string(loadedLeft)+",\"style\":"+std::to_string(style)+"}";
    if(data!=last){api->InteropCall(view,"ufgUpdate",data.c_str());last=std::move(data);}
    previous={loaded,stock,status,capacity,overflow,variant,right,bottom,scale,opacity,cycling,std::string(ammoName),std::string(weaponName),loadedRight,loadedLeft,akimbo,style};hasPrevious=true;
    if(!shown){api->InteropCall(view,"ufgShow","");api->Show(view);shown=true;if(onShown)onShown();}
}
}
