#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace hazeShotgun {
// Action and reload mechanism are independent. Neither implies the other.
enum class ActionType : std::uint8_t { Pump, Automatic, SemiAutomatic };   // R3: one shot per press, no pump
enum class ReloadType : std::uint8_t { ShellByShell, DetachableMagazine };
enum class View : std::uint8_t { FirstPerson, ThirdPerson };
struct PelletCount { std::uint16_t value=0; };
struct Degrees { double value=0; };
struct WorldUnits { double value=0; };
// Match the marksmanship perk distance scale (128 world units = 6 feet).
inline constexpr double WorldUnitsPerFoot=128./6.;
inline constexpr WorldUnits feet(double value) noexcept {return {value*WorldUnitsPerFoot};}
struct DamageMultiplier { double value=0; };
struct XpScale { double value=0; };
inline constexpr std::uint16_t MaxPellets=64; // Technical bound, not gun balance.
inline constexpr unsigned effectivePellets(PelletCount base,unsigned bonus) noexcept {
    if(!base.value||base.value>MaxPellets)return 0;
    return base.value+std::min(bonus,unsigned(MaxPellets-base.value));
}
inline constexpr double Pi=3.14159265358979323846;
struct FalloffSpec {
    WorldUnits start{}, end{};
    DamageMultiplier minimum{};
};
struct ShotgunSpec {
    ActionType action=ActionType::Pump;
    ReloadType reload=ReloadType::ShellByShell;
    PelletCount pellets{};
    Degrees spreadHorizontal{}, spreadVertical{}; // Ellipse half-angles.
    FalloffSpec falloff{};
    XpScale xp{}; // Scaling only; the engine owns per-shell accounting.
};
inline bool validFalloff(const FalloffSpec& f) noexcept {
    return std::isfinite(f.start.value)&&std::isfinite(f.end.value)&&
        std::isfinite(f.minimum.value)&&f.start.value>=0&&f.end.value>f.start.value&&
        f.minimum.value>=0&&f.minimum.value<=1;
}
// R9: the table splits by use - warhead (pellets, spreadHorizontal / Vertical, falloff, xp: Ballistics),
// action (action: pump / semi / auto) and reload (reload: shells or a magazine; with input and pose the held gun's).
inline bool valid(const ShotgunSpec& s) noexcept {
    return (s.action==ActionType::Pump||s.action==ActionType::Automatic||s.action==ActionType::SemiAutomatic)&&
        (s.reload==ReloadType::ShellByShell||s.reload==ReloadType::DetachableMagazine)&&
        s.pellets.value>0&&s.pellets.value<=MaxPellets&&
        std::isfinite(s.spreadHorizontal.value)&&std::isfinite(s.spreadVertical.value)&&
        s.spreadHorizontal.value>=0&&s.spreadHorizontal.value<=180&&
        s.spreadVertical.value>=0&&s.spreadVertical.value<=180&&validFalloff(s.falloff)&&
        std::isfinite(s.xp.value)&&s.xp.value>=0;
}
inline std::optional<double> damageFalloff(const FalloffSpec& f,WorldUnits distance) noexcept {
    if(!validFalloff(f)||!std::isfinite(distance.value)||distance.value<0)return std::nullopt;
    if(distance.value<=f.start.value)return 1.;
    if(distance.value>=f.end.value)return f.minimum.value;
    const auto t=(distance.value-f.start.value)/(f.end.value-f.start.value);
    return 1.-t*(1.-f.minimum.value);
}
// R9: the class numbering of the shotgun class (classNames / cal order: assault, smg, pistol, dmr, sniper, shotgun).
inline constexpr unsigned shotgunClass=5;
// R9: the warhead a shot uses - the gun's own table, else (an instance converted to the shotgun class) the class default.
inline constexpr const ShotgunSpec* warheadOf(const ShotgunSpec* own,bool converted,const ShotgunSpec* classDefault) noexcept {
    return own?own:converted?classDefault:nullptr;
}
struct AngularOffset { double horizontalRadians=0,verticalRadians=0; };
// Two independent uniform [0,1] draws produce a uniform elliptical disk.
// The caller supplies randomness; this policy neither allocates nor queries RNG.
inline std::optional<AngularOffset> spreadOffset(Degrees horizontal,Degrees vertical,
                                                double radiusDraw,double angleDraw) noexcept {
    if(!std::isfinite(horizontal.value)||!std::isfinite(vertical.value)||
       horizontal.value<0||horizontal.value>180||vertical.value<0||vertical.value>180||
       !std::isfinite(radiusDraw)||!std::isfinite(angleDraw)||
       radiusDraw<0||radiusDraw>1||angleDraw<0||angleDraw>1)return std::nullopt;
    const auto radius=std::sqrt(radiusDraw),angle=2.*Pi*angleDraw;
    return AngularOffset{radius*std::cos(angle)*horizontal.value*Pi/180.,
                         radius*std::sin(angle)*vertical.value*Pi/180.};
}

struct Context {
    std::uint64_t session=0;
    std::uint32_t weapon=0;
    View view=View::FirstPerson;
    bool equipped=false;
    bool operator==(const Context&) const=default;
};
inline bool valid(Context c) noexcept {
    return c.session!=0&&c.weapon!=0&&c.equipped&&
           (c.view==View::FirstPerson||c.view==View::ThirdPerson);
}
struct ReloadToken { Context owner{};std::uint64_t generation=0;bool operator==(const ReloadToken&) const=default; };
struct ShellToken { ReloadToken reload{};std::uint64_t cycle=0;bool operator==(const ShellToken&) const=default; };
struct PumpToken { Context owner{};std::uint64_t generation=0;bool operator==(const PumpToken&) const=default; };
class Generation {
    std::uint64_t sequence_=0;
public:
    std::uint64_t next() noexcept {
        if(sequence_==std::numeric_limits<std::uint64_t>::max())return 0;
        return ++sequence_;
    }
};
inline bool validCounts(int loaded,int capacity,int totalStock) noexcept {
    return capacity>0&&loaded>=0&&loaded<=capacity&&totalStock>=loaded;
}

