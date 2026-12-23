#include <algorithm>
#include <atomic>
#include <string>
#include <format>
#include <iostream>
#include <cstdlib>
using PrismaView=unsigned;
namespace SKSE {inline unsigned GetPluginHandle(){return 17;}namespace log{template<class...T>void info(const char*,T...){}template<class...T>void warn(const char*,T...){}}}
inline void* GetModuleHandleW(const wchar_t*){return nullptr;}
namespace SmoothCamAPI{enum class APIResult{OK,AlreadyGiven};}
struct Smooth {
    unsigned owner=17;
    void ReleaseCrosshairControl(unsigned){}
    auto RequestCrosshairControl(unsigned,bool){return SmoothCamAPI::APIResult::OK;}
    unsigned GetCrosshairOwner(){return owner;}
};
namespace combat{inline Smooth* smooth=nullptr;}
namespace vanillaAmmo{inline bool crosshairRequested=false;}
namespace PRISMA_UI_API {
struct IVPrismaUI1 {
    unsigned sent=0,shows=0,hides=0;std::string payload;
    PrismaView CreateView(const char*,void(*cb)(PrismaView)){cb(1);return 1;}
    void Hide(PrismaView){++hides;}
    void Show(PrismaView){++shows;}
    void SetOrder(PrismaView,int){}
    void InteropCall(PrismaView,const char*,const char* s){++sent;payload=s;}
};
inline IVPrismaUI1 instance;
template<class T>T* RequestPluginAPI(){return &instance;}
}
namespace hazeUI{inline PRISMA_UI_API::IVPrismaUI1* acquire(const char*,const char*){return &PRISMA_UI_API::instance;}}   // Magelight host stub
#include "../../native/src/ActionHUD.h"
unsigned checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"HUD bridge check failed: "<<checks<<'\n';std::exit(1);}}
int main(){
    using namespace hazeActionHUD;
    init();externalReticle=true;
    check(domReady&&view==1);
    update(.01f,true,true,false,false,.5,2);
    check(shown&&api->sent==1&&api->payload.find("\"action\":1")!=std::string::npos);
    check(api->payload.find("\"progress\":250")!=std::string::npos);
    for(int i=0;i<60;++i)update(1.f/60,true,true,false,false,.5,2);
    check(api->sent==1); // unchanged values produce no JSON/interop
    update(.1f,true,true,false,false,1,2);
    check(api->sent==2&&api->payload.find("\"progress\":500")!=std::string::npos);
    update(.001f,true,false,false,false,0,2);check(!shown); // cancellation is immediate
    cycleStyle=3;update(.001f,true,true,true,true,0,2);
    check(shown&&api->payload.find("\"action\":3")!=std::string::npos&&api->payload.find("\"progress\":0")!=std::string::npos);
    update(.001f,false,true,true,false,1,2);check(!shown); // menu/invalid camera
    update(.1f,true,true,true,false,1,2);check(shown);
    cycleStyle=0;update(.001f,true,true,true,false,1,2);check(!shown);
    reloadStyle=0;externalReticle=false;update(.001f,true,false,false,false,0,2);
    check(shown&&vanillaAmmo::crosshairRequested);
    scale=2;update(.1f,true,false,false,false,0,2);check(api->payload.find("\"scale\":2.00")!=std::string::npos);
    // Seven-shell reload: no time-based fill, partial starts and repeated samples.
    reloadStyle=1;
    for(int n=0;n<=7;++n){
        update(.001f,true,true,false,n==0,99,1,true,n,7);
        check(api->payload.find("\"progress\":"+std::to_string(1000*n/7))!=std::string::npos);
        const auto before=api->sent;
        update(.1f,true,true,false,false,999,1,true,n,7);check(api->sent==before);
    }
    update(.001f,true,false,false,false,0,1);check(api->payload.find("\"action\":0")!=std::string::npos);
    check(ufg::shellReloadProgress(-1,7)==0&&ufg::shellReloadProgress(99,7)==1000&&ufg::shellReloadProgress(1,0)==0);
    update(.1f,true,true,true,false,.5,1,true,7,7);check(api->payload.find("\"progress\":500")!=std::string::npos);
    domReady=false;update(.1f,true,true,false,false,1,2);check(!shown&&!vanillaAmmo::crosshairRequested);
    std::cout<<"PASS: "<<checks<<" native action HUD lifecycle/cache checks with fake Prisma API; game rendering untested\n";
}
