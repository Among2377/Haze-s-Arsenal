#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <istream>
#include <string>
#include <string_view>

namespace hazeCasing {
inline constexpr unsigned hardLimit=64, queueLimit=8;
// the dropped-magazine visual shares the [Casings] section and MCM page.
inline constexpr unsigned magazineHardLimit=16;
struct Settings { bool enabled=true; unsigned limit=12; float lifetime=10.f;
    bool magazines=true; unsigned magazineLimit=4; float magazineLifetime=10.f; };
inline std::string_view trim(std::string_view v){
    const auto b=v.find_first_not_of(" \r\n\t");
    return b==v.npos?std::string_view{}:v.substr(b,v.find_last_not_of(" \r\n\t")-b+1);
}
inline void readSettings(std::istream& in,Settings& out){
    std::string line;bool section=false;
    while(std::getline(in,line)){
        auto v=trim(line);if(v.starts_with("\xEF\xBB\xBF"))v.remove_prefix(3);
        v=trim(v.substr(0,v.find_first_of(";#")));if(v.empty())continue;
        if(v.front()=='['){section=v=="[Casings]";continue;}
        if(!section)continue;
        const auto eq=v.find('=');if(eq==v.npos)continue;
        auto key=trim(v.substr(0,eq)),value=trim(v.substr(eq+1));float n=0;
        auto parsed=std::from_chars(value.data(),value.data()+value.size(),n);
        if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(n))continue;
        if(key=="bEnabled"&&(n==0||n==1))out.enabled=n!=0;
        if(key=="iMaxCount"&&n>=1&&n<=hardLimit&&std::floor(n)==n)out.limit=static_cast<unsigned>(n);
        if(key=="fLifetime"&&n>=1&&n<=30)out.lifetime=n;
        if(key=="bMagazineDrop"&&(n==0||n==1))out.magazines=n!=0;
        if(key=="iMagazineMaxCount"&&n>=1&&n<=magazineHardLimit&&std::floor(n)==n)out.magazineLimit=static_cast<unsigned>(n);
        if(key=="fMagazineLifetime"&&n>=1&&n<=30)out.magazineLifetime=n;
    }
}
enum class Kind:unsigned { pistol, rifle, longRifle, shell };
enum class Timing:unsigned { shot, cycle, reload };
constexpr Kind model(unsigned caliber){return caliber==5?Kind::shell:caliber==3||caliber==4?Kind::longRifle:caliber==1||caliber==2?Kind::pistol:Kind::rifle;}
constexpr Timing timing(bool pump,bool bolt,bool revolver,bool breakAction){
    return revolver||breakAction?Timing::reload:pump||bolt?Timing::cycle:Timing::shot;
}
struct Owner {
    std::uint64_t session=0;std::uint32_t weapon=0,instance=0;
    bool operator==(const Owner&) const=default;
};
struct Request {Owner owner;Kind kind=Kind::pistol;bool left=false,unloading=false;std::uint32_t actor=0;};   // actor = an NPC shooter (0 = the player)
// The engine's temporary particle path uses child 4 of the cell scene, not
// the cell's top-level grouping node (1170 ID 30072 -> ID 18979 + child 4).
inline constexpr unsigned dynamicCellChild=4;
constexpr bool unloadEvent(std::string_view tag,int view){
    return (view==0&&tag=="hazecasingunload_fp")||(view==9&&tag=="hazecasingunload_tp");
}
// revolvers and break-actions (Timing::reload) take the early unload event - the
// cases leave when the cylinder / the barrels open; the insert commit then has nothing retained to eject.
constexpr bool earlyUnload(Timing t){return t==Timing::reload;}
constexpr bool cycleEvent(std::string_view tag,int view){
    return (view==0&&tag=="hazecasingcycle_fp")||(view==9&&tag=="hazecasingcycle_tp");
}
struct CycleContext {
    bool current,holderPlayer,ready,session,enabled,reloading,cycling,startPending;
    bool ownerValid,ammoValid,postureMatches;
    int view,reloadView;
    Timing timing;
};
constexpr bool acceptCycleEvent(std::string_view tag,const CycleContext& c){
    return c.current&&c.holderPlayer&&c.ready&&c.session&&c.enabled&&c.reloading&&c.cycling&&
        !c.startPending&&c.ownerValid&&c.ammoValid&&c.postureMatches&&c.view==c.reloadView&&
        c.timing==Timing::cycle&&cycleEvent(tag,c.reloadView);
}
// Cosmetic receipts only. No magazine mutation, save data, task, or engine pointer.
struct Pending {
    struct Spent {Owner owner{};unsigned count=0;};
    Owner owner{};unsigned retained=0,count=0;std::array<Request,queueLimit> requests{};
    std::array<Spent,hardLimit> cache{};unsigned cursor=0;
    void sync(Owner current){
        if(current==owner)return;
        if(current.session!=owner.session){cache={};cursor=0;}
        else if(owner.weapon){
            auto slot=std::find_if(cache.begin(),cache.end(),[&](const Spent& s){return s.owner==owner;});
            if(slot==cache.end())slot=std::find_if(cache.begin(),cache.end(),[](const Spent& s){return !s.count;});
            if(slot==cache.end())slot=cache.begin()+(cursor++%hardLimit);
            *slot={owner,retained};
        }
        owner=current;retained=count=0;
        if(owner.weapon)for(const auto& s:cache)if(s.owner==owner){retained=s.count;break;}
    }
    void clear(){*this={};}
    void enqueue(Kind kind,bool left,unsigned amount=1,bool unloading=false){
        for(unsigned i=0;i<amount&&count<queueLimit;++i)requests[count++]={owner,kind,left,unloading};
    }
    void shot(Owner current,Kind kind,Timing when,bool left,bool confirmed){
        sync(current);if(!confirmed||!owner.session||!owner.weapon)return;
        if(when==Timing::shot)enqueue(kind,left);
        else retained=when==Timing::cycle?1u:std::min(retained+1,6u);
    }
    void release(Owner current,Kind kind,Timing when,bool cycling){
        sync(current);
        if(!retained||when==Timing::shot)return;
        if(when==Timing::reload&&cycling)return;
        // Cycling a bolt ejects the remaining case; a successful magazine reload
        // also cycles the last empty chamber. Reload never invents unobserved cases.
        enqueue(kind,false,retained,when==Timing::reload);retained=0;
    }
};
// Pure cosmetic motion. No actor, inventory, rigid body or persistent reference.
struct Vec {
    float x=0,y=0,z=0;
    Vec operator+(Vec b)const{return{x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b)const{return{x-b.x,y-b.y,z-b.z};}
    Vec operator*(float k)const{return{x*k,y*k,z*k};}
};
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Vec unit(Vec a){const auto l=std::sqrt(dot(a,a));return l>.0001f?a*(1.f/l):Vec{0,0,1};}
struct Shape {float radius,halfLength;};
constexpr Shape dimensions(Kind k){
    // Actual four NIF bounds, padded slightly; origin is at the case base.
    return k==Kind::shell?Shape{1.30f,4.22625f}:k==Kind::longRifle?Shape{.76f,3.136f}:
           k==Kind::rifle?Shape{.62f,2.737875f}:Shape{.64f,1.1729375f};
}
struct Scatter {float sideways,forward,up,spin,heading,restitution;};
inline Scatter scatter(bool unloading,const std::array<float,6>& v){
    return {unloading?8.f+v[0]*16.f:55.f+v[0]*30.f,
        unloading?-12.f+v[1]*24.f:-24.f+v[1]*48.f,
        unloading?-18.f-v[2]*24.f:62.f+v[2]*38.f,
        (v[3]<.5f?-1.f:1.f)*(8.f+std::abs(v[3]-.5f)*20.f),
        v[4]*6.2831853f,.20f+v[5]*.12f};
}
struct Motion {
    float age=0,x=0,y=0,z=0,vx=0,vy=0,vz=0,floor=0,spin=0;
    bool resting=false,ground=false,rolling=false,contacted=false;
    float radius=0,halfLength=0,heading=0,spinRate=13,restitution=.26f;
    float planeX=0,planeY=0,contactAge=0,nextProbe=0;
    Vec normal{0,0,1};unsigned bounces=0,probes=0;
    Vec axis()const{
        Vec horizontal{std::cos(heading),std::sin(heading),0};
        if(contacted)return unit(horizontal-normal*dot(horizontal,normal));
        return {horizontal.x*std::sin(spin),horizontal.y*std::sin(spin),std::cos(spin)};
    }
    // Orthonormal columns, with the original NIF cylinder along local Z.
    std::array<Vec,3> frame()const{
        const auto axisZ=axis();
        auto axisX=unit(cross(std::abs(axisZ.z)>.9f?Vec{0,1,0}:Vec{0,0,1},axisZ));
        auto axisY=cross(axisZ,axisX);
        const float a=contacted?spin:0,c=std::cos(a),sn=std::sin(a);
        return {axisX*c+axisY*sn,axisY*c-axisX*sn,axisZ};
    }
    float clearance()const{
        const float d=std::clamp(std::abs(dot(axis(),normal)),0.f,1.f);
        return radius*std::sqrt(std::max(0.f,1.f-d*d))+halfLength*d;
    }
    float surface()const{return floor-(normal.x*(x-planeX)+normal.y*(y-planeY))/normal.z;}
    bool needsProbe()const{return !resting&&age<3.f&&age>=nextProbe&&probes<20;}
    void probed(){++probes;nextProbe=age+.15f;}
    bool setGround(float height,Vec n){
        if(!std::isfinite(height)||!std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z))return false;
        if(dot(n,n)<.5f)return false;n=unit(n);if(n.z<.65f)return false;
        // Do not teleport a casing onto a distant overhead surface.
        if(height>z+4.f)return false;
        normal=n;floor=height;planeX=x;planeY=y;ground=true;
        if(rolling&&z-surface()>radius/normal.z+4.f){rolling=false;vz=0;}
        return true;
    }
    bool advance(float dt,float lifetime){
        if(!std::isfinite(dt)||dt<=0)return false;
        age+=dt;if(age>=lifetime)return true;
        if(resting)return false;
        // ground sampling ends at 3 s / 20 samples (needsProbe). A case that is still
        // airborne without a known surface can never land, so retire it instead of integrating and
        // writing its transform until the lifetime ends.
        if(!ground&&(age>=3.f||probes>=20))return true;
        // Limit catch-up work and collision overshoot after a stalled frame.
        float remaining=std::min(dt,.25f);
        while(remaining>.00001f){
            const float h=std::min(remaining,1.f/120.f);remaining-=h;
            if(rolling){
                const Vec gravity{0,0,-720.f};
                const auto slope=gravity-normal*dot(gravity,normal);
                // Short, damped visual roll rather than unbounded hill simulation.
                vx=(vx+slope.x*h*.12f)*std::exp(-5.f*h);
                vy=(vy+slope.y*h*.12f)*std::exp(-5.f*h);
                x+=vx*h;y+=vy*h;z=surface()+radius/normal.z;
                const auto ax=axis();const Vec v{vx,vy,-(normal.x*vx+normal.y*vy)/normal.z};
                const float rollSpeed=radius>.01f?dot(v,cross(ax,normal))/radius:0;
                spin+=(rollSpeed+spinRate*.12f)*h;spinRate*=std::exp(-6.f*h);
                if(age-contactAge>.85f||vx*vx+vy*vy<4.f||age>=3.f){
                    resting=true;vx=vy=vz=spinRate=0;break;
                }
            }else{
                x+=vx*h;y+=vy*h;z+=vz*h-360.f*h*h;vz-=720.f*h;spin+=spinRate*h;
                if(ground&&z<=surface()+clearance()/normal.z){
                    contacted=true;contactAge=age;z=surface()+radius/normal.z;
                    Vec v{vx,vy,vz};const float toward=dot(v,normal);
                    auto tangent=(v-normal*toward)*.68f;
                    const float rebound=std::max(0.f,-toward)*restitution;
                    if(bounces<2&&rebound>18.f&&age<3.f){
                        ++bounces;v=tangent+normal*rebound;
                        vx=v.x;vy=v.y;vz=v.z;spinRate*=.6f;
                    }else{rolling=true;vx=tangent.x;vy=tangent.y;vz=0;}
                }
            }
        }
        return false;
    }
};
struct ProbeBudget {
    float credit=2;
    void advance(float dt){if(std::isfinite(dt)&&dt>0)credit=std::min(2.f,credit+dt*60.f);}
    bool take(){if(credit<1)return false;credit-=1;return true;}
};
struct Budget {
    float credit=8;
    void advance(float dt){if(std::isfinite(dt)&&dt>0)credit=std::min(8.f,credit+dt*20.f);}
    bool take(){if(credit<1)return false;credit-=1;return true;}
};
} // namespace hazeCasing
