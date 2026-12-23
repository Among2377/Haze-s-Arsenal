// run-time perk value table (HazePerkValues.txt). Shipped file == compiled defaults, override, rejection.
#include "../../marksmanship/src/PerkValueLoader.h"
#include "../../marksmanship/src/PerkPolicy.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
using namespace hazePerkValueTable;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
static bool same() {
    for (const auto& r : hazePerkValues::rows) for (std::size_t i = 0; i < r.size; ++i) if (r.values[i] != r.defaults[i]) return false;
    return true;
}
int main(int argc, char** argv) {
    check(argc > 1, "path to HazePerkValues.txt");
    std::ifstream file(argv[1], std::ios::binary);
    check(file.good(), "HazePerkValues.txt readable");
    auto r = apply(file);
    check(r.rejected == 0 && r.changed == 0 && r.tables == std::size(hazePerkValues::rows), "shipped table == compiled tables, every table listed");
    check(same(), "run-time copies equal the defaults");
    r = apply("p3_damage|0.25,0.5,0.75,1,1.25\n");
    check(r.tables == 1 && r.changed == 5 && hazePerkValues::p3_damage[4] == 1.25f && hazePerkValues::defaults::p3_damage[4] == 1.f, "override only the run-time copy");
    r = apply("p3_damage|0.2,0.4\n"                 // wrong count
              "p3_damage|0.2,0.4,x,0.8,1\n"         // bad number
              "p3_damage|0.2,0.4,0.6,0.8,5000\n"    // out of range
              "p999_none|1\n"                       // unknown table
              "p3_damage 0.2\n");                   // missing |
    check(r.rejected == 5 && r.tables == 0 && same(), "bad lines rejected whole");
    r = apply("\xEF\xBB\xBF# c\r\np3_damage | 0.3, 0.4, 0.6, 0.8, 1 \r\np3_damage|0.1,0.4,0.6,0.8,1\n");
    check(r.tables == 1 && r.rejected == 1 && hazePerkValues::p3_damage[0] == .3f, "BOM/CRLF/spaces accepted, duplicate rejected");
    // meaning-based ranges per table kind.
    r = apply("p40_rounds|-1000,-1000,-1000\n"         // negative round count
              "p51_rounds|1,2.5,3\n"                   // count must be whole
              "p40_chance|0.3,0.4,1.5\n"               // chance above 1
              "p132_sneakMultiplier|0,1.37,1.5\n"      // multiplier must stay positive
              "p74_seconds|1,1.5,90\n"                 // seconds above 60
              "p84_armor|5,10,-15\n");                 // negative points
    check(r.rejected == 6 && r.tables == 0 && same(), "values outside their kind's range rejected whole");
    r = apply("p40_rounds|0,7,100\np3_damage|0,0.4,0.6,0.8,10\n");
    check(r.tables == 2 && r.rejected == 0, "range edges accepted");
    // P120 is consumed as 1 + value (+ head bonus): an additive bonus, so 0 = no extra.
    r = apply("p120_sneakMultiplier|0,0,0\n");
    check(r.tables == 1 && r.rejected == 0, "P120 additive bonus accepts 0");
    check(std::all_of(std::begin(hazePerkValues::rows), std::end(hazePerkValues::rows), [](const auto& row) {
              for (std::size_t i = 0; i < row.size; ++i) if (row.defaults[i] < row.min || row.defaults[i] > row.max) return false; return true; }),
          "every built-in value lies in its range");
    check(haze::marksmanship::casketReloadTarget(100, 30, -1000) == 30 && haze::marksmanship::casketReloadTarget(100, 30, 5) == 35 &&
          haze::marksmanship::casketReloadTarget(-3, 30, 5) == 0, "casket target never negative, default bonus unchanged");
    reset();
    check(same(), "reset restores the defaults");
    std::printf("%d perk value table checks passed\n", checks);
}
