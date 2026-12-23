#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "IniCache.h"
#include "CasingPolicy.h"
#include "WeaponVisuals.h"
#include "AimBridge.h"
#include <fstream>

namespace hazeCasing {
inline Settings settings;
inline Pending pending;
inline void settingsChanged(){
    Settings next;
    auto defaults=hazeIni::open("Data/MCM/Config/Haze_Arsenal/settings.ini");
    auto saved=hazeIni::open("Data/MCM/Settings/Haze_Arsenal.ini");
    readSettings(defaults,next);readSettings(saved,next);settings=next;
    if(!next.enabled)pending.clear();
    SKSE::log::info("Haze casing visuals: enabled={} maximum={} lifetime={}s; dropped magazines: enabled={} maximum={} lifetime={}s; cosmetic/no inventory/no save",
        next.enabled,next.limit,next.lifetime,next.magazines,next.magazineLimit,next.magazineLifetime);
}

// Engine-thread-only scene access, after the actor update and outside Plugin's
// state lock. No persistent form, Havok body, hit callback, or activation target.
class Display {
    struct Entry {RE::NiPointer<RE::NiAVObject> object;Motion motion;};
    std::array<Entry,hardLimit> entries{};
    std::array<RE::NiPointer<RE::NiNode>,4> models{};
    std::array<bool,4> attempted{};
    std::array<bool,4> reported{};
    RE::NiPointer<RE::NiNode> parent;
    std::uint64_t session=0;unsigned size=0,seed=0x57a3c191u;
    float elapsed=0;Budget budget;ProbeBudget probeBudget;unsigned probeCursor=0;
    std::uint32_t warned=0;unsigned observations=0;
    bool hiding=false;unsigned hideLogs=0;   // culled while the scope overlay hides the player 3D
    void warnOnce(unsigned bit,const char* reason){
        const auto mask=1u<<bit;if(warned&mask)return;warned|=mask;
        SKSE::log::warn("Haze casing skipped: {}; visual only, no ammunition changes",reason);
    }
    static constexpr std::array<const char*,4> paths{
        "Haze\\Casings\\Pistol.nif","Haze\\Casings\\Rifle.nif",
        "Haze\\Casings\\LongRifle.nif","Haze\\Casings\\Shell.nif"};
    float random(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed&65535)/65535.f;}
    void remove(unsigned i){
        auto& e=entries[i];
        if(e.object&&e.object->parent)e.object->parent->DetachChild(e.object.get());
        e={};for(unsigned j=i+1;j<size;++j)entries[j-1]=std::move(entries[j]);
        if(size)entries[--size]={};
    }
    void clear(){while(size)remove(size-1);parent.reset();elapsed=0;probeCursor=0;probeBudget={};}
    RE::NiNode* model(Kind kind){
        const auto k=static_cast<unsigned>(kind);
        if(attempted[k])return models[k].get();attempted[k]=true;
        RE::BSModelDB::DBTraits::ArgsType args{};
        const auto result=RE::BSModelDB::Demand(paths[k],models[k],args);
        if(result!=RE::BSResource::ErrorCode::kNone||!models[k]){
            models[k].reset();SKSE::log::warn("Haze casing model unavailable: {} error={}; gameplay unchanged",paths[k],static_cast<unsigned>(result));
        }
        return models[k].get();
    }
    static bool finite(const RE::NiPoint3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    void place(Entry& e){
        RE::NiTransform world;
        world.scale=1.f;
        const auto basis=e.motion.frame();
        for(unsigned col=0;col<3;++col){
            world.rotate.entry[0][col]=basis[col].x;
            world.rotate.entry[1][col]=basis[col].y;
            world.rotate.entry[2][col]=basis[col].z;
        }
        const auto center=e.motion.axis()*e.motion.halfLength;
        world.translate={e.motion.x-center.x,e.motion.y-center.y,e.motion.z-center.z};
        e.object->local=parent->world.Invert()*world;
        RE::NiUpdateData data{};e.object->Update(data);
    }
    void probe(RE::PlayerCharacter* player,Entry& e){
        auto& m=e.motion;m.probed();
        bool valid=false,struck=false;
        if(auto cell=player->GetParentCell())if(auto physics=cell->GetbhkWorld()){
            RE::BSReadLockGuard guard(physics->worldLock);
            if(auto world=physics->GetWorld1()){
                RE::NiPoint3 from{m.x,m.y,m.z+4.f},to=from;to.z-=512.f;
                RE::hkpWorldRayCastOutput hit{};hazeAim::cast(*world,*player,from,to,hit);
                if(hit.HasHit()&&std::isfinite(hit.hitFraction)&&hit.hitFraction>0&&hit.hitFraction<=1){
                    struck=true;alignas(16) float n[4];_mm_store_ps(n,hit.normal.quad);
                    valid=m.setGround(from.z-512.f*hit.hitFraction,{n[0],n[1],n[2]});
                }
            }
        }
        // only "nothing below" removes a known surface. A sample rejected as a surface (an actor,
        // clutter or a steep face under the ray) used to discard it too, and the case then fell through the floor.
        if(!valid&&(!struck||!m.ground)){m.ground=false;m.rolling=false;}
    }
    void spawn(RE::PlayerCharacter* player,const Request& request,const Settings& config){
        // an NPC request (actor != 0) ejects from that NPC's third-person right hand.
        RE::Actor* shooter=player;bool first=false;
        if(request.actor){shooter=RE::TESForm::LookupByID<RE::Actor>(request.actor);if(!shooter||!shooter->Is3DLoaded()||shooter->IsDead())return;}
        else{const auto camera=RE::PlayerCamera::GetSingleton();first=camera&&camera->IsInFirstPerson();}
        if(!budget.take())return;
        auto source=model(request.kind);if(!source)return;
        auto scene=shooter->Get3D(first);if(!scene){warnOnce(0,"shooter view scene absent");return;}
        // Ejection starts at the held-hand area. Never find an IED holster or
        // retain a bone from the player's next rebuilt scene.
        // interned once instead of a string-pool lookup for every casing.
        static const RE::BSFixedString leftHand("NPC L Hand [LHnd]"),rightHand("NPC R Hand [RHnd]");
        auto hand=scene->GetObjectByName(request.left?leftHand:rightHand);
        if(!hand||!finite(hand->world.translate)){warnOnce(1,"hand node absent/non-finite");return;}
        const float yaw=shooter->GetAngleZ(),side=request.left?-1.f:1.f;
        const RE::NiPoint3 right{std::cos(yaw)*side,-std::sin(yaw)*side,0};
        const RE::NiPoint3 forward{std::sin(yaw),std::cos(yaw),0};
        const float ahead=request.kind==Kind::pistol?9.f:18.f;
        const auto start=hand->world.translate+forward*ahead+right*5.f;
        if(!finite(start)){warnOnce(2,"ejection position non-finite");return;}
        auto clone=source->Clone();
        RE::NiPointer<RE::NiAVObject> object(clone?netimmerse_cast<RE::NiAVObject*>(clone):nullptr);
        if(!object){warnOnce(3,"model clone absent");return;}
        hazeWeaponVisuals::stripCollision(object.get());object->name="Haze_TemporaryCasing";
        object->SetAppCulled(hiding);
        Entry e;e.object=std::move(object);
        auto& m=e.motion;const auto shape=dimensions(request.kind);
        m.radius=shape.radius;m.halfLength=shape.halfLength;
        m.x=start.x;m.y=start.y;m.z=start.z;
        const auto varied=scatter(request.unloading,{random(),random(),random(),random(),random(),random()});
        m.heading=yaw+varied.heading;m.spinRate=varied.spin;m.restitution=varied.restitution;
        m.vx=right.x*varied.sideways+forward.x*varied.forward;
        m.vy=right.y*varied.sideways+forward.y*varied.forward;m.vz=varied.up;
        // Spawn and motion probes share a global budget. A missed turn can retry
        // at the next 30 Hz update; never allocate a physics body or a task.
        if(probeBudget.take())probe(player,e);
        while(size>=config.limit)remove(0);
        parent->AttachChild(e.object.get(),true);if(e.object->parent!=parent.get()){warnOnce(4,"scene attachment rejected");return;}
        place(e);entries[size++]=std::move(e);
        const auto k=static_cast<unsigned>(request.kind);
        if(!reported[k]){reported[k]=true;HAZE_DIAG_INFO("Haze casing first emission model={} weapon={:08X} firstPerson={} ground={} max={} lifetime={} parent={} position=({:.1f},{:.1f},{:.1f})",paths[k],request.owner.weapon,first,m.ground,config.limit,config.lifetime,parent->name.c_str(),start.x,start.y,start.z);}
    }
public:
    [[nodiscard]] bool active() const {return size!=0;}
    void retire(std::uint64_t expected){
        const auto main=RE::Main::GetSingleton();
        if(main&&main->threadID==GetCurrentThreadId()&&session==expected)clear();
    }
    void update(RE::PlayerCharacter* player,float dt,bool running,bool paused,Owner owner,
                const Settings& config,const std::array<Request,queueLimit>& requests,unsigned count,bool hide=false){
        const auto main=RE::Main::GetSingleton();if(!main||main->threadID!=GetCurrentThreadId())return;
        RE::NiNode* root=nullptr;
        if(running&&player)if(auto cell=player->GetParentCell()){
            auto data=cell->GetRuntimeData().loadedData;
            if(data&&data->cell3D){
                // Match the engine's transient-effect destination. Arbitrary
                // children appended to the cell grouping node are not its
                // dynamic-effect subtree, especially with portal culling.
                const auto& children=data->cell3D->GetChildren();
                if(children.size()>dynamicCellChild&&children[dynamicCellChild])
                    root=children[dynamicCellChild]->AsNode();
            }
        }
        if(count&&observations++<8)HAZE_DIAG_INFO("Haze casing batch: requests={} running={} paused={} dynamicNode={} dt={:.4f} session={} weapon={:08X}",count,running,paused,root!=nullptr,dt,owner.session,owner.weapon);
        if(count&&!root)warnOnce(5,"cell dynamic-effect node absent");
        if(!config.enabled||!running||!root||session!=owner.session||parent.get()!=root){
            clear();session=owner.session;
            if(!config.enabled||!running||!root)return;
            parent.reset(root);
        }
        while(size>config.limit)remove(0);
        // casings never show in the scope view; flying and settled ones come back after it.
        if(hide!=hiding){
            hiding=hide;for(unsigned i=0;i<size;++i)if(entries[i].object)entries[i].object->SetAppCulled(hide);
            if(hideLogs++<8)HAZE_DIAG_INFO("Haze casings {} for the scope overlay ({} shown)",hide?"hidden":"restored",size);
        }
        if(paused||!std::isfinite(dt)||dt<=0)return;
        dt=std::min(dt,.25f);elapsed+=dt;budget.advance(dt);probeBudget.advance(dt);
        if(elapsed>=1.f/30.f){
            // Fair bounded ground resampling while moving. Settled cases never
            // raycast or update transforms. No stored Havok/cell query pointers.
            for(unsigned checked=0;checked<size;++checked){
                auto& e=entries[(probeCursor+checked)%size];
                if(e.motion.needsProbe()&&probeBudget.take())probe(player,e);
            }
            if(size)probeCursor=(probeCursor+1)%size;
            for(unsigned i=0;i<size;){
                auto& e=entries[i];const bool moving=!e.motion.resting;
                if(e.motion.advance(elapsed,config.lifetime)){remove(i);continue;}
                if(moving)place(e);++i;
            }
            elapsed=0;
        }
        for(unsigned i=0;i<std::min(count,queueLimit);++i)
            if(requests[i].owner==owner)spawn(player,requests[i],config);
        if(!size)parent.reset(); // Never pin an empty cell scene while idle.
    }
};
inline Display display;
inline Display npcDisplay;   // NPC casings (MCM [NpcGun] bCasings, default off) - own entries, same settings
}
