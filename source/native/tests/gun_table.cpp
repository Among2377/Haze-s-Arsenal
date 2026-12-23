// run-time gun value table (HazeGunTable.txt). The shipped file must equal the compiled tables (no change),
// overrides land only in the run-time copies, and a bad line is rejected whole.
#include "../src/GunTableLoader.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
using namespace hazeGunTable;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
static bool same() {
    for (std::size_t i = 0; i < variants.size(); ++i) {
        const auto &a = variants[i], &b = variantDefaults[i];
        if (a.capacity != b.capacity || a.rate != b.rate || a.semiInterval != b.semiInterval || a.firstLength != b.firstLength ||
            a.firstSound != b.firstSound || a.thirdLength != b.thirdLength || a.thirdSound != b.thirdSound) return false;
        const auto &t = hazeGun::traits[i], &d = hazeGun::traitDefaults[i];
        for (auto [x, y] : {std::pair{t.reloadFirst, d.reloadFirst}, {t.reloadThird, d.reloadThird}, {t.reloadThirdSneak, d.reloadThirdSneak},
                            {t.cycleFirst, d.cycleFirst}, {t.cycleThird, d.cycleThird}, {t.cycleThirdSneak, d.cycleThirdSneak}})
            if (x.length != y.length || x.sound != y.sound || x.attach != y.attach) return false;
    }
    for (std::size_t i = 0; i < hazePrices::catalog.size(); ++i) if (hazePrices::catalog[i].base != hazePrices::catalogDefaults[i].base) return false;
    for (std::size_t i = 0; i < merchantGuns.size(); ++i) if (merchantGuns[i].level != merchantGunDefaults[i].level) return false;
    return true;
}
int main(int argc, char** argv) {
    // 1. The generated file reproduces every built-in value exactly.
    check(argc > 1, "path to HazeGunTable.txt");
    std::ifstream file(argv[1], std::ios::binary);
    check(file.good(), "HazeGunTable.txt readable");
    auto r = apply(file);
    check(r.rejected == 0 && r.changed == 0 && r.guns == 45 && r.ammo == 12, "shipped table == compiled tables");
    check(same(), "run-time copies equal the defaults");
    // 2. Overrides change only the run-time copies.
    r = apply("GUN|0x1019|8|0.9|0.25|5|0.3|5|0.8|7000|10\nTIME|0x1005|cycleFirst|2.5|0.2|0.5\nAMMO|0x2800|9\n");
    const int mag = row(0x1019);
    check(r.guns == 1 && r.times == 1 && r.ammo == 1 && r.rejected == 0 && r.changed > 0, "override counts");
    check(variants[mag].capacity == 8 && variants[mag].rate == .9 && variantDefaults[mag].capacity == 6, "variant override, defaults intact");
    check(hazeGun::traits[row(0x1005)].cycleFirst.length == 2.5 && hazeGun::traitDefaults[row(0x1005)].cycleFirst.length == 2.0, "timing override");
    check(price(0x1019, false)->base == 7000 && merchant(0x1019)->level == 10 && price(0x2800, true)->base == 9, "price and merchant level");
    // 3. Each load starts from the defaults.
    r = apply("");
    check(r.guns == 0 && same(), "empty table = defaults");
    // 4. Bad lines are rejected whole; nothing of them is applied.
    r = apply("GUN|0x1019|0|0.9|0.25|5|0.3|5|0.8|7000|10\n"      // capacity 0
              "GUN|0x1014|8|0.9|0.25|5|0.3|5|0.8|-|10\n"         // retired row
              "GUN|0x1001|8|0.9|0.25|5|0.3|5|0.8|-|10\n"         // removed row
              "GUN|0x1234|8|0.9|0.25|5|0.3|5|0.8|-|10\n"         // unknown local
              "GUN|0x1019|8|0.9|0.25|5|0.3|5|0.8|-|10\n"         // price '-' for a priced gun
              "GUN|0x1019|8|0.9|0.25|5|0.3|5|0.8|7000\n"         // missing field
              "GUN|0x1019|8|nan|0.25|5|0.3|5|0.8|7000|10\n"      // not finite
              "TIME|0x1005|cycleSide|2|0.2|0.5\n"                // unknown posture
              "TIME|0x1005|cycleFirst|0|0.2|0.5\n"               // zero length
              "AMMO|0x1019|9\n"                                  // not an ammo price
              "AMMO|0x2800|1.5\n"                                // not an integer
              "STOCK|0x1019|1\n");                               // unknown record
    check(r.rejected == 12 && r.guns == 0 && r.times == 0 && r.ammo == 0 && same(), "bad lines rejected whole");
    check(r.firstError.rfind("line 1:", 0) == 0, "first error names its line");
    r = apply("GUN|0x1019|8|0.9|0.25|5|0.3|5|0.8|7000|10\nGUN|0x1019|9|0.9|0.25|5|0.3|5|0.8|7000|10\n");
    check(r.guns == 1 && r.rejected == 1 && variants[mag].capacity == 8, "duplicate rejected, first kept");
    r = apply("\xEF\xBB\xBF# comment\r\nGUN | 0x1019 | 8 | 0.9 | 0.25 | 5 | 0.3 | 5 | 0.8 | 7000 | 10 \r\n");
    check(r.guns == 1 && r.rejected == 0 && variants[mag].capacity == 8, "BOM, CRLF and spaces accepted");
    // the same id written differently is still a duplicate TIME.
    r = apply("TIME|0x1005|cycleThird|2|0.2|0.5\nTIME|0x01005|cycleThird|3|0.2|0.5\nTIME|0X1005|cycleThird|4|0.2|0.5\n");
    check(r.times == 1 && r.rejected == 2 && hazeGun::traits[row(0x1005)].cycleThird.length == 2, "TIME duplicate by parsed id");
    // merchantLevel is the sale tier class 1/10/15; other values are rejected whole.
    r = apply("GUN|0x1004|30|0.8|0|1.3|0.233333|2.5|0.2|3000|20\nGUN|0x1019|6|0.75|0.3|5.5|0.333333|5.5|0.833333|6500|10\n");
    check(r.guns == 1 && r.rejected == 1 && merchant(0x1004)->level == 1 && merchant(0x1019)->level == 10, "merchantLevel outside 1/10/15 rejected, tier class accepted");
    reset();
    check(same(), "reset restores the defaults");
    std::printf("%d gun table checks passed\n", checks);
}
