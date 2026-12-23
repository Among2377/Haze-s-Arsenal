#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

// perk race conditions follow the CIF damage authoring category
// (Haze_피해배율_기준본.json "category"), exported to HazeRaceCategory.txt as
// plugin|local race id|code. Races missing from the table keep keyword rules.
namespace haze::marksmanship {
enum class RaceCategory : std::uint8_t { unknown, humanoid, undead, animal, other, daedra, vampire, dwarven, dragon, were };
constexpr std::optional<RaceCategory> raceCategoryCode(std::string_view code){
    if(code=="humanoid")return RaceCategory::humanoid;
    if(code=="undead")return RaceCategory::undead;
    if(code=="animal")return RaceCategory::animal;
    if(code=="other")return RaceCategory::other;
    if(code=="daedra")return RaceCategory::daedra;
    if(code=="vampire")return RaceCategory::vampire;
    if(code=="dwarven")return RaceCategory::dwarven;
    if(code=="dragon")return RaceCategory::dragon;
    if(code=="were")return RaceCategory::were;
    return std::nullopt;
}
struct RaceCategoryRow {std::string_view plugin;std::uint32_t local=0;RaceCategory category=RaceCategory::unknown;};
// Strict: three fields, hex local id (<=6 digits), known code. Comments/blank -> nullopt.
constexpr std::optional<RaceCategoryRow> parseRaceCategoryRow(std::string_view line){
    if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
    if(line.empty()||line.front()=='#')return std::nullopt;
    const auto a=line.find('|');if(a==line.npos||a==0)return std::nullopt;
    const auto b=line.find('|',a+1);if(b==line.npos||line.find('|',b+1)!=line.npos)return std::nullopt;
    const auto hex=line.substr(a+1,b-a-1);if(hex.empty()||hex.size()>6)return std::nullopt;
    std::uint32_t local=0;
    for(char c:hex){
        local<<=4;
        if(c>='0'&&c<='9')local|=c-'0';else if(c>='a'&&c<='f')local|=c-'a'+10;else if(c>='A'&&c<='F')local|=c-'A'+10;else return std::nullopt;
    }
    auto category=raceCategoryCode(line.substr(b+1));if(!category)return std::nullopt;
    return RaceCategoryRow{line.substr(0,a),local,*category};
}
// Anti-personnel (AR): humanoid only. Giants (other) and werewolves (were) excluded.
constexpr bool humanoidTarget(RaceCategory c){return c==RaceCategory::humanoid;}
// Monster Hunter (sniper): everything except humans and once-human undead/vampires.
constexpr bool monsterTarget(RaceCategory c){return c!=RaceCategory::unknown&&c!=RaceCategory::humanoid&&c!=RaceCategory::undead&&c!=RaceCategory::vampire;}
// Rest in Peace (shotgun).
constexpr bool restInPeaceTarget(RaceCategory c){return c==RaceCategory::undead||c==RaceCategory::vampire;}
// Blue Snake bleed exclusions (ghost actors are excluded separately).
constexpr bool bleedImmune(RaceCategory c){return c==RaceCategory::undead||c==RaceCategory::dwarven||c==RaceCategory::vampire;}
// Marksman (DMR): animals excluded.
constexpr bool animalTarget(RaceCategory c){return c==RaceCategory::animal;}
}
