#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// (1.0; 1.2 feedback_12 lights.md P5): a laser look with
// MODANCHOR laserbeam lines aims its beam at the camera aim point every frame while the laser is on and the gun is drawn:
// one camera ray (the shot's own ray rules: projectile layer, own collision passed), the beam turned about its start point
// from its axis to the aim point and stretched along that axis to the distance (the axis column of its rotation scaled), and
// the end dot (if named) moved to the hit point with a size growing with the distance. First person keeps the HUD dot - the
// world dot stays hidden there. Laser off / another gun / view / sheathe: every moved node gets its own local back.
// Main thread, after the part clips, BELT and the look hides. Nothing saved.
#include "PartMotionBridge.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <vector>

namespace hazeLaserAim {
using P = RE::NiPoint3;
using M = RE::NiMatrix3;
struct Aimed { RE::NiPointer<RE::NiAVObject> node; RE::NiTransform rest; bool culled = false, dot = false; };
inline std::vector<Aimed> aimed;
inline unsigned logs = 0;
inline std::chrono::steady_clock::time_point nextLog{};

inline P add(P a, P b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline P sub(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P scale(P a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline P cross(P a, P b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(P a) { return std::sqrt(dot(a, a)); }
inline P unit(P a) { const float l = length(a); return l > 1e-6f ? scale(a, 1.f / l) : P{0, 1, 0}; }
inline M identity() { M m{}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m.entry[i][j] = i == j ? 1.f : 0.f; return m; }
inline P mul(const M& m, P v) {
    return {m.entry[0][0] * v.x + m.entry[0][1] * v.y + m.entry[0][2] * v.z, m.entry[1][0] * v.x + m.entry[1][1] * v.y + m.entry[1][2] * v.z,
            m.entry[2][0] * v.x + m.entry[2][1] * v.y + m.entry[2][2] * v.z};
}
inline M mul(const M& a, const M& b) {
    M r{}; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { float s = 0; for (int k = 0; k < 3; ++k) s += a.entry[i][k] * b.entry[k][j]; r.entry[i][j] = s; }
    return r;
}
// General 3x3 inverse (a stretched parent is not orthonormal). nullopt when singular.
inline std::optional<M> inverse(const M& m) {
    const auto& e = m.entry;
    const float c00 = e[1][1] * e[2][2] - e[1][2] * e[2][1], c01 = e[1][2] * e[2][0] - e[1][0] * e[2][2], c02 = e[1][0] * e[2][1] - e[1][1] * e[2][0];
    const float det = e[0][0] * c00 + e[0][1] * c01 + e[0][2] * c02;
    if (!std::isfinite(det) || std::fabs(det) < 1e-9f) return std::nullopt;
    const float d = 1.f / det; M r{};
    r.entry[0][0] = c00 * d; r.entry[0][1] = (e[0][2] * e[2][1] - e[0][1] * e[2][2]) * d; r.entry[0][2] = (e[0][1] * e[1][2] - e[0][2] * e[1][1]) * d;
    r.entry[1][0] = c01 * d; r.entry[1][1] = (e[0][0] * e[2][2] - e[0][2] * e[2][0]) * d; r.entry[1][2] = (e[0][2] * e[1][0] - e[0][0] * e[1][2]) * d;
    r.entry[2][0] = c02 * d; r.entry[2][1] = (e[0][1] * e[2][0] - e[0][0] * e[2][1]) * d; r.entry[2][2] = (e[0][0] * e[1][1] - e[0][1] * e[1][0]) * d;
    return r;
}
// The rotation taking unit a to unit b (Rodrigues).
inline M align(P a, P b) {
    const float c = std::clamp(dot(a, b), -1.f, 1.f);
    if (c < -.9999f) {   // opposite: a half turn about any perpendicular axis
        const P n = unit(std::fabs(a.x) < .9f ? cross(a, {1, 0, 0}) : cross(a, {0, 1, 0}));
        M r{}; const float v[3] = {n.x, n.y, n.z};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.entry[i][j] = 2.f * v[i] * v[j] - (i == j ? 1.f : 0.f);
        return r;
    }
    const P v = cross(a, b); M k{};
    k.entry[0][1] = -v.z; k.entry[0][2] = v.y; k.entry[1][0] = v.z; k.entry[1][2] = -v.x; k.entry[2][0] = -v.y; k.entry[2][1] = v.x;
    const M kk = mul(k, k); M r = identity(); const float f = 1.f / (1.f + c);
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.entry[i][j] += k.entry[i][j] + kk.entry[i][j] * f;
    return r;
}
// The world transform of a child with this local under that parent world (uniform scales only).
inline RE::NiTransform compose(const RE::NiTransform& parent, const RE::NiTransform& local) {
    RE::NiTransform w; w.rotate = mul(parent.rotate, local.rotate); w.scale = parent.scale * local.scale;
    w.translate = add(mul(parent.rotate, scale(local.translate, parent.scale)), parent.translate); return w;
}
// The camera aim point (the crosshair ray to the first surface not the player, at most `range`).
inline std::optional<P> aimPoint(RE::PlayerCharacter* p, float range) {
    auto camera = RE::PlayerCamera::GetSingleton(); if (!camera || !camera->cameraRoot || !p) return std::nullopt;
    P origin{}, dir{}; bool got = false;
    for (auto& child : camera->cameraRoot->GetChildren()) if (auto view = netimmerse_cast<RE::NiCamera*>(child.get())) { got = view->WindowPointToRay(1, 1, origin, dir, 2.f, 2.f); break; }
    if (!got || !std::isfinite(origin.x) || !std::isfinite(dir.x)) return std::nullopt;
    dir = unit(dir); float distance = range;
    auto cell = p->GetParentCell(); auto physics = cell ? cell->GetbhkWorld() : nullptr;
    if (physics) {
        RE::BSReadLockGuard guard(physics->worldLock);
        if (auto world = physics->GetWorld1()) {
            const P end = add(origin, scale(dir, range)); float from = 0.f;
            for (unsigned pass = 0; pass < 4 && from < range; ++pass) {
                RE::hkpWorldRayCastOutput output{};
                hazeAim::cast(*world, *p, add(origin, scale(dir, from)), end, output);
                if (!output.HasHit() || !output.rootCollidable || !std::isfinite(output.hitFraction) || output.hitFraction <= 0.f || output.hitFraction > 1.f) break;
                const float at = from + (range - from) * output.hitFraction;
                if (RE::TESHavokUtilities::FindCollidableRef(*output.rootCollidable) == p) { from = at + 2.f; continue; }
                distance = at; break;
            }
        }
    }
    return add(origin, scale(dir, distance));
}
inline void restore() {
    for (auto& x : aimed) if (x.node) {
        x.node->local = x.rest; if (x.dot && x.node->GetAppCulled() != x.culled) x.node->SetAppCulled(x.culled);
        RE::NiUpdateData u{}; x.node->Update(u);
    }
    aimed.clear();
}
inline Aimed& record(std::vector<Aimed>& next, RE::NiAVObject* n, bool isDot) {
    for (auto& x : aimed) if (x.node.get() == n) { next.push_back(x); return next.back(); }
    next.push_back({RE::NiPointer<RE::NiAVObject>(n), n->local, n->GetAppCulled(), isDot}); return next.back();
}
// Per frame. active = drawn, ready, not akimbo; paused = keep the last pose.
inline void update(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, bool active, bool paused) {
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId()) return;
    if (paused) return;
    const hazePack::ModExt* e = active && w ? hazeModRuntime::extOf(w) : nullptr;
    const auto pub = std::atomic_load(&hazeModRuntime::published);
    auto camera = RE::PlayerCamera::GetSingleton();
    const int view = camera && camera->currentState ? static_cast<int>(camera->currentState->id) : -1;
    const hazePack::ExtLook* look = nullptr; std::size_t position = 0;
    if (e && pub && pub->laser && pub->weapon == w->GetFormID() && (view == 0 || view == 9))
        for (std::size_t q = 0; q < e->positions.size() && q < pub->visual.size(); ++q) {   // the first installed laser look (applyLaser)
            const auto li = pub->visual[q]; if (li < 0 || static_cast<std::size_t>(li) >= e->looks.size()) continue;
            const auto& l = e->looks[static_cast<std::size_t>(li)]; if (!l.laser) continue;
            if (!l.laserAims.empty()) { look = &l; position = q; }
            break;
        }
    if (!look) { if (!aimed.empty()) restore(); return; }
    const bool first = view == 0;
    auto root = hazePartMotionBridge::weaponRoot(p, w, first); if (!root) { if (!aimed.empty()) restore(); return; }
    const auto target = aimPoint(p, 8192.f); if (!target) return;
    RE::NiAVObject* scope = root->GetObjectByName(RE::BSFixedString((std::string(hazeWeaponVisuals::lookPrefix) + e->positions[position].id + "|" + look->id).c_str()));
    if (!scope) scope = root;
    std::vector<Aimed> next; float shownDistance = -1.f, shownStretch = 0.f;
    for (const auto& b : look->laserAims) {
        auto n = hazeWeaponVisuals::findPart(scope, b.shape.c_str()); if (!n || !n->parent) continue;
        auto& beam = record(next, n, false);
        const auto& parent = n->parent->world;
        const auto rest = compose(parent, beam.rest);
        const P a{b.axis[0], b.axis[1], b.axis[2]}, s{b.start[0], b.start[1], b.start[2]};
        const P start = add(mul(rest.rotate, scale(s, rest.scale)), rest.translate);
        const P axis = unit(mul(rest.rotate, a));
        const P to = sub(*target, start); const float distance = length(to);
        if (!std::isfinite(distance) || distance < 1.f) continue;
        const float k = std::clamp(distance / (b.length * rest.scale), .002f, 64.f);
        const M turned = mul(align(axis, scale(to, 1.f / distance)), rest.rotate);
        M stretch = identity(); const float av[3] = {a.x, a.y, a.z};   // the axis column scaled in the beam's own frame
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) stretch.entry[i][j] += (k - 1.f) * av[i] * av[j];
        const M worldLinear = mul(turned, stretch);
        const P worldTranslate = sub(start, mul(worldLinear, scale(s, rest.scale)));
        const auto inv = inverse(parent.rotate); if (!inv || parent.scale <= 0.f) continue;
        n->local.rotate = mul(*inv, worldLinear); n->local.scale = beam.rest.scale;
        n->local.translate = scale(mul(*inv, sub(worldTranslate, parent.translate)), 1.f / parent.scale);
        { RE::NiUpdateData u{}; n->Update(u); }
        shownDistance = distance; shownStretch = k;
        if (b.dot.empty()) continue;
        auto d = hazeWeaponVisuals::findPart(scope, b.dot.c_str()); if (!d || !d->parent) continue;
        auto& dot = record(next, d, true);
        if (first) { if (!d->GetAppCulled()) d->SetAppCulled(true); continue; }   // first person: the HUD dot
        const auto& dp = d->parent->world;   // after the beam update (the dot may be its child)
        const auto dotRest = compose(dp, dot.rest);
        const float restDistance = std::max(1.f, length(sub(dotRest.translate, start)));
        const auto dinv = inverse(dp.rotate); if (!dinv || dp.scale <= 0.f) continue;
        const P at = sub(*target, scale(to, 1.f / distance));   // one unit in front of the surface
        const M dotWorld = mul(align(axis, scale(to, 1.f / distance)), dotRest.rotate);
        const float worldScale = dotRest.scale * std::clamp(distance / restDistance, .05f, 16.f);
        d->local.rotate = mul(*dinv, dotWorld); d->local.scale = worldScale / dp.scale;
        d->local.translate = scale(mul(*dinv, sub(at, dp.translate)), 1.f / dp.scale);
        if (d->GetAppCulled()) d->SetAppCulled(false);
        RE::NiUpdateData u{}; d->Update(u);
    }
    // nodes of the last frame no longer aimed (look / clone changed) get their rest back
    for (auto& x : aimed) if (x.node && std::none_of(next.begin(), next.end(), [&](const Aimed& y) { return y.node == x.node; })) {
        x.node->local = x.rest; if (x.dot) x.node->SetAppCulled(x.culled); RE::NiUpdateData u{}; x.node->Update(u); }
    aimed = std::move(next);
    if (hazeDiagOn() && logs < 64 && shownDistance > 0) if (const auto now = std::chrono::steady_clock::now(); now >= nextLog) {
        nextLog = now + std::chrono::seconds(1); ++logs;
        HAZE_DIAG_INFO("Laser aim: {} {} look {} distance {:.0f} stretch x{:.3f} ({} node(s))", w->GetName() ? w->GetName() : "?", first ? "1p" : "3p", look->id, shownDistance, shownStretch, aimed.size());
    }
}
}
