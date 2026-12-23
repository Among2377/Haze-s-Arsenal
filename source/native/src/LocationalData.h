#pragma once
// Generated from CIF damage authoring. Edit the document and review its export.
// CIF classifies anatomy; Haze owns all damage multipliers.
#include <array>
#include <string_view>
namespace hazeLocation {
struct RateSet {float head,heavy,light,neck,torso,arms,legs,unknown,excludedNeck;};
inline constexpr std::string_view baselineSHA="bf76bd592f684e7ff6f99b1a8305c9f50b9a98b21fab7bf5d9c9c44730ac7725";
inline constexpr std::array<RateSet,12> rates{{
    RateSet{1.2f,1.05f,1.1f,1.1f,1.0f,0.6f,0.6f,0.9f,1.0f}, // assault standard
    RateSet{1.2f,1.05f,1.1f,1.1f,1.0f,0.6f,0.6f,0.9f,1.0f}, // assault silver
    RateSet{1.2f,1.0f,1.05f,1.1f,1.0f,0.5f,0.5f,0.9f,1.0f}, // smg standard
    RateSet{1.2f,1.0f,1.05f,1.1f,1.0f,0.5f,0.5f,0.9f,1.0f}, // smg silver
    RateSet{1.35f,1.1f,1.15f,1.2f,1.0f,0.5f,0.5f,0.9f,1.0f}, // pistol standard
    RateSet{1.35f,1.1f,1.15f,1.2f,1.0f,0.5f,0.5f,0.9f,1.0f}, // pistol silver
    RateSet{1.5f,1.3f,1.4f,1.2f,1.0f,0.8f,0.8f,1.0f,1.0f}, // dmr standard
    RateSet{1.5f,1.3f,1.4f,1.2f,1.0f,0.8f,0.8f,1.0f,1.0f}, // dmr silver
    RateSet{2.0f,1.7f,1.8f,1.6f,1.2f,0.9f,0.9f,1.0f,1.2f}, // sniper standard
    RateSet{2.0f,1.7f,1.8f,1.6f,1.2f,0.9f,0.9f,1.0f,1.2f}, // sniper silver
    RateSet{1.2f,1.0f,1.0f,1.1f,1.0f,0.6f,0.6f,0.9f,1.0f}, // shotgun standard
    RateSet{1.2f,1.0f,1.0f,1.1f,1.0f,0.6f,0.6f,0.9f,1.0f}, // shotgun silver
}};
inline constexpr float cqcBonus=0.15f;
inline constexpr std::array<std::string_view,5> headTokens{"Head","Eye","Nose","Jaw","HEAD"};
inline constexpr std::array<std::string_view,2> neckTokens{"Neck","NECK"};
inline constexpr std::array<std::string_view,4> armsTokens{"Arm","Forearm","Hand","Finger"};
inline constexpr std::array<std::string_view,7> legsTokens{"Calf","Thigh","Leg","Upperleg","Lowerleg","Foot","Toe"};
inline constexpr std::array<std::string_view,5> torsoTokens{"Spine","COM","Pelvis","Chest","Body"};
inline constexpr std::array<std::string_view,12> detailKeys{"left_upper_arm","left_forearm","left_hand","right_upper_arm","right_forearm","right_hand","left_thigh","left_calf","left_foot","right_thigh","right_calf","right_foot"};
inline constexpr std::array<std::array<float,12>,12> detailRates{{
    std::array<float,12>{-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f}, // assault standard
    std::array<float,12>{-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f}, // assault silver
    std::array<float,12>{-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f}, // smg standard
    std::array<float,12>{-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f,-1.0f,-1.0f,0.2f}, // smg silver
    std::array<float,12>{-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f}, // pistol standard
    std::array<float,12>{-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f,-1.0f,-1.0f,0.3f}, // pistol silver
    std::array<float,12>{-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f}, // dmr standard
    std::array<float,12>{-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f,-1.0f,-1.0f,0.4f}, // dmr silver
    std::array<float,12>{-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f}, // sniper standard
    std::array<float,12>{-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f}, // sniper silver
    std::array<float,12>{-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f}, // shotgun standard
    std::array<float,12>{-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f,-1.0f,-1.0f,0.5f}, // shotgun silver
}};
}
