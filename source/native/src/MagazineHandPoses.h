// Generated from project/magazine_drop/hand_poses.json (tools: make_hand_pose_table.py). Do not hand edit.
#pragma once
namespace hazeMagazineVisual {
// Weapon bone relative to the support hand when the magazine is seated, per reload family (marker HazeMagVisualHand<N>).
struct HandPose { float quaternion[4]; float translation[3]; };   // x y z w
inline constexpr HandPose handPoses[] = {
    {{0.f, 0.f, 0.f, 1.f}, {0.f, 0.f, 0.f}},   // 0: no table row (pose captured when the magazine left the gun)
    {{0.7096348f, 0.1679145f, -0.0549014f, 0.6820623f}, {-7.22933f, -5.87204f, -13.27901f}},   // 1: first person: rifle sneaking
    {{0.6662619f, 0.0144388f, 0.0806368f, 0.7412047f}, {-4.50421f, -2.82418f, 13.83121f}},   // 2: first person: pistol
    {{0.3721550f, 0.6576700f, 0.0076313f, 0.6549142f}, {-13.15989f, -0.83082f, 12.38579f}},   // 3: rson: OpenAnimationReplacer/Haze AA12/Reload/dlc01/crossbow_reload.hkx
    {{0.3995614f, 0.6361752f, 0.1109355f, 0.6506344f}, {-10.14148f, -8.48971f, 8.97914f}},   // 4:  OpenAnimationReplacer/Haze AA12/Reload/dlc01/sneakcrossbow_reload.hkx
    {{0.4720662f, 0.5190184f, 0.3946049f, 0.5933468f}, {-15.16163f, -3.80153f, 17.76565f}},   // 5: lacer/Haze BBMR deserteagle_silver_sc/Reload/dlc01/crossbow_reload.hkx
};
}
