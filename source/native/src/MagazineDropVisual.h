#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// (0.99.9): the magazine that leaves the gun during a reload falls to the ground and stays for a while.
// Engine-thread-only scene access, after the actor update and outside Plugin's state lock (same contract as
// CasingVisual.h). No persistent form, Havok body, hit callback or activation target; nothing is saved.
#include "MagazineDropPolicy.h"
#include "CasingPolicy.h"
#include "WeaponVisuals.h"
#include "AimBridge.h"
#include <chrono>
#include <vector>

namespace hazeMagazineDrop {
// A detached piece: a clone that is not attached anywhere yet, and where it was in the world when it left the gun.
struct Part {RE::NiPointer<RE::NiAVObject> object;RE::NiTransform start;};
inline V3 point(const RE::NiPoint3& p){return {p.x,p.y,p.z};}
inline RE::NiPoint3 point(V3 p){return {p.x,p.y,p.z};}
inline V3 apply(const RE::NiMatrix3& m,V3 v){
    return {m.entry[0][0]*v.x+m.entry[0][1]*v.y+m.entry[0][2]*v.z,
            m.entry[1][0]*v.x+m.entry[1][1]*v.y+m.entry[1][2]*v.z,
            m.entry[2][0]*v.x+m.entry[2][1]*v.y+m.entry[2][2]*v.z};
}
inline RE::NiMatrix3 matrix(Quat q){
    q=normalized(q);RE::NiMatrix3 m;
    m.entry[0][0]=1-2*(q.y*q.y+q.z*q.z);m.entry[0][1]=2*(q.x*q.y-q.z*q.w);m.entry[0][2]=2*(q.x*q.z+q.y*q.w);
    m.entry[1][0]=2*(q.x*q.y+q.z*q.w);m.entry[1][1]=1-2*(q.x*q.x+q.z*q.z);m.entry[1][2]=2*(q.y*q.z-q.x*q.w);
    m.entry[2][0]=2*(q.x*q.z-q.y*q.w);m.entry[2][1]=2*(q.y*q.z+q.x*q.w);m.entry[2][2]=1-2*(q.x*q.x+q.y*q.y);
    return m;
}
inline RE::NiMatrix3 multiply(const RE::NiMatrix3& a,const RE::NiMatrix3& b){
    RE::NiMatrix3 m;
    for(unsigned r=0;r<3;++r)for(unsigned c=0;c<3;++c)
        m.entry[r][c]=a.entry[r][0]*b.entry[0][c]+a.entry[r][1]*b.entry[1][c]+a.entry[r][2]*b.entry[2][c];
    return m;
}
class Display {
    struct Entry {std::vector<Part> parts;Body body;V3 origin;};
    std::vector<Entry> entries;
    RE::NiPointer<RE::NiNode> parent;
    std::uint64_t session=0;
    float elapsed=0;unsigned seed=0x3c6ef372u,reported=0;
    std::chrono::steady_clock::time_point lastSpawn{};
    float random(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed&65535)/65536.f;}
    static bool onEngineThread(){const auto main=RE::Main::GetSingleton();return main&&main->threadID==GetCurrentThreadId();}
    static RE::NiNode* dynamicNode(RE::PlayerCharacter* player){
        // Same destination as the casings: child 4 of the cell scene (the engine's transient-effect subtree).
        if(!player)return nullptr;
        const auto cell=player->GetParentCell();if(!cell)return nullptr;
        const auto data=cell->GetRuntimeData().loadedData;if(!data||!data->cell3D)return nullptr;
        const auto& children=data->cell3D->GetChildren();
        return children.size()>hazeCasing::dynamicCellChild&&children[hazeCasing::dynamicCellChild]?children[hazeCasing::dynamicCellChild]->AsNode():nullptr;
    }
    void detach(Entry& e){for(auto& p:e.parts)if(p.object&&p.object->parent)p.object->parent->DetachChild(p.object.get());}
    void remove(std::size_t i){detach(entries[i]);entries.erase(entries.begin()+static_cast<std::ptrdiff_t>(i));}
    void clear(){for(auto& e:entries)detach(e);entries.clear();parent.reset();elapsed=0;}
    void place(Entry& e){
        const auto turn=matrix(e.body.rotation);
        RE::NiUpdateData data{};
        for(auto& p:e.parts){
            RE::NiTransform world;
            world.scale=p.start.scale;
            world.rotate=multiply(turn,p.start.rotate);
            world.translate=point(e.body.position+apply(turn,point(p.start.translate)-e.origin));
            p.object->local=parent->world.Invert()*world;
            p.object->Update(data);
        }
    }
    void probe(RE::PlayerCharacter* player,Body& body){
        body.probed();
        bool valid=false,struck=false;
        if(auto cell=player->GetParentCell())if(auto physics=cell->GetbhkWorld()){
            RE::BSReadLockGuard guard(physics->worldLock);
            if(auto world=physics->GetWorld1()){
                RE::NiPoint3 from{body.position.x,body.position.y,body.position.z+4.f},to=from;to.z-=512.f;
                RE::hkpWorldRayCastOutput hit{};hazeAim::cast(*world,*player,from,to,hit);
                if(hit.HasHit()&&std::isfinite(hit.hitFraction)&&hit.hitFraction>0&&hit.hitFraction<=1){
                    struck=true;alignas(16) float n[4];_mm_store_ps(n,hit.normal.quad);
                    valid=body.setGround(from.z-512.f*hit.hitFraction,{n[0],n[1],n[2]});
                }
            }
        }
        // Only "nothing below" removes a known surface; a rejected sample keeps the plane already known.
        if(!valid&&(!struck||!body.ground))body.noGround();
    }
public:
    [[nodiscard]] bool active() const {return !entries.empty();}
    // would spawn() accept a drop now (option on, past the 150 ms gap)? Checked before any clone.
    // and the scene node the drop hangs under exists (a cell not ready = no clone).
    [[nodiscard]] bool accepts(const hazeCasing::Settings& config,RE::PlayerCharacter* player) const {
        return config.magazines&&player&&std::chrono::steady_clock::now()-lastSpawn>=std::chrono::milliseconds(150)&&dynamicNode(player);}
    void retire(std::uint64_t expected){if(onEngineThread()&&session==expected)clear();}
    // Called at the "out" marker with fresh clones. Returns false when nothing was shown (the reload is unaffected).
    // given = the launch of a thrown magazine (MAGTHROW), else the small random fall.
    // shooter = an NPC whose magazine falls (its facing gives the throw direction); nullptr = the player.
    bool spawn(RE::PlayerCharacter* player,std::vector<Part> parts,const Box& box,std::uint64_t current,const hazeCasing::Settings& config,const Launch* given=nullptr,const RE::Actor* shooter=nullptr){
        if(!onEngineThread()||!player||parts.empty()||!config.magazines)return false;
        const auto now=std::chrono::steady_clock::now();
        if(now-lastSpawn<std::chrono::milliseconds(150))return false;   // one reload cannot drop faster than this
        const auto root=dynamicNode(player);if(!root)return false;
        if(session!=current||parent.get()!=root){clear();session=current;parent.reset(root);}
        if(!finite(box.center)||!finite(box.longAxis)||!finite(box.thinAxis))return false;
        for(const auto& p:parts)if(!p.object||!finite(point(p.start.translate)))return false;
        while(entries.size()>=std::min<std::size_t>(config.magazineLimit,hardLimit))remove(0);
        Entry e;e.parts=std::move(parts);e.origin=box.center;
        const float yaw=(shooter?shooter:player)->GetAngleZ();
        const V3 right{std::cos(yaw),-std::sin(yaw),0},forward{std::sin(yaw),std::cos(yaw),0};
        const float v[6]{random(),random(),random(),random(),random(),random()};
        e.body.start(box,given&&finite(given->velocity)&&finite(given->spinAxis)&&std::isfinite(given->spinRate)?*given:launch(right,forward,v));
        for(auto& p:e.parts){
            hazeWeaponVisuals::stripCollision(p.object.get());p.object->name="Haze_DroppedMagazine";p.object->SetAppCulled(false);
            parent->AttachChild(p.object.get(),true);
            if(p.object->parent!=parent.get()){detach(e);return false;}
        }
        probe(player,e.body);
        place(e);entries.push_back(std::move(e));lastSpawn=now;
        if(reported++<4)HAZE_DIAG_INFO("Haze dropped magazine: parts={} shown={} max={} lifetime={}s ground={}; visual only, no inventory/save",
            entries.back().parts.size(),entries.size(),config.magazineLimit,config.magazineLifetime,entries.back().body.ground);
        return true;
    }
    void update(RE::PlayerCharacter* player,float dt,bool running,bool paused,std::uint64_t current,const hazeCasing::Settings& config){
        if(!onEngineThread())return;
        const auto root=running?dynamicNode(player):nullptr;
        if(!config.magazines||!running||!root||session!=current||parent.get()!=root){clear();return;}
        while(entries.size()>std::min<std::size_t>(config.magazineLimit,hardLimit))remove(0);
        if(paused||!std::isfinite(dt)||dt<=0)return;
        elapsed+=std::min(dt,.25f);
        if(elapsed<1.f/30.f)return;
        unsigned probes=0;
        for(std::size_t i=0;i<entries.size();){
            auto& e=entries[i];const bool moving=!e.body.resting;
            if(e.body.needsProbe()&&probes<2){++probes;probe(player,e.body);}
            if(e.body.advance(elapsed,config.magazineLifetime)){remove(i);continue;}
            if(moving)place(e);
            ++i;
        }
        elapsed=0;
        if(entries.empty())parent.reset();   // never pin an empty cell scene while idle
    }
};
inline Display display;
inline Display npcDisplay;   // NPC magazines (MCM [NpcGun] bMagazines, default off)
}