// totalStock follows Magazine's contract: inventory includes loaded rounds.
// Inserting a shell only changes loaded. A shot alone consumes inventory.
// Callers must capture tokens when dispatching actions. Tagging an old callback
// with the latest token defeats any generation guard and is not supported.
class ReloadState {
    Generation generation_{};
    ReloadToken token_{};
    ShellToken shell_{};
    ReloadType type_=ReloadType::ShellByShell;
    bool active_=false,pending_=false,inserted_=false;
    std::uint64_t cycle_=0;
    bool matches(ReloadToken token,Context current) const noexcept {
        return active_&&token.generation!=0&&token==token_&&valid(current)&&current==token_.owner;
    }
public:
    bool active() const noexcept {return active_;}
    bool pendingInsertion() const noexcept {return pending_;}
    ReloadToken token() const noexcept {return active_?token_:ReloadToken{};}
    bool start(Context current,ReloadType type,int loaded,int capacity,int totalStock) noexcept {
        if(active_||!valid(current)||!validCounts(loaded,capacity,totalStock)||
           loaded>=capacity||totalStock<=loaded||
           (type!=ReloadType::ShellByShell&&type!=ReloadType::DetachableMagazine))return false;
        const auto generation=generation_.next();if(!generation)return false;
        token_={current,generation};type_=type;active_=true;pending_=inserted_=false;cycle_=0;shell_={};
        return true;
    }
    ShellToken beginInsertion(Context current,int loaded,int capacity,int totalStock) noexcept {
        if(!matches(token_,current)||type_!=ReloadType::ShellByShell||pending_||
           !validCounts(loaded,capacity,totalStock)||loaded>=capacity||totalStock<=loaded||
           cycle_==std::numeric_limits<std::uint64_t>::max())return {};
        shell_={token_,++cycle_};pending_=true;inserted_=false;return shell_;
    }
    bool insert(ShellToken shell,Context current,int& loaded,int capacity,int totalStock) noexcept {
        if(!matches(shell.reload,current)||!pending_||inserted_||shell.cycle==0||shell!=shell_||
           !validCounts(loaded,capacity,totalStock)||loaded>=capacity||totalStock<=loaded)return false;
        ++loaded;inserted_=true;return true;
    }
    bool finishInsertion(ShellToken shell,Context current) noexcept {
        if(!matches(shell.reload,current)||!pending_||!inserted_||shell!=shell_)return false;
        pending_=inserted_=false;shell_={};return true;
    }
    bool finish(ReloadToken token,Context current) noexcept {
        if(!matches(token,current)||pending_)return false;
        cancel();return true;
    }
    bool completeMagazine(ReloadToken token,Context current,int& loaded,int capacity,int totalStock) noexcept {
        if(!matches(token,current)||type_!=ReloadType::DetachableMagazine||
           !validCounts(loaded,capacity,totalStock))return false;
        loaded=std::min(capacity,totalStock);cancel();return true;
    }
    void cancel() noexcept {
        active_=pending_=inserted_=false;token_={};shell_={};cycle_=0;
        // Do not reset Generation: cancellation/load can never reuse an epoch.
    }
    void invalidate(Context current) noexcept {
        if(active_&&(!valid(current)||current!=token_.owner))cancel();
    }
};

// Pump state is separate from reload style. Cancelled pump actions retain the
// requirement so a camera switch/load/weapon swap cannot unlock an uncycled gun.
class PumpState {
    Generation generation_{};
    Context owner_{};
    PumpToken token_{};
    bool required_=false,active_=false;
public:
    bool required() const noexcept {return required_;}
    bool active() const noexcept {return active_;}
    bool canFire(Context current) const noexcept {return valid(current)&&!required_&&!active_;}
    bool committedShot(ActionType action,Context current) noexcept {
        if(!canFire(current)||(action!=ActionType::Pump&&action!=ActionType::Automatic))return false;
        owner_=current;required_=action==ActionType::Pump;token_={};return true;
    }
    PumpToken begin(Context current) noexcept {
        if(!required_||active_||!valid(current)||current.weapon!=owner_.weapon)return {};
        const auto generation=generation_.next();if(!generation)return {};
        owner_=current;token_={current,generation};active_=true;return token_;
    }
    bool complete(PumpToken token,Context current) noexcept {
        if(!active_||!required_||token.generation==0||token!=token_||
           !valid(current)||current!=owner_)return false;
        active_=required_=false;token_={};return true;
    }
    void cancel() noexcept {active_=false;token_={};}
    void invalidate(Context current) noexcept {
        if(active_&&(!valid(current)||current!=owner_))cancel();
    }
    void restore(ActionType action,bool savedRequirement,Context current) noexcept {
        cancel();owner_=current;required_=action==ActionType::Pump&&savedRequirement;
    }
};
inline bool fireAllowed(Context current,const ReloadState& reload,const PumpState& pump) noexcept {
    // Action readiness only. Ammo, cadence, pending shots and gameplay state
    // remain the existing native firing gate's responsibility.
    return !reload.active()&&pump.canFire(current);
}
} // namespace hazeShotgun
