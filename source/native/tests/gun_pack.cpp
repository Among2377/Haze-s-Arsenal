// P1: gun pack definition files (haze-gun-pack/v1, GunPackPolicy.h). A bad record is rejected alone,
// a bad header rejects the file, unknown records are ignored, and the pack row keeps the base's other values.
#include "../src/GunPackPolicy.h"
#include "../src/InstanceClassPolicy.h"
#include "../src/ShotgunFeedPolicy.h"
#include "../src/DmrPosePolicy.h"   // R01 ShotFacing
#include "../src/GunInputPolicy.h"   // H01 DrawSettle
#include "../src/Magazine.h"   // R02 seat commit
#include "../src/CombatPolicy.h"   // horizontal recoil
#include "../src/SpinPolicy.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace hazePack;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }

int main() {
    // 1. A valid pack: two guns, timing, comments, CRLF, BOM, an unknown record type.
    const char* good =
        "\xEF\xBB\xBFPACK|haze-gun-pack/v1|Test Pack\r\n"
        "# comment\r\n"
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Test Rifle\r\n"
        "TIME|HazePack_Test.esp|0x800|reloadThird|2.2|0.4|1.1\r\n"
        "TIME|hazepack_test.ESP|0x800|cycleThirdSneak|1.4|0.3|0.5\r\n"
        "TIME|HazePack_Test.esp|0x800|cycleFirst|0.633|0.2|0.3\r\n"
        "TIME|HazePack_Test.esp|0x800|afterloadFirst|1.167|0.4|0.5\r\n"
        "TIME|HazePack_Test.esp|0x800|afterloadThirdSneak|1.4|0.4|0.6\r\n"
        "GUN|HazePack_Test.esp|0x801|0x1005|sniper|4|lever|7|1|0|Test Lever\r\n"
        "MODEL|HazePack_Test.esp|0x801|whatever\r\n"
        "WEAPONREST|HazePack_Test.esp|0x801|1p|0.28,-0.21,-0.76,0.55|8.8,-5.7,13.0|Hip\r\n";   // known (WeaponRest.h), not ignored
    auto r = parse(std::string_view(good), "test.txt");
    check(!r.fileRejected && r.pack == "Test Pack", "header with BOM");
    check(r.guns.size() == 2 && r.rejected == 0 && r.ignored == 1, "two guns, unknown record ignored");
    const auto& a = r.guns[0];
    check(a.local == 0x800 && a.base == 0x1000 && a.baseRow == hazeGunTable::row(0x1000) && a.perkClass == 3 && a.ammo == 1, "gun fields");
    check(a.mode == ufg::FireMode::semi && !a.lever && a.capacity == 20 && a.rate == .15 && a.semiInterval == .2 && a.name == "Test Rifle", "gun values");
    check(a.timing[1] && a.timing[1]->length == 2.2 && a.timing[5] && a.timing[5]->attach == .5 && !a.timing[0], "TIME rows (plugin name case-insensitive)");
    check(a.timing[3] && a.timing[3]->length == .633 && a.timing[6] && a.timing[6]->length == 1.167 && !a.timing[7] && a.timing[8] && a.timing[8]->attach == .6,
          "Z88: cycleFirst / afterloadFirst / afterloadThirdSneak TIME rows");
    check(r.guns[1].mode == ufg::FireMode::bolt && r.guns[1].lever && r.guns[1].perkClass == 4, "lever = bolt + lever flag");

    // 2. Pack row and traits: the pack's values over the base row, everything else the base's.
    const auto& base = variants[a.baseRow];
    const auto v = row(base, a, "Test Rifle", "HazePack_Test.esp");
    check(v.capacity == 20 && v.mode == ufg::FireMode::semi && v.cal == 1 && v.rate == .15 && v.thirdLength == 2.2 && v.thirdSound == .4, "row overrides");
    check(v.id == base.id && v.firstLength == base.firstLength && std::string_view(v.name) == "Test Rifle" && std::string_view(v.owner) == "HazePack_Test.esp", "row keeps base id / first length");
    const auto t = traits(hazeGun::traits[a.baseRow], a);
    check(t.reloadThird.length == 2.2 && t.cycleThirdSneak.length == 1.4 && t.reloadFirst.length == hazeGun::traits[a.baseRow].reloadFirst.length, "traits overrides");
    check(variants[a.baseRow].capacity == variantDefaults[a.baseRow].capacity, "base row untouched");

    // 3. Each bad record is rejected alone.
    const char* bad =
        "PACK|haze-gun-pack/v1|Bad\n"
        "GUN|HazePack_Test.esp|0x900|0x1031|assault|0|automatic|30|0.1|0|Akimbo base\n"     // Akimbo
        "GUN|HazePack_Test.esp|0x901|0x1014|assault|0|automatic|30|0.1|0|Retired base\n"    // retired row
        "GUN|HazePack_Test.esp|0x902|0x9999|assault|0|automatic|30|0.1|0|No base\n"        // not a core gun
        "GUN|HazePack_Test.esp|0x903|0x1000|rifle|0|automatic|30|0.1|0|Bad class\n"
        "GUN|HazePack_Test.esp|0x904|0x1000|assault|6|automatic|30|0.1|0|Bad ammo\n"
        "GUN|HazePack_Test.esp|0x905|0x1000|assault|0|burst|30|0.1|0|Bad mode\n"
        "GUN|HazePack_Test.esp|0x906|0x1000|assault|0|automatic|0|0.1|0|Bad capacity\n"
        "GUN|HazePack_Test.txt|0x907|0x1000|assault|0|automatic|30|0.1|0|Bad plugin\n"
        "GUN|HazePack_Test.esp|0x1000000|0x1000|assault|0|automatic|30|0.1|0|Bad local\n"
        "GUN|HazePack_Test.esp|0x908|0x1000|assault|0|automatic|30|0.1|0|\n"                // empty name
        "GUN|HazePack_Test.esp|0x909|0x1000|assault|0|automatic|30|0.1|0\n"                 // 10 fields
        "TIME|HazePack_Test.esp|0x90A|reloadThird|2|0.3|1\n"                                 // no GUN above
        "GUN|HazePack_Test.esp|0x90B|0x1000|smg|5|automatic|30|0.1|0|Kept\n"
        "TIME|HazePack_Test.esp|0x90B|reloadSide|2|0.3|1\n"                                  // posture unknown
        "TIME|HazePack_Test.esp|0x90B|reloadThird|0|0.3|1\n"                                 // length out of range
        "TIME|HazePack_Test.esp|0x90B|reloadThird|2|0.3|1\n"
        "TIME|HazePack_Test.esp|0x90B|reloadThird|2|0.3|1\n"                                 // duplicate TIME
        "GUN|HazePack_Test.esp|0x90b|0x1000|smg|5|automatic|30|0.1|0|Twice\n"               // same form again
        "PACK|haze-gun-pack/v1|Again\n";
    r = parse(std::string_view(bad), "bad.txt");
    check(!r.fileRejected && r.guns.size() == 1 && r.guns[0].name == "Kept" && r.guns[0].timing[1], "only the good gun kept");
    check(r.rejected == 17 && r.errors.size() == 17, "every bad record counted");

    // 4. A form defined by an earlier file is refused in a later one.
    auto first = parse(std::string_view(good), "a.txt");
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Second\nGUN|HAZEPACK_TEST.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|Clash\n"), "b.txt", first.guns);
    check(r.guns.empty() && r.rejected == 1, "duplicate across files");

    // 5. Header rules reject the whole file.
    r = parse(std::string_view("GUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|No header\n"), "h.txt");
    check(r.fileRejected && r.guns.empty(), "missing header");
    r = parse(std::string_view("PACK|haze-gun-pack/v2|Future\nGUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|X\n"), "v2.txt");
    check(r.fileRejected && r.guns.empty(), "other format version");
    r = parse(std::string_view("# only comments\n\n"), "e.txt");
    check(r.fileRejected, "empty file");

    // 6. P2: SHOP / MODS / VISUAL, each after its GUN; bad ones rejected alone.
    const char* p2 =
        "PACK|haze-gun-pack/v1|P2\n"
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|0|semi|20|0.15|0.2|Rifle\n"
        "SHOP|HazePack_Test.esp|0x800|9000|3|0\n"
        "MODS|HazePack_Test.esp|0x800|base\n"
        "VISUAL|HazePack_Test.esp|0x800|base\n"
        "GUN|HazePack_Test.esp|0x801|0x1004|smg|0|automatic|30|0.1|0|Carbine\n"
        "SHOP|HazePack_Test.esp|0x801|1500|1|1\n"
        "SHOP|HazePack_Test.esp|0x801|1500|1|1\n"        // duplicate SHOP
        "SHOP|HazePack_Test.esp|0x800|10|2|1\n"          // (also duplicate) gift needs tier 1
        "SHOP|HazePack_Test.esp|0x802|10|1|0\n"          // no GUN
        "SHOP|HazePack_Test.esp|0x801|10|4|0\n"          // tier out of range
        "MODS|HazePack_Test.esp|0x801|own\n"             // unknown value
        "MODS|HazePack_Test.esp|0x800|base\n"            // duplicate MODS
        "VISUAL|HazePack_Test.esp|0x801\n";              // 3 fields
    r = parse(std::string_view(p2), "p2.txt");
    check(r.guns.size() == 2 && r.rejected == 7, "P2 records: bad ones rejected alone");
    check(r.guns[0].shop && r.guns[0].shop->price == 9000 && r.guns[0].shop->tier == 3 && !r.guns[0].shop->gift && r.guns[0].baseMods && r.guns[0].baseVisual, "rifle SHOP / MODS / VISUAL");
    check(r.guns[1].shop && r.guns[1].shop->tier == 1 && r.guns[1].shop->gift && !r.guns[1].baseMods && !r.guns[1].baseVisual, "carbine SHOP gift, no MODS / VISUAL");
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P1\nGUN|HazePack_Test.esp|0x800|0x1000|dmr|0|semi|20|0.15|0.2|Rifle\n"), "p1.txt");
    check(!r.guns[0].shop && !r.guns[0].baseMods && !r.guns[0].baseVisual, "P1 pack: not sold, not modifiable, no magazine visual");

    // 7. P3: a core gun's chamber traits answer exactly like its id tables (the plugin now reads the traits).
    using hazeChamber::Reload;
    for (const auto& v : variantDefaults) {
        const auto id = v.id; const auto t = hazeChamber::traits(id);
        bool same = hazeChamber::rounds(t) == hazeChamber::rounds(id) && hazeChamber::bolt(t) == hazeChamber::bolt(id) && hazeChamber::chargeShotgun(t) == hazeChamber::chargeShotgun(id) &&
                    hazeChamber::chargeAction(t) == hazeChamber::chargeAction(id) && hazeChamber::split(t) == hazeChamber::split(id) && t.slide == hazeChargeClips::pistol(id);
        for (int loaded : {0, 1, 29, 30}) same &= hazeChamber::reloadKeyRacks(t, loaded, 30) == hazeChamber::reloadKeyRacks(id, loaded, 30);
        for (auto k : {Reload::normal, Reload::tactical, Reload::empty}) same &= hazeChamber::insertOnly(t, k) == hazeChamber::insertOnly(id, k);
        for (int fp = 0; fp < 2; ++fp) for (int s = 0; s < 2; ++s) {
            const auto a = hazeChamber::tacticalLength(t, fp, s), b = hazeChamber::tacticalLength(id, fp, s), c = hazeChamber::chargeLength(t, fp, s), d = hazeChamber::chargeLength(id, fp, s);
            same &= a.longest == b.longest && a.shortest == b.shortest && c.longest == d.longest && c.shortest == d.shortest;
        }
        check(same, "core chamber traits == id tables");
    }

    // 8. P3 records and the pack gun's chamber traits.
    const char* p3 =
        "PACK|haze-gun-pack/v1|P3\n"
        "GUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|1|0|Rifle\n"
        "CHAMBER|HazePack_Test.esp|0x800|closed|handle\n"
        "CLIP|HazePack_Test.esp|0x800|tactical|1.7|1.4|2.1|2.5\n"
        "CLIP|HazePack_Test.esp|0x800|charge|1.28|1.31|1.29|1.32\n"
        "MUZZLE|HazePack_Test.esp|0x800|-2.175|33.998|-0.055\n"
        "FALLOFF|HazePack_Test.esp|0x800|100|150|0.7\n"
        "MAGAZINE|HazePack_Test.esp|0x800|Haze\\MagazineVisuals\\001000_0.nif|0|2.07|-2.58|6.76|-0.25|-0.13|-0.96|0.96|0.06|-0.26|7.6|3.09|1.17\n"
        "MAGPIECE|HazePack_Test.esp|0x800|Crossbow:0_6|13519|18326|Body0|Mag0\n"
        "GUN|HazePack_Test.esp|0x801|0x1007|pistol|2|semi|7|1|0.2|Pistol\n"
        "CHAMBER|HazePack_Test.esp|0x801|closed|slide\n"              // no CLIP lines: action dropped, chamber kept
        "GUN|HazePack_Test.esp|0x802|0x1011|sniper|4|lever|7|1|0|Lever\n"
        "CHAMBER|HazePack_Test.esp|0x802|open|bolt\n"
        "MAGAZINE|HazePack_Test.esp|0x802|x.nif|0|0|0|0|0|0|1|1|0|0|1|1|1\n"   // no MAGPIECE: dropped
        "CHAMBER|HazePack_Test.esp|0x802|closed|none\n"              // duplicate
        "CLIP|HazePack_Test.esp|0x802|side|1|1|1|1\n"                // kind unknown
        "FALLOFF|HazePack_Test.esp|0x802|150|100|0.5\n"              // end <= start
        "MAGPIECE|HazePack_Test.esp|0x801|a|1|1|b|c\n";              // no MAGAZINE above
    r = parse(std::string_view(p3), "p3.txt");
    check(r.guns.size() == 3 && r.rejected == 6, "P3 records: bad lines and incomplete features counted");
    const auto& rf = r.guns[0];
    check(rf.chamber && rf.chamber->closed && rf.chamber->action == Action::handle && rf.muzzle && (*rf.muzzle)[1] == 33.998f && rf.falloff && rf.falloff->end == 150, "rifle P3 values");
    check(rf.magazine && rf.magazine->pieces.size() == 1 && rf.magazine->pieces[0].vertices == 13519 && rf.magazine->donor == "Haze\\MagazineVisuals\\001000_0.nif" && rf.magazine->drop[9] == 7.6f, "rifle magazine");
    auto ct = chamberTraits(rf);
    check(ct.rounds == 1 && ct.clipSplit && !ct.slide && !ct.bolt && hazeChamber::chargeAction(ct), "handle = split + charge action");
    check(ct.tactical[1][0].longest == 1.7 && ct.tactical[1][1].longest == 1.4 && ct.tactical[0][0].longest == 2.1 && ct.tactical[0][1].longest == 2.5 && ct.charge[0][1].shortest == 1.32, "CLIP order 1P stand, 1P sneak, 3P stand, 3P sneak");
    ct = chamberTraits(r.guns[1]);
    check(r.guns[1].chamber->action == Action::none && ct.rounds == 1 && !ct.clipSplit && !hazeChamber::chargeAction(ct), "slide without CLIP: chamber round only");
    ct = chamberTraits(r.guns[2]);
    check(ct.rounds == 0 && ct.bolt && !ct.boltInsertClip && !r.guns[2].magazine && !r.guns[2].falloff, "lever bolt traits, magazine dropped");
    check(!chamberTraits(r.guns.size() ? parse(std::string_view("PACK|haze-gun-pack/v1|X\nGUN|HazePack_Test.esp|0x800|0x1000|dmr|0|semi|20|1|0.2|R\n"), "x.txt").guns[0] : rf).clipSplit, "no CHAMBER: no 0.99.9 rules");
    // CHAMBER open|handle - split without a chamber round; open|none and closed|handle unchanged
    {
        const auto ro = parse(std::string_view("PACK|haze-gun-pack/v1|Open\nREPLACE|Haze_Arsenal.esp|0x1013|HazePack_Example.esp\n"
            "CHAMBER|Haze_Arsenal.esp|0x1013|open|handle\nCLIP|Haze_Arsenal.esp|0x1013|tactical|1.6|1.6|1.6|1.6\nCLIP|Haze_Arsenal.esp|0x1013|charge|0.8|0.8|0.8|0.8\n"
            "REPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\nCHAMBER|Haze_Arsenal.esp|0x102E|open|none\n"), "open.txt");
        check(ro.guns.size() == 2 && ro.rejected == 0, "open-bolt CHAMBER lines accepted");
        const auto o = chamberTraits(ro.guns[0]), n = chamberTraits(ro.guns[1]);
        check(o.rounds == 0 && o.clipSplit && hazeChamber::openSplit(o) && !hazeChamber::openSplit(n) && !hazeChamber::openSplit(ct) && !hazeChamber::traits(0x1013).openSplit,
              "open|handle = open split; open|none, closed|handle and the core Uzi are not");
        using K = hazeChamber::Reload;
        check(hazeChamber::kind(hazeChamber::split(o), 0, 12, false, true) == K::tactical && hazeChamber::kind(hazeChamber::split(o), 0, 0, false, true) == K::empty &&
              hazeChamber::kind(hazeChamber::split(o), 0, 12, true, true) == K::empty && hazeChamber::kind(hazeChamber::split(n), 0, 12, false, false) == K::normal &&
              hazeChamber::kind(true, 1, 12, false) == K::tactical && hazeChamber::insertOnly(o, K::tactical),
              "open split: rounds left = tactical (insert only), empty / owed = full; open|none = normal; closed split unchanged");
        check(hazeChamber::afterSeatedCancel(K::tactical, false, 32, 100, 0).loaded == 32 && hazeChamber::afterSeatedCancel(K::tactical, false, 32, 100).loaded == 33 &&
              hazeChamber::afterSeatedCancel(K::empty, false, 32, 100, 0).owed, "seated cancel: open bolt keeps the magazine only, closed bolt + 1");
    }

    // 9. P5a-2: FO4-style positions, looks, kind values and look exceptions.
    const char* p5 =
        "PACK|haze-gun-pack/v1|P5\n"
        "MODSLOT|lever|barrel|Barrel|barrels|HazePack_Test.esp|0x900|Lever_barrel\n"
        "MODSLOT|lever|rail1|Rail 1|rails|HazePack_Test.esp|0x901|\n"
        "MODSLOT|lever|rail2|Rail 2|rails|HazePack_Test.esp|0x901|Rail_a,Rail_b\n"           // two positions share one look list
        "MODKIND|lever|barrels|long|damage|pct|10\n"
        "MODKIND|lever|barrels|long|recoil|pct|-5\n"
        "MODKIND|lever|rails|laser|spread|pct|-8\n"
        "GUN|HazePack_Test.esp|0x800|0x1012|sniper|4|lever|7|1|0|Lever\n"
        "MODSTYLE|HazePack_Test.esp|0x800|fo4|lever\n"
        "MODS|HazePack_Test.esp|0x800|base\n"                                   // dropped: MODSTYLE wins
        "MODLOOK|HazePack_Test.esp|0x800|barrels|long_a|Long A|long|a.nif|receiver|P-Barrel|long barrel\n"
        "MODLOOK|HazePack_Test.esp|0x800|barrels|long_b|Long B|long|b.nif|receiver|P-Barrel|\n"
        "MODVALUE|HazePack_Test.esp|0x800|barrels|long_b|damage|pct|15\n"     // replaces the kind's damage only
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_b|muzzle|0|55.3|3.6\n"   // P5b muzzle point
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_b|muzzle|0|1|1\n"      // twice
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_a|place|1,0,0,0,1,0,0,0,1,0.5,37.3,2.3,1\n"   // place
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_a|place|1,0,0\n"       // 3 numbers
        "MODSWAP|HazePack_Test.esp|0x800|barrels|long_a|Textures/Haze/Rec_D.DDS|textures\\Haze\\Blued\\rec_d.dds|-|52.2\n"   // P5c
        "MODSWAP|HazePack_Test.esp|0x800|barrels|long_a|textures\\haze\\rec_d.dds|x.dds|-|-\n"   // same original twice
        "MODGLOBAL|HazePack_Test.esp|0x800|rail1|HazePack_Test.esp|0x950\n"   // P5d
        "MODGLOBAL|HazePack_Test.esp|0x800|rail1|HazePack_Test.esp|0x951\n"   // same position twice
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_b|oar|3\n"
        "MODANCHOR|HazePack_Test.esp|0x800|barrels|long_a|oar|0\n"   // 0 out of range
        "MODSLOT|lever|rail3|Rail 3|rails|HazePack_Test.esp|0x901\n"            // 7 fields (P5b needs 8)
        "MODLOOK|HazePack_Test.esp|0x800|rails|laser|Laser|laser|l.nif|barrel|P-Rail|\n"
        "MODLOOK|HazePack_Test.esp|0x800|rails|laser|Laser again|laser|l.nif|barrel|P-Rail|\n"   // duplicate
        "MODVALUE|HazePack_Test.esp|0x800|rails|nope|spread|pct|1\n"          // no such look
        "MODKIND|lever|rails|laser|warp|pct|1\n"                               // unknown field
        "MODSLOT|lever|barrel|Again|barrels|HazePack_Test.esp|0x900|\n"         // duplicate position
        "GUN|HazePack_Test.esp|0x801|0x1012|sniper|4|lever|7|1|0|Orphan\n"
        "MODSTYLE|HazePack_Test.esp|0x801|fo4|nogroup\n"                        // group without MODSLOT: dropped
        "MODLOOK|HazePack_Test.esp|0x802|barrels|x|X|long|x.nif|r|n|\n";       // no GUN
    r = parse(std::string_view(p5), "p5.txt");
    check(r.guns.size() == 2 && r.rejected == 13, "P5a-2..P5d records: bad lines, dropped features counted");
    const auto& lv = r.guns[0];
    check(lv.ext && lv.ext->positions.size() == 3 && lv.ext->positions[2].list == "rails" && lv.ext->positions[1].kitLocal == 0x901 && !lv.baseMods, "positions from the group, MODS dropped");
    check(lv.ext->looks.size() == 3 && lv.ext->looks[0].effects.size() == 2 && lv.ext->looks[0].nif == "a.nif" && lv.ext->looks[0].parentNode == "P-Barrel", "look A = kind values");
    const auto& lb = lv.ext->looks[1];
    bool dmg15 = false, rec5 = false, dmg10 = false;
    for (const auto& e : lb.effects) { dmg15 |= e.field == hazeMods::Field::damage && e.value == 15; dmg10 |= e.field == hazeMods::Field::damage && e.value == 10; rec5 |= e.field == hazeMods::Field::recoil && e.value == -5; }
    check(dmg15 && rec5 && !dmg10 && lb.effects.size() == 2, "look B: exception replaces the kind's damage, keeps recoil");
    hazeMods::Modifiers mm; check(hazeMods::addEffects(mm, lb.effects) && mm.percent[static_cast<std::size_t>(hazeMods::Field::damage)] == 15, "look effects apply");
    check(!r.guns[1].ext, "group without positions: no extended modification");
    check(lv.ext->positions[0].hides == std::vector<std::string>{"Lever_barrel"} && lv.ext->positions[1].hides.empty() && lv.ext->positions[2].hides.size() == 2, "P5b hide names");
    check(lb.muzzle && (*lb.muzzle)[1] == 55.3f && !lv.ext->looks[0].muzzle, "P5b look muzzle point");
    check(lv.ext->looks[0].place && (*lv.ext->looks[0].place)[10] == 37.3f && (*lv.ext->looks[0].place)[12] == 1.f && !lb.place, "P5b look place transform");
    check(lv.ext->looks[0].swaps.size() == 1 && lv.ext->looks[0].swaps[0].original == "haze\\rec_d.dds" && lv.ext->looks[0].swaps[0].normal.empty() && lv.ext->looks[0].swaps[0].glossiness == 52.2f, "P5c finish swap (key normalised)");
    check(hazePack::textureKey("Data/Textures/A/B.DDS") == "a\\b.dds", "texture key");
    check(lv.ext->globals.size() == 1 && lv.ext->globals[0].position == "rail1" && lv.ext->globals[0].local == 0x950 && lb.oar == 3 && lv.ext->looks[0].oar == 0, "P5d OAR global and look value");

    // 10. P4a: FEED tube (lever / bolt only).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P4\n"
        "GUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|Lever\n"
        "FEED|HazePack_Test.esp|0x800|tube|10\n"         // the Lever form
        "FEED|HazePack_Test.esp|0x800|tube\n"            // twice
        "GUN|HazePack_Test.esp|0x801|0x1000|assault|0|automatic|30|1|0|Auto\n"
        "FEED|HazePack_Test.esp|0x801|tube\n"            // automatic: dropped at the end
        "FEED|HazePack_Test.esp|0x802|tube\n"), "p4.txt");   // no GUN
    check(r.guns.size() == 2 && r.guns[0].tubeFeed && !r.guns[1].tubeFeed && r.rejected == 3, "P4a FEED tube");
    check(r.guns[0].feedSlots == 10, "FEED slots");
    check(!hazeShotgun::clipOutOfInserts(0.9, 0.6) && hazeShotgun::clipOutOfInserts(1.01, 0.6), "clip-out window min 1 s");
    check(!hazeShotgun::clipOutOfInserts(1.5, 1.07) && hazeShotgun::clipOutOfInserts(1.62, 1.07), "clip-out window 1.5 cycles (Lever)");
    check(!hazeShotgun::clipOutOfInserts(1.9, 0) && hazeShotgun::clipOutOfInserts(2.1, 0) && hazeShotgun::clipOutWindow(9) == 4.0, "clip-out window bounds");
    check(hazeShotgun::feedSlots == 16 && hazeShotgun::parseFeedEvent("hazefeedinsert_tp_16") && !hazeShotgun::parseFeedEvent("hazefeedinsert_tp_17"), "feed ordinals 1-16");
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P4\nGUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|M\nFEED|HazePack_Test.esp|0x800|tube|17\n"), "p4b.txt");
    check(!r.guns[0].tubeFeed && r.rejected == 1, "FEED slots out of range");

    // 11. POSE ready and PHASE afterload.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P11\n"
        "GUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|Lever\n"
        "FEED|HazePack_Test.esp|0x800|tube|10\n"
        "POSE|HazePack_Test.esp|0x800|ready\n"
        "POSE|HazePack_Test.esp|0x800|ready\n"            // twice
        "PHASE|HazePack_Test.esp|0x800|afterload|21\n"
        "PHASE|HazePack_Test.esp|0x800|afterload|22\n"     // twice
        "GUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|Bolt\n"
        "POSE|HazePack_Test.esp|0x801|hip\n"              // unknown value
        "PHASE|HazePack_Test.esp|0x801|afterload|19\n"     // out of range
        "PHASE|HazePack_Test.esp|0x801|afterload|30\n"     // no FEED: dropped at the end
        "POSE|HazePack_Test.esp|0x802|ready\n"), "p11.txt");   // no GUN
    check(r.guns.size() == 2 && r.guns[0].readyIdle && r.guns[0].afterLoadPhase == 21 && r.rejected == 6, "POSE ready / PHASE afterload");
    check(!r.guns[1].readyIdle && r.guns[1].afterLoadPhase == 0, "PHASE afterload needs FEED tube");
    check(!r.guns[0].afterLoadAlways, "PHASE afterload without always");
    check(r.guns[0].readyViews == 1, "POSE ready defaults to first person (request 14)");
    // (v14 A2): PHASE afterload |always
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P27\nGUN|HazePack_Test.esp|0x800|0x1011|sniper|4|bolt|5|0.07|0|M\n"
        "FEED|HazePack_Test.esp|0x800|tube|5\nPHASE|HazePack_Test.esp|0x800|afterload|22|always\n"
        "GUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|B\nFEED|HazePack_Test.esp|0x801|tube|5\nPHASE|HazePack_Test.esp|0x801|afterload|22|sometimes\n"), "p27.txt");
    check(r.guns[0].afterLoadPhase == 22 && r.guns[0].afterLoadAlways && r.guns[1].afterLoadPhase == 0 && r.rejected == 1, "PHASE afterload always / unknown flag");
    // (v14 A7): BASE name - a REPLACE gun's HUD name; the gameplay row stays the core's
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P27b\nREPLACE|Haze_Arsenal.esp|0x1011|HazePack_Test.esp\n"
        "BASE|Haze_Arsenal.esp|0x1011|name|Haze* Test Rifle (T3)\nBASE|Haze_Arsenal.esp|0x1011|name|Again\nBASE|Haze_Arsenal.esp|0x1011|name|\n"), "p27b.txt");
    check(r.guns.size() == 1 && r.guns[0].name == "Haze* Test Rifle (T3)" && (r.guns[0].baseSet & (1u << hazePack::baseNameField)) && r.rejected == 2, "BASE name once, not empty");
    {
        const auto row = hazePack::replaceRow(variantDefaults[r.guns[0].baseRow], r.guns[0]);
        check(row.capacity == variantDefaults[r.guns[0].baseRow].capacity && std::string_view(row.name) == variantDefaults[r.guns[0].baseRow].name, "BASE name leaves the gameplay row (the loader sets the name)");
    }
    // BASE selector - the modes when the receiver look has none; once, valid modes only
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P28\nREPLACE|Haze_Arsenal.esp|0x1004|HazePack_Test.esp\n"
        "BASE|Haze_Arsenal.esp|0x1004|selector|auto,auto\nBASE|Haze_Arsenal.esp|0x1004|selector|bolt\nBASE|Haze_Arsenal.esp|0x1004|selector|\n"
        "BASE|Haze_Arsenal.esp|0x1004|selector|auto,semi\nBASE|Haze_Arsenal.esp|0x1004|selector|semi\n"), "p28.txt");
    check(r.guns.size() == 1 && (r.guns[0].baseSet & (1u << hazePack::baseSelectorField)) && r.guns[0].selectorCode == 1 + 2 * 4 && r.rejected == 4,
          "BASE selector auto,semi once (invalid / twice refused)");
    check(hazePack::baseSummary(r.guns[0]) == "selector auto,semi", "BASE selector summary");
    {
        const auto ring = hazeAttach::ring(hazeAttach::automatic, r.guns[0].selectorCode, false, false);
        check(ring.count == 2 && ring.modes[0] == hazeAttach::automatic && ring.modes[1] == hazeAttach::semi &&
              hazeAttach::next(ring, hazeAttach::safe) == hazeAttach::automatic && hazeAttach::next(ring, hazeAttach::automatic) == hazeAttach::semi &&
              hazeAttach::next(ring, hazeAttach::semi) == hazeAttach::safe, "BASE selector ring: safe -> auto -> semi -> safe");
        const auto row = hazePack::replaceRow(variantDefaults[r.guns[0].baseRow], r.guns[0]);
        check(row.mode == variantDefaults[r.guns[0].baseRow].mode, "BASE selector leaves the gameplay row");
    }
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P14\nGUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|M\n"
        "POSE|HazePack_Test.esp|0x800|ready|both\nGUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|B\nPOSE|HazePack_Test.esp|0x801|ready|side\n"), "p14.txt");
    check(r.guns[0].readyViews == 3 && !r.guns[1].readyIdle && r.rejected == 1, "POSE views fp/tp/both");
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P14b\nGUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|M\n"
        "POSE|HazePack_Test.esp|0x800|ready|both\nPOSE|HazePack_Test.esp|0x800|sneakmove|own\nPOSE|HazePack_Test.esp|0x800|sneakmove|own\n"
        "GUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|B\nPOSE|HazePack_Test.esp|0x801|ready|tp\nPOSE|HazePack_Test.esp|0x801|sneakmove|core\n"
        "POSE|HazePack_Test.esp|0x802|sneakmove|own\n"), "p14b.txt");   // twice, unknown value, no GUN
    check(r.guns[0].sneakMoveOwn && r.guns[0].readyIdle && !r.guns[1].sneakMoveOwn && r.guns[1].readyViews == 2 && r.rejected == 3,
        "POSE sneakmove own (2026-11-17)");

    // PHASE clipload - FEED tube only, once, ranges, differs from afterload; the start-phase policy.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|PC\n"
        "REPLACE|Haze_Arsenal.esp|0x1011|HazePack_Test.esp\n"
        "FEED|Haze_Arsenal.esp|0x1011|tube|5\n"
        "PHASE|Haze_Arsenal.esp|0x1011|clipload|24|5\n"
        "PHASE|Haze_Arsenal.esp|0x1011|clipload|25|5\n"         // twice
        "PHASE|Haze_Arsenal.esp|0x1011|afterload|23\n"
        "GUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|B\n"
        "PHASE|HazePack_Test.esp|0x801|clipload|19|5\n"           // value out of range
        "PHASE|HazePack_Test.esp|0x801|clipload|24|17\n"          // rounds out of range
        "PHASE|HazePack_Test.esp|0x801|clipload|24|5\n"), "pc.txt");   // no FEED tube: dropped at the end
    check(r.guns.size() == 2 && r.guns[0].clipLoadPhase == 24 && r.guns[0].clipLoadCount == 5 && r.guns[0].afterLoadPhase == 23, "PHASE clipload parsed");
    check(r.guns[1].clipLoadPhase == 0 && r.rejected == 4, "PHASE clipload refusals");
    check(hazePack::clipLoadStart(24, 5, 5, 0, 30) == 24 && hazePack::clipLoadStart(24, 5, 5, 1, 30) == 3 &&
          hazePack::clipLoadStart(24, 5, 5, 0, 4) == 3 && hazePack::clipLoadStart(0, 0, 5, 0, 30) == 3 &&
          hazePack::clipLoadStart(24, 5, 10, 5, 30) == 24 && hazePack::clipLoadStart(24, 5, 10, 6, 30) == 3, "clip load start phase");
    // PHASE clipload on a shell-loading shotgun (Double Barrel ShellByShell) - kept; a magazine shotgun dropped
    r = parse(std::string_view("PACK|haze-gun-pack/v1|PC2\n"
        "REPLACE|Haze_Arsenal.esp|0x1025|HazePack_Test.esp\nPHASE|Haze_Arsenal.esp|0x1025|clipload|21|2\n"
        "REPLACE|Haze_Arsenal.esp|0x101A|HazePack_Test.esp\nPHASE|Haze_Arsenal.esp|0x101A|clipload|21|2\n"), "pc2.txt");
    check(r.guns.size() == 2 && r.guns[0].clipLoadPhase == 21 && r.guns[0].clipLoadCount == 2 && r.guns[1].clipLoadPhase == 0 && r.rejected == 1,
          "PHASE clipload: shell shotgun kept, magazine shotgun dropped");
    check(hazePack::clipLoadStart(21, 2, 2, 0, 5) == 21 && hazePack::clipLoadStart(21, 2, 2, 1, 5) == 3 && hazePack::clipLoadStart(21, 2, 2, 0, 1) == 3,
          "double barrel clip load start (two empty and two rounds: 21, else 3)");
    // BASE - field table, GUN override, REPLACE row, refusals (unknown / twice / invalid / no gun).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|PB\n"
        "GUN|HazePack_Test.esp|0x800|0x1011|sniper|4|bolt|5|0.07|0|B\n"
        "BASE|HazePack_Test.esp|0x800|capacity|8\n"
        "BASE|HazePack_Test.esp|0x800|capacity|9\n"            // twice
        "BASE|HazePack_Test.esp|0x800|mode|lever\n"
        "BASE|HazePack_Test.esp|0x800|damage|2\n"              // unknown field
        "BASE|HazePack_Test.esp|0x800|rate|0\n"                // out of range
        "REPLACE|Haze_Arsenal.esp|0x101D|HazePack_Test.esp\n"
        "BASE|Haze_Arsenal.esp|0x101D|capacity|6\n"
        "BASE|Haze_Arsenal.esp|0x101D|rate|0.15\n"
        "BASE|Haze_Arsenal.esp|0x101D|semiInterval|0.667\n"
        "BASE|HazePack_Test.esp|0x802|capacity|3\n"), "pb.txt");   // no gun
    check(r.guns.size() == 2 && r.rejected == 4, "BASE refusals");
    check(r.guns[0].capacity == 8 && r.guns[0].lever && r.guns[0].mode == ufg::FireMode::bolt && r.guns[0].baseSet == 3u, "BASE over the GUN line");
    {
        const auto& m = r.guns[1]; check(m.replace && m.baseSet == 13u, "BASE on a REPLACE");
        const Variant core{0x101D, "M1014 JSCS", .6, .6, .15, .15, "Haze_Arsenal.esp", 7, ufg::FireMode::automatic, 5, 0.1666, 0};
        const auto row = hazePack::replaceRow(core, m);
        check(row.capacity == 6 && row.rate == 0.15 && row.semiInterval == 0.667 && row.mode == ufg::FireMode::automatic && row.cal == 5 &&
              row.firstLength == .6 && std::string_view(row.name) == "M1014 JSCS", "REPLACE row: only the BASE fields");
        hazePack::Gun none = m; none.baseSet = 0;
        const auto same = hazePack::replaceRow(core, none);
        check(same.capacity == 7 && same.rate == 0.1666 && same.semiInterval == 0, "REPLACE without BASE: the core row");
        check(hazePack::baseSummary(m) == "capacity 6, rate 0.15, semiInterval 0.667", "BASE summary text");
    }
    // 12. two FO4-style guns in one pack file share one MODSTYLE group.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P12\n"
        "GUN|HazePack_Test.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|Gun A\n"
        "MODSTYLE|HazePack_Test.esp|0x800|fo4|g\n"
        "GUN|HazePack_Test.esp|0x801|0x1011|sniper|4|bolt|5|0.07|0|Gun B\n"
        "MODSTYLE|HazePack_Test.esp|0x801|fo4|g\n"
        "MODSLOT|g|sight|Sight|sights|Haze_Arsenal.esp|0x354B|A_sight\n"), "p12.txt");
    check(r.guns.size() == 2 && r.guns[0].ext && r.guns[1].ext && r.guns[0].ext->positions.size() == 1 && r.guns[1].ext->positions.size() == 1 && r.rejected == 0,
          "two guns of one pack share a MODSTYLE group");

    // 13. REPLACE - a pack gives a core gun a new model as the same form.
    const char* scar =
        "PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "POSE|Haze_Arsenal.esp|0x1020|ready|fp\n"
        "MUZZLE|haze_arsenal.ESP|0x1020|0|40.5|2\n"
        "TIME|Haze_Arsenal.esp|0x1020|reloadThird|2|0.5|1\n"          // the pack's reload
        "SHOP|Haze_Arsenal.esp|0x1020|100|1|0\n"                     // inherited: refused
        "FALLOFF|Haze_Arsenal.esp|0x1020|100|200|0.5\n"              // inherited: refused
        "CHAMBER|Haze_Arsenal.esp|0x1020|closed|handle\n"            // the pack's chamber / clips
        "CLIP|Haze_Arsenal.esp|0x1020|tactical|1.6|1.4|1.7|1.4\n"
        "CLIP|Haze_Arsenal.esp|0x1020|charge|1.2|1.3|1.2|1.3\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|Other.esp\n"                // twice in one file
        "REPLACE|Haze_Arsenal.esp|0x1031|Other.esp\n"                // the Akimbo
        "REPLACE|Haze_Arsenal.esp|0x1000|Haze_Arsenal.esp\n"         // resource = target plugin
        "REPLACE|Other.esp|0x1000|Pack.esp\n"                        // not the core gun's plugin
        "REPLACE|Haze_Arsenal.esp|0x1000\n"                          // fields
        "GUN|Haze_Arsenal.esp|0x1020|0x1000|dmr|3|semi|20|0.3|0.3|Twice\n"   // the replaced form again
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scar\n"
        "MODSLOT|scar|mag|Magazine|mags|HazePack_Example.esp|0x900|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|mags|std|Standard|mag|Haze\\Example\\mag.nif|-|-|20 rounds\n";
    r = parse(std::string_view(scar), "example.txt");
    check(r.guns.size() == 1 && r.rejected == 8, "REPLACE: one entry, inherited lines and bad targets refused");
    {
        const auto& g = r.guns[0];
        check(g.replace && g.plugin == "Haze_Arsenal.esp" && g.local == 0x1020 && g.resource == "HazePack_Example.esp" && g.baseRow == hazeGunTable::row(0x1020), "REPLACE target / resource / row");
        check(g.readyIdle && g.readyViews == 1 && g.muzzle && (*g.muzzle)[1] == 40.5f, "REPLACE takes POSE and MUZZLE");
        check(!g.shop && !g.falloff, "REPLACE keeps the core gun's shop / falloff");
        check(g.timing[1] && g.timing[1]->length == 2 && g.chamber && g.chamber->action == Action::handle && g.tacticalClip && g.chargeClip, "REPLACE takes the pack's reload / chamber / clips");
        const auto t = chamberTraits(g);
        check(t.rounds == 1 && t.clipSplit && t.tactical[1][0].longest == 1.6 && t.tactical[0][0].longest == 1.7, "REPLACE chamber traits from the pack");
        check(g.ext && g.ext->positions.size() == 1 && g.ext->looks.size() == 1, "REPLACE takes FO4 looks");
        check(g.capacity == 20 && g.mode == ufg::FireMode::semi, "REPLACE reports the core row (20 rounds, semi)");
    }
    {   // a second pack replacing the same gun: accepted while parsing; the registry binds the loaded winner
        auto other = parse(std::string_view("PACK|haze-gun-pack/v1|Other\nREPLACE|Haze_Arsenal.esp|0x1020|Other.esp\n"
            "GUN|Haze_Arsenal.esp|0x1020|0x1000|dmr|3|semi|20|0.3|0.3|X\n"), "other.txt", r.guns);
        check(other.guns.size() == 1 && other.rejected == 1, "cross-pack REPLACE kept for the conflict check, GUN on it refused");
        std::vector<Gun> all = r.guns; for (auto& g : other.guns) all.push_back(g);
        all.push_back(parse(std::string_view("PACK|haze-gun-pack/v1|Free\nGUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"), "free.txt").guns[0]);
        const std::string resA = all[0].resource, resB = all[1].resource; bool amb = false;
        auto only = [](std::string x) { return [x](const std::string& r) { return samePlugin(r, x); }; };
        auto both = [&](const std::string& r) { return samePlugin(r, resA) || samePlugin(r, resB); };
        check(pickReplace(all, "Haze_Arsenal.esp", 0x1020, resA, only(resA), amb) == 0 && !amb, "stale text of pack B (plugin gone): pack A (loaded, winner) is bound");
        check(pickReplace(all, "Haze_Arsenal.esp", 0x1020, resB, both, amb) == 1 && !amb, "both loaded: the plugin owning the winning record is bound");
        check(pickReplace(all, "Haze_Arsenal.esp", 0x1020, "Later.esp", both, amb) == -1, "a later plugin overrides the weapon: none (core behaviour)");
        check(pickReplace(all, "Haze_Arsenal.esp", 0x1020, resA, [](const std::string&) { return false; }, amb) == -1, "data left after removal: none");
        std::vector<Gun> twice = {all[0], all[0]}; twice[0].fileTime = 5; twice[1].fileTime = 9;
        check(pickReplace(twice, "Haze_Arsenal.esp", 0x1020, resA, only(resA), amb) == 1 && amb, "old and new text of one pack: the newest, reported");
        check(pickReplace(all, "Haze_Arsenal.esp", 0x1000, resA, both, amb) == -1, "another form: none");
    }

    // 14. STAT and TIER (the Lever pack's lines), refused on a REPLACE gun.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "GUN|HazePack_Example.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|Example Lever\n"
        "STAT|HazePack_Example.esp|0x800|recoil|10\nSTAT|HazePack_Example.esp|0x800|max_spread|15\n"
        "STAT|HazePack_Example.esp|0x800|recovery|0.4\nSTAT|HazePack_Example.esp|0x800|ads_zoom|1.5\n"
        "STAT|HazePack_Example.esp|0x800|ads_max_spread_mult|0\n"
        "STAT|HazePack_Example.esp|0x800|ads_fp_spread_mult|0.6\n"
        "STAT|HazePack_Example.esp|0x800|ads_fp_spread_mult|1.2\n"   // twice and out of range
        "STAT|HazePack_Example.esp|0x800|equip_move_speed|-8\n"
        "STAT|HazePack_Example.esp|0x800|equip_move_speed|-60\n"    // twice and out of range
        "STAT|HazePack_Example.esp|0x800|recoil|9\n"          // twice
        "STAT|HazePack_Example.esp|0x800|ads_zoom|0.5\n"      // out of range
        "STAT|HazePack_Example.esp|0x800|damage|40\n"        // not a STAT field (the pack ESP holds damage)
        "TIER|HazePack_Example.esp|0x800|2|critical_base|30|20\nTIER|HazePack_Example.esp|0x800|2|damage|65|45\n"
        "TIER|HazePack_Example.esp|0x800|3|critical_base|40|20\nTIER|HazePack_Example.esp|0x800|3|damage|85|45\n"
        "TIER|HazePack_Example.esp|0x800|3|damage|90|45\n"    // twice
        "TIER|HazePack_Example.esp|0x800|4|damage|90|45\n"    // tier 4
        "TIER|HazePack_Example.esp|0x800|2|damage|65.5|45\n"  // damage must be whole
        "TIER|HazePack_Example.esp|0x800|2|capacity|20|10\n"  // not a tier field
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "STAT|Haze_Arsenal.esp|0x1020|recoil|1\nTIER|Haze_Arsenal.esp|0x1020|2|damage|60|50\n"   // REPLACE: refused
        "STAT|Haze_Arsenal.esp|0x1020|ads_zoom|1.5\nSTAT|Haze_Arsenal.esp|0x1020|ads_zoom|2\n"), "p16.txt");   // ads_zoom kept (twice refused)
    check(r.guns.size() == 2 && r.rejected == 12, "STAT / TIER parse and refusals");
    {
        const auto& m = r.guns[0];
        check(m.stats[0] == 10.0 && m.stats[3] == 15.0 && m.stats[4] == .4 && m.stats[7] == 1.5 && m.stats[9] == 0.0 && m.stats[13] == .6 && m.stats[14] == -8.0 && statOf("equip_move_speed") == 14 && !m.stats[1] && !m.stats[8], "STAT fields");
        check(m.tiers && (*m.tiers)[2].present && (*m.tiers)[3].present && !(*m.tiers)[1].present, "TIER steps 2 / 3");
        const auto d = static_cast<std::size_t>(hazeMods::Field::damage), c = static_cast<std::size_t>(hazeMods::Field::criticalBase);
        check((*m.tiers)[2].has[d] && (*m.tiers)[2].factor[d] == 65.f / 45.f && (*m.tiers)[3].factor[c] == 2.f, "TIER factor = target / base (first line kept)");
        check(!r.guns[1].tiers && !r.guns[1].stats[0], "REPLACE keeps the core gun's values");
        check(r.guns[1].stats[7] && *r.guns[1].stats[7] == 1.5 && !r.guns[1].stats[8], "Z90: REPLACE STAT ads_zoom only");
        hazeMods::Loadout l; l.tier = 3; hazeMods::Modifiers mod{};
        const hazeMods::TierView view{1, &*m.tiers};
        check(hazeMods::currentTier(view, l) == 3 && hazeMods::canUpgrade(view, l) == hazeMods::Upgrade::maxTier, "pack tier view: current / max");
        hazeMods::applyTier(view, l, mod); check(mod.tier[d] == 85.f / 45.f && mod.tier[c] == 2.f, "pack tier view: factors of tier 3");
        l.tier = 0; check(hazeMods::canUpgrade(view, l) == hazeMods::Upgrade::ok && hazeMods::currentTier(view, l) == 1, "pack tier view: T1 -> T2");
    }

    // 15. a look's own magazine and the barrel shift.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MUZZLE|Haze_Arsenal.esp|0x1020|0|40|2\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|barrel|Barrel|barrel|Haze_Arsenal.esp|0x3549|ScarH_barrel\n"
        "MODSLOT|scarh|muzzle|Muzzle|muzzle|Haze_Arsenal.esp|0x3548|\n"
        "MODSLOT|scarh|mag|Magazine|mag|Haze_Arsenal.esp|0x3547|Mag_A\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|b10|10 inch|barrel|b10.nif|-|-|short\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|barrel|b10|shift|0|-6|0\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|barrel|b10|shift|0|-7|0\n"                     // twice
        "MODLOOK|Haze_Arsenal.esp|0x1020|muzzle|sup|Suppressor|suppressor|sup.nif|barrel|-|quiet\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|muzzle|sup|muzzle|0|60|2\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|mag|pmag|PMAG|mag|pmag.nif|-|-|20\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|pmag|magazine|pmag.nif|1|0|0|0|0|0|1|0|1|0|6|3|1\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|pmag|magpiece|PMAG_body|1253|1848||PMAG_body\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|pmag|magpiece|PMAG_follower|20|30||PMAG_follower\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|mag|bad|Bad|mag|bad.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|bad|magazine|bad.nif|3|0|0|0|0|0|1|0|1|0|6|3|1\n"            // piece 3 of 1: dropped
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|bad|magpiece|B|1|1||B\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|mag|nope|magpiece|B|1|1||B\n"), "p15.txt");   // no such look
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 3, "look magazine / shift parse");
    {
        const auto& e = *r.guns[0].ext;
        check(e.looks[0].shift && (*e.looks[0].shift)[1] == -6.f, "barrel shift");
        check(e.looks[2].magazine && e.looks[2].magazine->pieces.size() == 2 && e.looks[2].magazine->piece == 1 && e.looks[2].magazine->pieces[0].vertices == 1253, "look magazine");
        check(!e.looks[3].magazine, "a look magazine without its drop piece is dropped");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(totalShift(e, looks)[1] == 0.f, "no barrel: no shift");
        looks[0] = 0; check(totalShift(e, looks)[1] == -6.f && followShift(e, looks, e.looks[1])[1] == -6.f, "10 inch barrel: bare and device muzzle move -6");
        check(followShift(e, looks, e.looks[2])[1] == 0.f, "a look without a parent position does not move");
    }

    // 16. (Z3-F01): MODFOLLOW - the NIF's own flash hider follows the barrel.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MUZZLE|Haze_Arsenal.esp|0x1020|0.2499|47.4|4.7499\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|barrel|Barrel|barrel|Haze_Arsenal.esp|0x3549|ScarH_barrel\n"
        "MODSLOT|scarh|muzzle|Muzzle|muzzle|Haze_Arsenal.esp|0x3548|ScarH_muzzle\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|b10|10 inch|barrel|b10.nif|-|-|short\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|barrel|b10|shift|0|-6|0\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|b16|16 inch|barrel|b16.nif|-|-|standard\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|barrel|b16|shift|0|0|0\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|b20|20 inch|barrel|b20.nif|-|-|long\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|barrel|b20|shift|0|4|0\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|muzzle|comp|Compensator|muzzle|comp.nif|barrel|-|x\n"
        "MODFOLLOW|Haze_Arsenal.esp|0x1020|barrel|ScarH_muzzle\n"
        "MODFOLLOW|Haze_Arsenal.esp|0x1020|barrel|Gas_block,ScarH_muzzle\n"     // a name twice per gun
        "MODFOLLOW|Haze_Arsenal.esp|0x1020|-|Gas_block\n"                        // no position
        "MODFOLLOW|Haze_Arsenal.esp|0x1020|barrel|\n"                            // no names
        "MODFOLLOW|Haze_Arsenal.esp|0x1020|stock|Gas_block\n"                    // the group has no such position: dropped after
        "MODFOLLOW|Haze_Arsenal.esp|0x1099|barrel|Gas_block\n"), "p17.txt");    // no such gun
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 5, "MODFOLLOW parse and refusals");
    {
        const auto& e = *r.guns[0].ext;
        check(e.follows.size() == 1 && e.follows[0].position == "barrel" && e.follows[0].names == std::vector<std::string>{"ScarH_muzzle"}, "MODFOLLOW kept");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        std::array<float, 3> applied{}, pos{0.f, 40.40795f, 0.f};
        auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
        auto pass = [&] { const auto d = followStep(applied, positionShift(e, looks, e.follows[0].position)); for (int i = 0; i < 3; ++i) pos[i] += d[i]; };
        pass(); check(pos[1] == 40.40795f && applied == std::array<float, 3>{}, "no barrel look: the flash hider stays");
        looks[0] = 0; pass(); check(near(pos[1], 40.40795f - 6.f) && totalShift(e, looks)[1] == -6.f, "10 inch: flash hider and bare muzzle move together");
        pass(); pass(); check(near(pos[1], 40.40795f - 6.f), "repeated passes (3D sync / slow pass) do not add twice");
        looks[0] = 2; pass(); check(near(pos[1], 40.40795f + 4.f), "10 -> 20 inch: moves by the difference");
        looks[1] = 3; pass(); check(near(pos[1], 40.40795f + 4.f) && followShift(e, looks, e.looks[3])[1] == 4.f, "a compensator on the barrel: same shift (base part hidden)");
        looks[0] = 1; pass(); check(near(pos[1], 40.40795f), "16 inch: home");
        looks[0] = 0; pass(); looks.fill(-1); pass(); check(near(pos[1], 40.40795f) && applied == std::array<float, 3>{}, "parts removed: back home, nothing kept");
        std::array<float, 3> fresh{}, fpos{0.f, 40.40795f, 0.f}; looks[0] = 0;   // a rebuilt 3D (view switch / reequip) starts from nothing
        const auto d = followStep(fresh, positionShift(e, looks, "barrel")); fpos[1] += d[1];
        check(near(fpos[1], 40.40795f - 6.f), "fresh 3D: one shift from the NIF position");
    }

    // 17. SHOTVISUAL, SOUND fire / silent / common, CUE (a REPLACE gun may use all).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "SHOTVISUAL|Haze_Arsenal.esp|0x1020|pack\n"
        "SOUND|Haze_Arsenal.esp|0x1020|fire|HazePack_Example.esp|0x820|HazePack_Example.esp|0x821\n"
        "SOUND|Haze_Arsenal.esp|0x1020|silent|HazePack_Example.esp|0x822|HazePack_Example.esp|0x823\n"
        "SOUND|Haze_Arsenal.esp|0x1020|common|reload,magout,charge\n"
        "CUE|Haze_Arsenal.esp|0x1020|3p|TP_Reload_Full|0.42|HazePack_Example.esp|0x824\n"
        "CUE|Haze_Arsenal.esp|0x1020|1p|fp_charge|1.2|HazePack_Example.esp|0x825\n"
        "SHOTVISUAL|Haze_Arsenal.esp|0x1020|maybe\n"                                                          // pack|haze
        "SOUND|Haze_Arsenal.esp|0x1020|fire|HazePack_Example.esp|0x830|HazePack_Example.esp|0x831\n"   // twice
        "SOUND|Haze_Arsenal.esp|0x1020|silent|HazePack_Example.esp|0x822\n"                          // half a pair
        "SOUND|Haze_Arsenal.esp|0x1020|common|magin\n"                                                        // once per gun
        "SOUND|Haze_Arsenal.esp|0x1020|loud|x.esp|0x1\n"                                                      // unknown kind
        "CUE|Haze_Arsenal.esp|0x1020|2p|fp_charge|1|HazePack_Example.esp|0x825\n"                   // view
        "CUE|Haze_Arsenal.esp|0x1020|1p|fp_charge|61|HazePack_Example.esp|0x825\n"                  // time
        "CUE|Haze_Arsenal.esp|0x1020|1p|fp_charge|1|nope|0x825\n"                                             // plugin
        "CUE|Haze_Arsenal.esp|0x1099|1p|fp_charge|1|HazePack_Example.esp|0x825\n"), "p18.txt");     // no such gun
    check(r.guns.size() == 1 && r.rejected == 9, "SHOTVISUAL / SOUND / CUE parse and refusals");
    {
        const auto& g = r.guns[0];
        check(g.replace && g.packShotVisual, "SHOTVISUAL pack on a REPLACE gun");
        check(g.fireSound && g.fireSound->twoD.local == 0x820 && g.fireSound->threeD.local == 0x821 && g.silentSound && g.silentSound->threeD.local == 0x823, "fire / silent pairs (first kept)");
        check(g.commonOff == (common::reload | common::magout | common::charge), "common sounds off");
        check(g.cues.size() == 2 && !g.cues[0].first && g.cues[0].clip == "tp_reload_full" && g.cues[0].time == .42f && g.cues[1].first && g.cues[1].sound.local == 0x825, "cues (clip id lower case)");
    }
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Free\nGUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"), "p19.txt");
    check(r.guns.size() == 1 && !r.guns[0].packShotVisual && !r.guns[0].fireSound && !r.guns[0].commonOff && r.guns[0].cues.empty(), "no lines: Haze behaviour");

    // 18. [Mod N] of an FO4-style gun counts installed looks, finish looks not.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "GUN|HazePack_Example.esp|0x800|0x1011|sniper|4|lever|10|0.07|0|Haze* Example Lever (T1)\n"
        "SHOP|HazePack_Example.esp|0x800|3000|1|0\n"
        "MODSTYLE|HazePack_Example.esp|0x800|fo4|lever\n"
        "MODSLOT|lever|muzzle|Muzzle|muzzles|Haze_Arsenal.esp|0x3548|\n"
        "MODSLOT|lever|sight|Sight|sights|Haze_Arsenal.esp|0x354B|\n"
        "MODSLOT|lever|paint|Paint|paint|Haze_Arsenal.esp|0x354C|\n"
        "MODLOOK|HazePack_Example.esp|0x800|muzzles|sup|Suppressor|suppressor|s.nif|-|-|x\n"
        "MODLOOK|HazePack_Example.esp|0x800|sights|scope|Scope|scope|c.nif|-|-|x\n"
        "MODLOOK|HazePack_Example.esp|0x800|paint|black|Black|finish|-|-|-|x\n"), "p20.txt");
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 0, "request 20 pack parse");
    {
        const auto& e = *r.guns[0].ext;
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(lookCount(e, looks) == 0, "no looks: 0");
        looks[2] = 2; check(lookCount(e, looks) == 0, "a finish alone is not counted");
        looks[0] = 0; looks[1] = 1; check(lookCount(e, looks) == 2, "suppressor + scope + finish: 2");
        check(hazeMods::displayName("Haze* Example Lever (T1)", 0 + lookCount(e, looks), 1, 2) == "Haze* Example Lever (T2) [Mod 2]", "name: tier rename kept, [Mod N] counts looks");
        looks.fill(-1); check(hazeMods::displayName("Haze* Example Lever (T1)", lookCount(e, looks), 1, 0) == "Haze* Example Lever (T1)", "unmodified: plain name");
    }

    // 19. AIMLOCK off per view (a REPLACE gun may use it; other guns keep the aim lock).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "AIMLOCK|Haze_Arsenal.esp|0x1020|off|fp\n"
        "AIMLOCK|Haze_Arsenal.esp|0x1020|off|tp\n"                     // once per gun
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "AIMLOCK|HazePack_Test.esp|0x800|on|fp\n"                      // off only
        "AIMLOCK|HazePack_Test.esp|0x800|off|3p\n"                     // fp|tp|both
        "AIMLOCK|HazePack_Test.esp|0x800|off|both\n"), "p21.txt");
    check(r.guns.size() == 2 && r.rejected == 3, "AIMLOCK parse and refusals");
    check(r.guns[0].replace && r.guns[0].aimLockOff == 1u && r.guns[1].aimLockOff == 3u, "AIMLOCK views (fp = 1, both = 3, first line kept)");

    // 20. R02 insert-only clips, R03 seat poses, R01 shot facing.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "CLIP|Haze_Arsenal.esp|0x1020|insert_empty|2.1|2.2|2.3|2.4\n"
        "CLIP|Haze_Arsenal.esp|0x1020|insert_tactical|1.1|1.2|1.3|1.4\n"
        "CLIP|Haze_Arsenal.esp|0x1020|insert_tactical|1|1|1|1\n"                                  // twice
        "CLIP|Haze_Arsenal.esp|0x1020|insert_half|1|1|1|1\n"                                      // unknown kind
        "MAGHAND|Haze_Arsenal.esp|0x1020|11|-7.2|-5.8|-13.2|0.7096348|0.1679145|-0.0549014|0.6820623\n"
        "MAGHAND|Haze_Arsenal.esp|0x1020|23|1|2|3|0|0|0|1\n"
        "MAGHAND|Haze_Arsenal.esp|0x1020|23|1|2|3|0|0|0|1\n"                                      // twice
        "MAGHAND|Haze_Arsenal.esp|0x1020|100|1|2|3|0|0|0|1\n"                                     // seat 1-99
        "MAGHAND|Haze_Arsenal.esp|0x1020|12|1|2|3|0.5|0|0|0.5\n"                                  // not a unit quaternion
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|magazine|Magazine|magazine|Haze_Arsenal.esp|0x3547|\n"
        "MODSLOT|scarh|foregrip|Grip|foregrip|Haze_Arsenal.esp|0x3547|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|magazine|drum|Drum|magazine|d.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|magazine|drum|maghand|11|0.5|-1|2\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|magazine|drum|maghand|11|0|0|0\n"                    // once per seat
        "MODLOOK|Haze_Arsenal.esp|0x1020|foregrip|vert|Vertical|foregrip|v.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|foregrip|vert|maghand|11|0|0|-0.5\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|foregrip|vert|maghand|12|0|0|60\n"), "p22.txt");   // |d| <= 50
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 7, "insert clips / MAGHAND / maghand parse and refusals");
    {
        auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
        const auto& g = r.guns[0];
        check(insertPhase(g, false, false) == 0 && insertPhase(g, true, false) == 5 && insertPhase(g, true, true) == 6, "insert phase only when the magazine is out (5 empty, 6 tactical)");
        check(insertLength(g, false, true, true) == 2.2 && insertLength(g, true, false, true) == 1.4 && insertLength(g, true, false, false) == 1.3, "insert lengths [view][sneak]");
        Gun plain = g; plain.insertTacticalClip.reset(); check(insertPhase(plain, true, true) == 0, "no insert_tactical line: the full tactical clip");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        auto s = handSeat(g, looks, 11);
        check(s && s->t[0] == -7.2f && s->q[3] > .68f && !handSeat(g, looks, 12) && !handSeat(g, looks, 5), "seat 11 alone; no seat 12 / 5");
        looks[0] = 0; looks[1] = 1; s = handSeat(g, looks, 11);
        check(s && near(s->t[0], -6.7f) && near(s->t[1], -6.8f) && near(s->t[2], -11.7f) && handSeat(g, looks, 23)->t[2] == 3.f, "installed looks add their offsets (drum + vertical grip)");
    }
    {
        hazePose::ShotFacing f;
        check(!f.advance(.1, 0x1020, 0, 7, true), "no shot: no facing");
        f.shot(0x1020, 3, 7, false);
        check(f.advance(.5, 0x1020, 3, 7, true) && !f.advance(.6, 0x1020, 3, 7, true), "semi: 1 s after the proved shot");
        f.shot(0x1020, 3, 7, true); check(f.advance(1.2, 0x1020, 3, 7, true), "automatic: 1.5 s");
        check(!f.advance(.1, 0x1020, 4, 7, true) && !f.weapon, "another instance ends it");
        f.shot(0x1020, 3, 7, false); check(!f.advance(.1, 0x1020, 3, 8, true), "a new session ends it");
        f.shot(0x1020, 3, 7, false); check(!f.advance(.1, 0x1021, 3, 7, true), "another gun ends it");
        f.shot(0x1020, 3, 7, false); check(!f.advance(.1, 0x1020, 3, 7, false) && !f.advance(.1, 0x1020, 3, 7, true), "not allowed (ADS, reload, menu) ends it");
    }

    // 21. DRAWSETTLE and the draw completion guard.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "DRAWSETTLE|Haze_Arsenal.esp|0x1020|2.5\n"
        "DRAWSETTLE|Haze_Arsenal.esp|0x1020|3\n"                     // once
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "DRAWSETTLE|HazePack_Test.esp|0x800|0.2\n"), "p23.txt");   // 0.5-5 s
    check(r.guns.size() == 2 && r.rejected == 2 && r.guns[0].drawSettle == 2.5 && r.guns[1].drawSettle == 0, "DRAWSETTLE parse");
    {
        ufg::DrawSettle d;
        d.observe(0x1020, 1, true, true, .016, 2.5); check(!d.blocks(), "already drawn at load / swap seen drawn: no wait");
        d.observe(0x1020, 1, true, false, .016, 2.5); check(d.blocks(), "drawing: ADS waits");
        d.observe(0x1020, 1, true, true, .5, 2.5); check(d.blocks(), "drawn state reached early (weaponDraw): still waits for the clip end");
        d.marker(0x1020, 2); check(d.blocks(), "a marker of another equip serial does not settle");
        d.marker(0x1021, 1); check(d.blocks(), "a marker of another gun does not settle");
        d.marker(0x1020, 1); check(!d.blocks() && !d.timedOut, "HazeDrawSettled of this draw: ADS allowed");
        d.observe(0x1020, 1, true, false, .016, 2.5); d.observe(0x1020, 1, true, true, .9, 2.5); check(d.blocks(), "sheathe and draw again: waits again");
        d.observe(0x1020, 1, true, true, 5, 2.5); check(d.blocks(), "an abnormal frame time (load hitch) does not count");
        d.observe(0x1020, 1, true, true, .9, 2.5); d.observe(0x1020, 1, true, true, .9, 2.5); check(!d.blocks() && d.timedOut, "no marker: the timeout settles it (logged)");
        d.observe(0x1020, 1, false, false, .016, 2.5); check(!d.blocks() && !d.weapon, "a gun without DRAWSETTLE never waits");
        d.observe(0x1020, 3, true, false, .016, 2.5); d.observe(0x1030, 4, true, true, .016, 2.5); check(!d.blocks(), "a new gun starts settled");
    }

    // 22. BOLTHOLD / BOLTLAST, the bolt-held state; the seat commit.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "BOLTHOLD|Haze_Arsenal.esp|0x1020|Bolt_Held|bolt_held\n"
        "BOLTHOLD|Haze_Arsenal.esp|0x1020|a|b\n"                                     // once
        "BOLTLAST|Haze_Arsenal.esp|0x1020|3p|tp_fire|tp_fire_last\n"
        "BOLTLAST|Haze_Arsenal.esp|0x1020|1p|fp_fire_ready|fp_fire_ready_last\n"
        "BOLTLAST|Haze_Arsenal.esp|0x1020|1p|fp_fire_sighted|fp_fire_sighted_last\n"
        "BOLTLAST|Haze_Arsenal.esp|0x1020|1p|fp_fire_ready|other\n"                  // once per view + shot clip
        "BOLTLAST|Haze_Arsenal.esp|0x1020|2p|tp_fire|x\n"                            // view
        "BOLTLAST|Haze_Arsenal.esp|0x1020|3p|tp fire|x\n"                            // clip id characters
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "BOLTHOLD|HazePack_Test.esp|0x800|-|-\n"                                     // not both none
        "BOLTHOLD|HazePack_Test.esp|0x800|-|tp_hold\n"
        "BOLTHOLD|HazePack_Test.esp|0x801|a|b\n"), "p24.txt");                       // no GUN
    check(r.guns.size() == 2 && r.rejected == 6, "BOLTHOLD / BOLTLAST parse and refusals");
    check(r.guns[0].boltHold && r.guns[0].boltHoldClip[1] == "bolt_held" && r.guns[0].boltHoldClip[0] == "bolt_held" && r.guns[0].boltLast.size() == 3 &&
          !r.guns[0].boltLast[0].first && r.guns[0].boltLast[0].last == "tp_fire_last" && r.guns[0].boltLast[2].shot == "fp_fire_sighted", "BOLTHOLD clip ids lower-cased, BOLTLAST per view");
    check(r.guns[1].boltHold && r.guns[1].boltHoldClip[1].empty() && r.guns[1].boltHoldClip[0] == "tp_hold" && r.guns[1].boltLast.empty(), "a view with -: no hold clip there");
    {
        using hazeChamber::boltHeld;
        check(!boltHeld(20, false, false, false, false, false) && !boltHeld(1, false, false, false, false, false), "rounds left, nothing owed: closed");
        check(boltHeld(0, false, false, false, false, false), "the last round fired (needsCycle may stay false): held open");
        check(boltHeld(0, false, true, false, true, false), "empty reload before the charge: held (also after the seat)");
        check(!boltHeld(20, false, true, false, true, true), "HazeChargeDone proved: closed while the reload ends");
        check(!boltHeld(1, false, true, false, false, false), "tactical reload: stays closed");
        check(boltHeld(20, true, false, false, false, false), "cancelled after the seat, charge owed: a full magazine stays open");
        check(boltHeld(20, true, true, true, false, false), "separate cycle running: open until it completes");
        check(!boltHeld(20, false, false, false, false, false), "cycle completed (owed cleared): closed");
        // BOLTCOCK - the open-bolt rest pose (back while cocked)
        using hazeChamber::boltCocked;
        check(boltCocked(30, false, false, false, false, false) && !boltCocked(0, false, false, false, false, false), "cocked with rounds; empty = forward");
        check(!boltCocked(30, true, false, false, false, false) && !boltCocked(30, true, true, true, false, false), "charge owed / its cycle running: forward");
        check(!boltCocked(0, false, true, false, true, false) && boltCocked(30, false, true, false, true, true), "empty reload: forward until HazeChargeDone");
        check(boltCocked(5, false, true, false, false, false) && !boltCocked(0, false, true, false, false, false), "other reloads keep the state (rounds left = back)");
        const auto rc = parse(std::string_view("PACK|haze-gun-pack/v1|Cock\nREPLACE|Haze_Arsenal.esp|0x1013|HazePack_Example.esp\n"
            "BOLTCOCK|Haze_Arsenal.esp|0x1013|fp_bolt_back|tp_bolt_back\nBOLTHOLD|Haze_Arsenal.esp|0x1013|a|b\nBOLTCOCK|Haze_Arsenal.esp|0x1013|a|b\n"
            "BOLTLAST|Haze_Arsenal.esp|0x1013|1p|fp_fire|fp_fire_last\n"
            "REPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\nBOLTCOCK|Haze_Arsenal.esp|0x102E|-|-\n"), "cock.txt");
        check(rc.guns.size() == 2 && rc.rejected == 3 && rc.guns[0].boltHold && rc.guns[0].boltCocked && rc.guns[0].boltHoldClip[1] == "fp_bolt_back" &&
              rc.guns[0].boltHoldClip[0] == "tp_bolt_back" && rc.guns[0].boltLast.size() == 1 && !rc.guns[1].boltHold && !rc.guns[1].boltCocked,
              "BOLTCOCK parse: once, not with BOLTHOLD, not both -; BOLTLAST with it");
        auto seated = hazeChamber::afterSeatedCancel(hazeChamber::Reload::empty, false, 20, 40);
        check(seated.loaded == 20 && seated.owed, "empty seat: 20, charge owed");
        seated = hazeChamber::afterSeatedCancel(hazeChamber::Reload::tactical, false, 20, 40);
        check(seated.loaded == 21 && !seated.owed, "tactical seat: 20 + the chambered round");
        // The seat commit puts the pre-seat count back before Magazine::complete, which adds the chambered round itself.
        for (int before : {0, 1}) {
            ufg::Magazine m; m.capacity = 20; m.chamberLimit = 1; m.loaded = before;
            check(m.startReload(40, 1.0), "reload starts");
            const auto k = before ? hazeChamber::Reload::tactical : hazeChamber::Reload::empty;
            const int committed = hazeChamber::afterSeatedCancel(k, false, 20, 40).loaded;
            m.loaded = committed; m.attached = m.ended = true; m.elapsed = 2;
            m.loaded = before;   // uncommit
            check(m.complete(40) && m.loaded == committed, before ? "tactical: 21 once, not 22" : "empty: 20, not 21");
        }
        ufg::Magazine naive; naive.capacity = 20; naive.chamberLimit = 1; naive.loaded = 0; naive.startReload(40, 1.0);
        naive.loaded = 20; naive.attached = naive.ended = true; naive.elapsed = 2;
        check(naive.complete(40) && naive.loaded == 21, "the trap the uncommit avoids: a naive early 20 completes as 21");
        ufg::DrawSettle d; d.observe(0x1020, 1, true, false, .016, 2.5); d.observe(0x1020, 1, true, true, .1, 2.5);
        check(!d.marker(0x1020, 2) && d.blocks() && d.marker(0x1020, 1) && !d.blocks(), "marker() says whether it was this draw's marker");
    }

    // 23. MODANCHOR sightline and the aim lock's sight axis.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|rear|Rear|rearsight|Haze_Arsenal.esp|0x3547|\n"
        "MODSLOT|scarh|sight|Sight|sight|Haze_Arsenal.esp|0x3547|\n"
        "MODGLOBAL|Haze_Arsenal.esp|0x1020|sight|HazePack_Example.esp|0x900\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rearsight|flip|Flip|rearsight|f.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|iron|Iron|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|compm4|CompM4|sight|c.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|bad|Bad|sight|b.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|sightline|0.25,-3.379,11.744|0.25,29.022,12.484\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|sightline|0,0,0|0,10,0\n"            // once per look
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|compm4|sightline|0.254,-6.621,12.042|0.254,18.379,12.042\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rearsight|flip|sightline|0,0,10|0,20,10.5\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|nolook|sightline|0,0,0|0,10,0\n"          // no MODLOOK
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|bad|sightline|0,0,0|0,0.5,0\n"            // shorter than 1
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|bad|sightline|0,0,0|0,10,2\n"             // 11.3 deg from +Y
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|bad|sightline|0,0|0,10,0\n"), "p25.txt"); // two numbers
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 5, "MODANCHOR sightline parse and refusals");
    {
        const auto& g = r.guns[0];
        check(g.ext->looks[1].sightline && (*g.ext->looks[1].sightline)[4] > 29.f && !g.ext->looks[3].sightline, "sight line stored on its look only");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(!sightAxis(g, looks), "no sight look installed: the barrel +Y");
        looks[0] = 0; auto a = sightAxis(g, looks);
        check(a && (*a)[1] > .9996f && (*a)[2] > .02f, "another position's sight line when the sight position is empty");
        looks[1] = 1; a = sightAxis(g, looks);
        const float dz = .74f / std::sqrt(32.401f * 32.401f + .74f * .74f);
        check(a && (*a)[2] - dz < 1e-4f && dz - (*a)[2] < 1e-4f && (*a)[0] == 0.f, "the MODGLOBAL sight position wins (iron: rear -> front, unit)");
        looks[1] = 2; a = sightAxis(g, looks);
        check(a && (*a)[1] == 1.f, "CompM4 line parallel to +Y");
        looks[0] = -1; looks[1] = 3; check(!sightAxis(g, looks), "a refused line leaves +Y");
    }

    // 23z. MODANCHOR altsight - a second sight on a look (dot on top of a scope).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|sight|Sight|sight|Haze_Arsenal.esp|0x3547|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|acog|ACOG RMR|scope|a.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|iron|Iron|sight|i.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|acog|sightline|0,-2,12|0,20,12\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|acog|altsight|0,-2,14.35|0,20,14.35|1.1|2|-\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|acog|altsight|0,-2,14|0,20,14|1.1|-|-\n"       // once per look
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|altsight|0,-2,14|0,20,14|25|-|-\n"       // zoom 1-20
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|altsight|0,-2,14|0,20,14|1.1|0|-\n"      // oar 1-1000000 or -
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|altsight|0,-2,14|0,20,14|1.1|-|2\n"      // eyedistance 3-40 or -
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|iron|altsight|0,-2,14|0,20,14|1.1|-\n"), "p25z.txt");   // field count
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 5, "MODANCHOR altsight parse and refusals");
    {
        const auto& g = r.guns[0];
        check(g.ext->looks[0].alt && g.ext->looks[0].alt->zoom == 1.1f && g.ext->looks[0].alt->oar == 2 && !g.ext->looks[1].alt, "second sight stored on its look");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(!altLook(*g.ext, looks) && sightChoice(g, looks, true).look.empty(), "no look: no second sight");
        looks[0] = 0; auto mainSight = sightChoice(g, looks), alt = sightChoice(g, looks, true);
        check(mainSight.look == "sight/acog" && alt.look == "sight/acog#alt" && alt.line && (*alt.line)[2] > 14.3f && (*mainSight.line)[2] < 12.1f && alt.eyeRef == 1,
            "the applied second sight gives its own line and calibration key");
        looks[0] = 1; check(!altLook(*g.ext, looks) && sightChoice(g, looks, true).look == "sight/iron", "a look without one keeps its own sight");
    }

    // 23b. eye relief reference - a sight look holds its front point (the lens) by default, eyeref rear / front and
    // eyedistance per look; the gun's own SIGHTLINE holds its rear point. STAT recoil_horizontal / _bias.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "SIGHTLINE|Haze_Arsenal.esp|0x1020|0.25,0.687,9.556|0.25,30.53,9.586\n"
        "SIGHTEYE|Haze_Arsenal.esp|0x1020|5.5\n"
        "SIGHTEYE|Haze_Arsenal.esp|0x1020|6\n"                                                // once
        "SIGHTEYE|HazePack_Test.esp|0x9999|6\n"                                               // no gun
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|sight|Sight|sight|Haze_Arsenal.esp|0x3547|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|mbus|MBUS|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|cmore|CMore|sight|c.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|mbus|sightline|0.254,0.687,9.446|0.254,30.53,9.476\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|mbus|eyeref|rear\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|mbus|eyeref|front\n"                         // once
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|cmore|sightline|0.239,-14.258,9.454|0.239,10.742,9.454\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|cmore|eyedistance|8\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|cmore|eyedistance|50\n"                      // once / range
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|cmore|eyeref|middle\n"                      // rear|front only
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "STAT|HazePack_Test.esp|0x800|recoil_horizontal|0.2\n"
        "STAT|HazePack_Test.esp|0x800|recoil_horizontal_bias|-0.3\n"
        "STAT|HazePack_Test.esp|0x800|recoil_horizontal_bias|1.5\n"                           // once / range
        "STAT|Haze_Arsenal.esp|0x1020|recoil_horizontal|0.2\n"), "p25b.txt");                // a REPLACE gun keeps the core row
    check(r.guns.size() == 2 && r.rejected == 7, "Z25 eyeref / eyedistance / STAT recoil_horizontal / Z53 SIGHTEYE parse and refusals");
    {
        const auto& g = r.guns[0];
        const auto& t = r.guns[1];
        check(t.stats[10] && *t.stats[10] == .2 && t.stats[11] && *t.stats[11] == -.3 && !g.stats[10], "STAT recoil_horizontal and its bias stored (GUN only)");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        auto c = sightChoice(g, looks); check(c.look.empty() && c.eyeRef == 0 && c.eyeDistance == 5.5f, "gun line: the rear sight, SIGHTEYE distance (Z53)");
        looks[0] = 0; c = sightChoice(g, looks); check(c.look == "sight/mbus" && c.eyeRef == 0, "eyeref rear on an iron-type look");
        looks[0] = 1; c = sightChoice(g, looks); check(c.look == "sight/cmore" && c.eyeRef == 1 && c.eyeDistance == 8.f, "optic look: the lens, its own distance");
    }
    check(ufg::horizontalKick(.2f, 0.f, 1.f) == .2f && ufg::horizontalKick(.2f, 0.f, -1.f) == -.2f, "Z25 horizontal kick: random both ways at bias 0");
    // STAT projectile_speed - 0.25..4, once per gun; a REPLACE gun keeps the core row.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "STAT|HazePack_Test.esp|0x800|projectile_speed|1.5\n"
        "STAT|HazePack_Test.esp|0x800|projectile_speed|2\n"                                  // once
        "STAT|HazePack_Test.esp|0x800|projectile_speed|5\n"                                  // range (and once)
        "STAT|Haze_Arsenal.esp|0x1020|projectile_speed|2\n"), "p45.txt");                     // REPLACE: core row
    check(r.guns.size() == 2 && r.rejected == 3, "Z45 STAT projectile_speed parse and refusals");
    check(statOf("projectile_speed") == 12 && r.guns[1].stats[12] && *r.guns[1].stats[12] == 1.5 && !r.guns[0].stats[12], "Z45 STAT projectile_speed stored (GUN only)");
    check(ufg::horizontalKick(.2f, 1.f, -1.f) == .2f && ufg::horizontalKick(.2f, -1.f, 1.f) == -.2f, "Z25 bias +-1: one side only");
    // review L12: the recovery returns only what the player did not pull back
    check(ufg::recoveryRemainder(-.02f, 0.f) == -.02f && ufg::recoveryRemainder(-.02f, -.01f) == -.02f, "L12 no / same-way move: full remainder");
    check(std::fabs(ufg::recoveryRemainder(-.02f, .015f) + .005f) < 1e-7f && ufg::recoveryRemainder(-.02f, .03f) == 0.f, "L12 counter move subtracted, never past 0");
    check(ufg::recoveryRemainder(.01f, -.004f) > .0059f && ufg::recoveryRemainder(.01f, -.004f) < .0061f, "L12 yaw right, pulled left");
    {
        const float k = ufg::horizontalKick(.2f, .5f, -1.f); check(k > -1e-6f && k < 1e-6f, "Z25 bias .5: the left end of the range is 0");
        ufg::Recoil rr; rr.shot(.45f, 1.f, -.2f); float yaw = 0, pitch = 0;
        for (int i = 0; i < 100; ++i) { pitch += rr.step(.016f); yaw += rr.stepYaw; }
        check(pitch > .449f && pitch < .451f && yaw < -.199f && yaw > -.201f && rr.idle(), "Z25 Recoil applies the vertical and the signed horizontal kick in full");
    }

    // 24. SIGHTLINE - the gun's own sight line while no sight is installed.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "SIGHTLINE|Haze_Arsenal.esp|0x1020|0.25,-3.379,11.744|0.25,29.022,12.484\n"
        "SIGHTLINE|Haze_Arsenal.esp|0x1020|0,0,0|0,10,0\n"                                   // once
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|sight|Sight|sight|Haze_Arsenal.esp|0x3547|\n"
        "MODSLOT|scarh|foregrip|Grip|foregrip|Haze_Arsenal.esp|0x3547|\n"
        "MODGLOBAL|Haze_Arsenal.esp|0x1020|sight|HazePack_Example.esp|0x900\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|IronSights|Standard|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Sight_T1|T1|sight|t.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Sight_M145|M145|scope|m.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|foregrip|Vert|Vertical|foregrip|v.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|IronSights|sightline|0.25,-3.379,11.744|0.25,29.022,12.484\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|Sight_T1|sightline|0.254,-6.621,12.042|0.254,18.379,12.042\n"
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "SIGHTLINE|HazePack_Test.esp|0x800|0,0,10|0,20,10.3\n"                               // a GUN without FO4 looks
        "GUN|HazePack_Test.esp|0x801|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"                   // no line at all
        "SIGHTLINE|HazePack_Test.esp|0x802|0,0,0|0,10,0\n"                                   // no GUN
        "SIGHTLINE|HazePack_Test.esp|0x801|0,0,0|0,0.5,0\n"                                  // shorter than 1
        "SIGHTLINE|HazePack_Test.esp|0x801|0,0,0|0,10,2\n"                                   // 11.3 deg from +Y
        "SIGHTLINE|HazePack_Test.esp|0x801|nan,0,0|0,10,0\n"                                 // not a number
        "SIGHTLINE|HazePack_Test.esp|0x801|0,0,0|0,10\n"), "p26.txt");                       // two numbers
    check(r.guns.size() == 3 && r.rejected == 6, "SIGHTLINE parse and refusals");
    {
        const auto& g = r.guns[0]; const auto& plain = r.guns[1]; const auto& none = r.guns[2];
        check(g.sightline && plain.sightline && !none.sightline && !g.ext->looks[2].sightline, "SIGHTLINE stored per gun");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        const float iz = .74f / std::sqrt(32.401f * 32.401f + .74f * .74f);
        auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
        auto a = sightAxis(g, looks); check(a && near((*a)[2], iz), "bare gun: its default line (same as Standard's here)");
        looks[1] = 3; a = sightAxis(g, looks); check(a && near((*a)[2], iz), "only a foregrip installed: still the default line");
        looks[0] = 0; a = sightAxis(g, looks); check(a && near((*a)[2], iz), "Standard installed: its own line");
        looks[0] = 1; a = sightAxis(g, looks); check(a && (*a)[1] == 1.f && (*a)[2] == 0.f, "T1 installed: its line, not the default");
        looks[0] = 2; check(!sightAxis(g, looks), "a scope without a line keeps the barrel +Y (not the default line)");
        looks[0] = -1; looks[1] = -1; a = sightAxis(g, looks); check(a && near((*a)[2], iz), "removed again: the default line, nothing left over");
        a = sightAxis(plain, looks); check(a && (*a)[2] > .0149f && (*a)[2] < .0151f, "a GUN without FO4 looks: its own default line");
        check(!sightAxis(none, looks), "a gun without lines: +Y");
    }

    // 25. MODDEFAULT / MODCOST - default options and free positions.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "SIGHTLINE|Haze_Arsenal.esp|0x1020|0.25,-3.379,11.744|0.25,29.022,12.484\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|stock|Stock|stock|Haze_Arsenal.esp|0x354A|\n"
        "MODSLOT|scarh|sight|Sight|sight|Haze_Arsenal.esp|0x3547|\n"
        "MODSLOT|scarh|foregrip|Grip|foregrip|Haze_Arsenal.esp|0x3548|\n"
        "MODSLOT|scarh|paint|Paint|paint|Haze_Arsenal.esp|0x354C|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|stock|Stock_Collapsed|Collapsed|stock|c.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|stock|Stock_Uncollapsed|Uncollapsed|stock|u.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|IronSights|Standard|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Sight_T1|T1|sight|t.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|foregrip|Vert|Vertical|foregrip|v.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|paint|Black|Black|finish|b.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|IronSights|sightline|0.25,-3.379,11.744|0.25,29.022,12.484\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|stock|Stock_Collapsed|Collapsed\n"
        "MODCOST|Haze_Arsenal.esp|0x1020|stock|free\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|sight|IronSights|Standard\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|foregrip|-|미장착\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|paint|-|원본 도색\n"
        "MODCOST|Haze_Arsenal.esp|0x1020|paint|kit\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|stock|Stock_Uncollapsed|x\n"                   // once per position
        "MODCOST|Haze_Arsenal.esp|0x1020|stock|kit\n"                                       // once per position
        "MODCOST|Haze_Arsenal.esp|0x1020|sight|cheap\n"                                     // free|kit
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|muzzle|Nope|x\n"                                // no such MODLOOK
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|railtop|-|x\n"                                  // position not in the group: dropped at the end
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|barrel|Vert|x\n"                                // look of another list (and no position): dropped
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|sight|-|\n"                                     // empty name (after sight's own default: also twice)
        "GUN|HazePack_Test.esp|0x800|0x1000|dmr|1|semi|20|0.15|0.2|Free\n"
        "MODDEFAULT|HazePack_Test.esp|0x800|stock|-|x\n"), "p27.txt");                      // no MODSTYLE
    check(r.guns.size() == 2 && r.guns[0].ext && r.rejected == 8, "MODDEFAULT / MODCOST parse, refusals and drops");
    {
        const auto& e = *r.guns[0].ext;
        check(e.positions[0].hasDefault && e.positions[0].defaultLook == 0 && e.positions[0].free && e.positions[0].defaultName == "Collapsed", "stock: default alias Collapsed, free");
        check(e.positions[1].hasDefault && e.positions[1].defaultLook == 2 && !e.positions[1].free, "sight: default alias Standard, paid");
        check(e.positions[2].hasDefault && e.positions[2].defaultLook == -1 && e.positions[3].defaultLook == -1 && !e.positions[3].free, "virtual defaults (none installed)");
        check(defaultAlias(e, 0, 0) && !defaultAlias(e, 0, 1) && defaultAlias(e, 1, 2) && !defaultAlias(e, 1, 3) && !defaultAlias(e, 2, 4), "default alias per position");
        check(kitDelta(e, 1, -1, 3) == -1 && kitDelta(e, 1, 3, -1) == 1 && kitDelta(e, 1, 3, 3) == 0 && kitDelta(e, 1, -1, -1) == 0, "paid: default->look one kit used, look->default one returned, no change nothing");
        check(kitDelta(e, 1, 3, 2 /* not reached: the alias goes back to the default */) == 0, "paid look -> another look: one used, one returned (net 0)");
        check(kitDelta(e, 0, -1, 1) == 0 && kitDelta(e, 0, 1, -1) == 0 && kitDelta(e, 0, 1, 0) == 0, "free position: nothing used or returned");
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(lookCount(e, looks) == 0, "all defaults: [Mod 0]");
        auto a = sightAxis(r.guns[0], looks); check(a && (*a)[2] > .022f, "default sight: the gun's SIGHTLINE (base state)");
        looks[0] = 1; looks[3] = 5; check(lookCount(e, looks) == 1, "a free stock look counts, a finish does not");
        looks[1] = 3; check(lookCount(e, looks) == 2, "a sight look counts");
    }

    // 25b. (FB): MODDEFAULT look effects in the default state.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|z80\n"
        "MODSLOT|z80|magazine|Mag|magazine|Haze_Arsenal.esp|0x3547|\n"
        "MODSLOT|z80|muzzle|Muzzle|muzzle|Haze_Arsenal.esp|0x3548|\n"
        "MODSLOT|z80|rail|Rail|rail|Haze_Arsenal.esp|0x354B|\n"
        "MODKIND|z80|muzzle|muzzle|muzzle_flash|pct|-20\n"
        "MODKIND|z80|muzzle|muzzle|recoil|pct|-5\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|magazine|Belt|Belt|magazine|b.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|magazine|Drum|Drum|magazine|d.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|muzzle|Hider|Hider|muzzle|h.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|muzzle|Supp|Supp|suppressor|s.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Las|Laser|laser|l.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|laser|Beam|-\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|magazine|Belt|move_speed|pct|-10\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|magazine|Belt|capacity|add|-1\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|muzzle|Hider|recoil|pct|0\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|rail|Las|max_spread|pct|-5\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|rail|Las|move_speed|pct|-2\n"
        "MODBLOCK|Haze_Arsenal.esp|0x1020|rail|Las|magazine\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|magazine|Belt|Belt\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|muzzle|Hider|Hider\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|rail|Las|Laser\n"), "p27b.txt");
    for (const auto& x : r.errors) std::printf("Z80 parse: %s\n", x.c_str());
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 0, "Z80 pack parses");
    {
        const auto& e = *r.guns[0].ext;
        std::array<std::int16_t, maxExtPositions> looks{}; looks.fill(-1);
        check(defaultEffects(e) && effectful(e.looks[0].effects[0]) && !effectful(e.looks[2].effects[1]), "Z80: a default look with a non-zero effect; a 0 MODVALUE is not one");
        auto d = effectLooks(e, looks, true);
        check(d.size() == 3 && d[0].look == 0 && !d[0].installed && d[1].look == 2 && d[2].look == 4 && d[2].moveOnly && !d[0].moveOnly,
              "Z80 / Z81: all defaults - Belt and Hider count, the default laser (never on) its move_speed only");
        check(lookEffects(e, d[2]).size() == 1 && lookEffects(e, d[2])[0].field == hazeMods::Field::moveSpeed && lookEffects(e, d[0]).size() == 2, "Z81: lookEffects filters a moveOnly entry");
        hazeMods::Modifiers m; for (const auto& x : d) check(hazeMods::addEffects(m, lookEffects(e, x)), "Z80 effects add");
        check(m.capacityAdd == -1 && m.percent[static_cast<std::size_t>(hazeMods::Field::moveSpeed)] == -12.f && m.percent[static_cast<std::size_t>(hazeMods::Field::maxSpread)] == 0.f &&
              m.percent[static_cast<std::size_t>(hazeMods::Field::muzzleFlash)] == -20.f && m.percent[static_cast<std::size_t>(hazeMods::Field::recoil)] == 0.f,
              "Z80: MODKIND + MODVALUE per field (the 0 line clears the kind's recoil)");
        looks[0] = 1; d = effectLooks(e, looks, false);
        check(d.size() == 3 && d[0].look == 1 && d[0].installed && d[1].look == 2 && !d[1].installed, "Z80: an installed look replaces its default, installed first");
        looks.fill(-1); looks[2] = 4; d = effectLooks(e, looks, true);
        check(d.size() == 2 && d[0].look == 4 && d[0].installed && !d[0].moveOnly && d[1].look == 2, "Z80: a MODBLOCK on the position drops its default (the laser blocks the magazine); the laser on: all its effects");
        d = effectLooks(e, looks, false);
        check(d.size() == 2 && d[0].look == 4 && d[0].moveOnly && d[1].look == 2, "Z81: the installed laser off - its move_speed still counts, then the muzzle default");
    }

    // 25c. MODANCHOR flashglow.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|z85\n"
        "MODSLOT|z85|rail|Rail|rail|Haze_Arsenal.esp|0x354B|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Fl|Light|flashlight|f.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Fl2|Light 2|flashlight|g.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|flashlight|0,1,0|0,1,0|HazePack_Example.esp|0x8C0\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|flashglow|Lens,Glass|-|-\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl2|flashglow|Lens|1,0.9,0.7|20\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|flashglow|Lens|-|-\n"            // once per look
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl2|flashglow|-|-|-\n"              // no shapes
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Nope|flashglow|Lens|-|-\n"          // no such look
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl2|flashglow|A,A|-|-\n"            // twice
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl2|flashglow|B|1,2,0|-\n"          // colour > 1
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl2|flashglow|B|-|500\n"), "p27c.txt");   // multiplier
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 6, "Z85 flashglow: 2 valid, 6 refused");
    {
        const auto& L = r.guns[0].ext->looks;
        check(L[0].glowShapes.size() == 2 && L[0].glowShapes[1] == "Glass" && !L[0].glowColor && L[0].glowMult == 50.f, "Z85: shapes, default colour and x50");
        check(L[1].glowShapes.size() == 1 && L[1].glowColor && (*L[1].glowColor)[1] > .89f && L[1].glowMult == 20.f && !L[1].flashlight, "Z85: colour and multiplier kept (no flashlight: inert)");
    }

    // 26. (phase 1): R2 instance value fields, R3 helpers.
    {
        using namespace hazeMods;
        auto fe = [](const char* f, const char* o, const char* v) { const auto ff = fieldFrom(f); const auto oo = opFrom(o); return ff && oo ? fieldEffect(*ff, *oo, v) : std::nullopt; };
        check(fe("action", "set", "auto") && fe("action", "set", "semi")->value == 1 && fe("action", "set", "pump")->value == 2 && !fe("action", "set", "burst") && !fe("action", "pct", "auto"), "action set auto|semi|pump only");
        check(fe("class", "set", "assault")->value == 0 && fe("class", "set", "shotgun")->value == 5 && !fe("class", "set", "lmg") && !fe("class", "add", "dmr"), "class set names (= cal numbering)");
        check(fe("rate", "set", "1.5") && !fe("rate", "set", "0.005") && !fe("rate", "set", "11") && !fe("rate", "pct", "10"), "rate set 0.01-10");
        check(fe("semi_interval", "set", "0.2") && fe("semiInterval", "set", "5") && !fe("semi_interval", "set", "0.04") && !fe("semi_interval", "set", "6"), "semi_interval set 0.05-5 (camelCase alias)");
        check(fe("falloff_start", "pct", "-20") && fe("falloffEnd", "pct", "30") && fe("pellet_damage", "pct", "-80") && !fe("falloff_start", "add", "5") && !fe("pellet_damage", "set", "1"), "falloff_start / falloff_end / pellet_damage pct");
        check(fe("falloff_min", "add", "0.1") && fe("falloffMin", "add", "-1") && !fe("falloff_min", "add", "1.5") && !fe("falloff_min", "pct", "10") && !fe("action", "set", "nan"), "falloff_min add |v| <= 1");
        Catalog c;
        for (const char* l : {"VERSION|1", "PART|0|part_r1|stock|1|0|Receiver", "EFFECT|0|action|set|auto", "EFFECT|0|class|set|assault", "EFFECT|0|rate|set|1.2",
                              "PART|1|part_r2|barrel|1|0|Bad", "EFFECT|1|action|set|burst"}) parseLine(c, l);
        check(c.parts.size() == 2 && c.parts[0].usable && c.parts[0].effects.size() == 3 && !c.parts[1].usable && c.rejectedLines == 1, "HazeWeaponMods.txt EFFECT with the new fields (a bad name refuses the part)");
        Modifiers m;
        check(addEffects(m, c.parts[0].effects) && m.action == 0 && m.cls == 0 && m.rate && *m.rate == 1.2f, "action / class / rate stored");
        check(!addEffects(m, {{Field::action, Op::set, 1}}), "a second action set refuses the combination");
        Modifiers n; check(addEffects(n, {{Field::falloffMin, Op::add, .1f}, {Field::falloffMin, Op::add, .05f}, {Field::falloffStart, Op::pct, -20}, {Field::falloffStart, Op::pct, 10}}) &&
                           n.falloffMinAdd > .149f && n.falloffMinAdd < .151f && n.percent[static_cast<std::size_t>(Field::falloffStart)] == -10.f && n.capacityAdd == 0, "falloff_min adds, falloff_start percents sum (no capacity add)");
        Modifiers a; a.action = 0; check(usableAction(a, false, false) == 0 && !usableAction(a, true, false), "auto on a rifle; bolt / lever keeps its own");
        a.action = 2; check(!usableAction(a, false, false) && usableAction(a, false, true) == 2, "pump only on a shotgun base");
        a.action = 1; check(usableAction(a, false, true) == 1 && !usableAction(Modifiers{}, false, true), "semi on a shotgun; nothing set = the gun's own");
        check(keepsOwedCycle(true, false, false) && keepsOwedCycle(false, true, false) && keepsOwedCycle(false, false, true) && !keepsOwedCycle(false, false, false), "an owed cycle stays only for pump / bolt / charging handle");
    }
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|scarh\n"
        "MODSLOT|scarh|receiver|Receiver|receiver|Haze_Arsenal.esp|0x354D|\n"
        "MODKIND|scarh|receiver|auto|action|set|auto\n"
        "MODKIND|scarh|receiver|auto|class|set|assault\n"
        "MODKIND|scarh|receiver|auto|class|set|lmg\n"                                    // unknown class name
        "MODLOOK|Haze_Arsenal.esp|0x1020|receiver|Rcv_Auto|Automatic|auto|r.nif|-|-|x\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|receiver|Rcv_Auto|rate|set|1.3\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|receiver|Rcv_Auto|semi_interval|set|9\n"), "p28.txt");   // out of range
    check(r.guns.size() == 1 && r.rejected == 2 && r.guns[0].ext && r.guns[0].ext->looks[0].effects.size() == 3, "pack MODKIND / MODVALUE with the new fields (bad name / range refused)");
    {
        hazeMods::Modifiers m; check(hazeMods::addEffects(m, r.guns[0].ext->looks[0].effects) && m.action == 0 && m.cls == 0 && m.rate && *m.rate == 1.3f, "a receiver look sets action / class / rate");
    }

    // 27. sixteen positions per gun (receiver), the seventeenth is refused.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Example\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|big\n"
        "MODSLOT|big|p0|P0|l0|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p1|P1|l1|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p2|P2|l2|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p3|P3|l3|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p4|P4|l4|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p5|P5|l5|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p6|P6|l6|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p7|P7|l7|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p8|P8|l8|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p9|P9|l9|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p10|P10|l10|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p11|P11|l11|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p12|P12|l12|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p13|P13|l13|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p14|P14|l14|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p15|P15|l15|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|big|p16|P16|l16|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|l15|last|Last|x|x.nif|-|-|x\n"
        "MODDEFAULT|Haze_Arsenal.esp|0x1020|p15|-|Default\n"), "p29.txt");
    check(maxExtPositions == 16 && r.guns.size() == 1 && r.guns[0].ext && r.guns[0].ext->positions.size() == 16 && r.rejected == 1 &&
          r.guns[0].ext->positions[15].hasDefault && r.guns[0].ext->looks.size() == 1, "16 positions accepted (13-16 work like the others), the 17th refused");

    // 28. R10 (phase 2): SHOTGUN - a GUN or REPLACE above, once, shotgun ammunition, names and ranges.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Shotgun\n"
        "GUN|HazePack_Test.esp|0x880|0x101b|shotgun|5|semi|8|1|0.3|Example Shotgun\n"
        "SHOTGUN|HazePack_Test.esp|0x880|pump|shell|8|4|3.5|40|80|0.5|0.4\n"
        "SHOTGUN|HazePack_Test.esp|0x880|semi|shell|8|4|3.5|40|80|0.5|0.4\n"          // twice
        "GUN|HazePack_Test.esp|0x881|0x1000|dmr|3|semi|20|1|0.2|Rifle\n"
        "SHOTGUN|HazePack_Test.esp|0x881|semi|magazine|8|4|4|35|80|0.4|0.4\n"         // not shotgun ammunition
        "SHOTGUN|HazePack_Test.esp|0x882|semi|magazine|8|4|4|35|80|0.4|0.4\n"         // no GUN above
        "GUN|HazePack_Test.esp|0x883|0x101b|shotgun|5|automatic|10|1|0|Mag Shotgun\n"
        "SHOTGUN|HazePack_Test.esp|0x883|bolt|magazine|8|4|4|35|80|0.4|0.4\n"         // action name
        "SHOTGUN|HazePack_Test.esp|0x883|auto|tube|8|4|4|35|80|0.4|0.4\n"             // reload name
        "SHOTGUN|HazePack_Test.esp|0x883|auto|magazine|0|4|4|35|80|0.4|0.4\n"         // pellets
        "SHOTGUN|HazePack_Test.esp|0x883|auto|magazine|8|4|4|80|80|0.4|0.4\n"         // end <= start
        "SHOTGUN|HazePack_Test.esp|0x883|auto|magazine|8|4|4|35|80|1.5|0.4\n"         // minimum
        "SHOTGUN|HazePack_Test.esp|0x883|auto|magazine|9|5|4|30|80|0.4|0.4|x\n"       // field count
        "SHOTGUN|HazePack_Test.esp|0x883|semi|magazine|9|5|4|30|80|0.4|0.3\n"), "p30.txt");
    check(r.guns.size() == 3 && r.rejected == 9, "SHOTGUN: twice / ammunition / no GUN / names / ranges / field count refused");
    check(r.guns[0].shotgun && r.guns[0].shotgun->action == hazeShotgun::ActionType::Pump && r.guns[0].shotgun->reload == hazeShotgun::ReloadType::ShellByShell &&
          r.guns[0].shotgun->pellets.value == 8 && r.guns[0].shotgun->spreadVertical.value == 3.5 &&
          std::fabs(r.guns[0].shotgun->falloff.start.value - hazeShotgun::feet(40).value) < 1e-9 && r.guns[0].shotgun->falloff.minimum.value == .5 && r.guns[0].shotgun->xp.value == .4,
          "SHOTGUN values stored (pump, shells, 8 pellets, 4 x 3.5, 40 -> 80 ft, 0.5, xp 0.4)");
    check(!r.guns[1].shotgun && r.guns[2].shotgun && r.guns[2].shotgun->action == hazeShotgun::ActionType::SemiAutomatic &&
          r.guns[2].shotgun->reload == hazeShotgun::ReloadType::DetachableMagazine && hazeShotgun::valid(*r.guns[2].shotgun),
          "SHOTGUN semi + magazine is a valid table (SemiAutomatic accepted)");
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Rep\n"
        "REPLACE|Haze_Arsenal.esp|0x101b|HazePack_Example.esp\n"
        "SHOTGUN|Haze_Arsenal.esp|0x101b|semi|shell|7|3.5|3.5|40|80|0.5|0.4\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "SHOTGUN|Haze_Arsenal.esp|0x1020|semi|magazine|8|4|4|35|80|0.4|0.4\n"), "p31.txt");   // a REPLACE DMR: not shotgun ammunition
    check(r.guns.size() == 2 && r.rejected == 1 && r.guns[0].shotgun && !r.guns[1].shotgun, "SHOTGUN on a REPLACE shotgun accepted, on a REPLACE DMR refused");
    // FEED tube on a shotgun = a lever shotgun (table kept, action not pump); a magazine shotgun drops FEED
    r = parse(std::string_view("PACK|haze-gun-pack/v1|P32\n"
        "REPLACE|Haze_Arsenal.esp|0x101E|HazePack_Example.esp\nBASE|Haze_Arsenal.esp|0x101E|mode|lever\n"
        "FEED|Haze_Arsenal.esp|0x101E|tube|6\nPHASE|Haze_Arsenal.esp|0x101E|afterload|22|always\n"
        "REPLACE|Haze_Arsenal.esp|0x101A|HazePack_Example.esp\nBASE|Haze_Arsenal.esp|0x101A|mode|lever\n"
        "FEED|Haze_Arsenal.esp|0x101A|tube|6\n"
        "REPLACE|Haze_Arsenal.esp|0x1011|HazePack_Example.esp\nFEED|Haze_Arsenal.esp|0x1011|tube|5\n"), "p32.txt");
    check(r.guns.size() == 3 && r.rejected == 1, "lever shotgun lines: only the magazine shotgun's FEED refused");
    check(r.guns[0].leverShotgun && r.guns[0].tubeFeed && r.guns[0].mode == ufg::FireMode::bolt && r.guns[0].lever && r.guns[0].shotgun &&
          r.guns[0].shotgun->action == hazeShotgun::ActionType::SemiAutomatic && !hazeShotgun::pumpAction(&*r.guns[0].shotgun) &&
          r.guns[0].shotgun->reload == hazeShotgun::ReloadType::ShellByShell && r.guns[0].shotgun->pellets.value == 10 &&
          r.guns[0].shotgun->falloff.minimum.value == .5 && r.guns[0].afterLoadPhase == 22 && r.guns[0].afterLoadAlways,
          "M1887 lever shotgun: winchester table without the pump, lever tube, afterload always");
    check(!r.guns[1].leverShotgun && !r.guns[1].tubeFeed && !r.guns[2].leverShotgun && r.guns[2].tubeFeed && !r.guns[2].shotgun,
          "AA12 FEED dropped; a tube rifle stays a rifle");
    // DRAWCYCLE
    {
        const auto rd = parse(std::string_view("PACK|haze-gun-pack/v1|Draw\nREPLACE|Haze_Arsenal.esp|0x1028|HazePack_Example.esp\n"
            "DRAWCYCLE|Haze_Arsenal.esp|0x1028|1p\nDRAWCYCLE|Haze_Arsenal.esp|0x1028|both\n"
            "REPLACE|Haze_Arsenal.esp|0x101D|HazePack_Example.esp\nDRAWCYCLE|Haze_Arsenal.esp|0x101D|side\nDRAWCYCLE|Haze_Arsenal.esp|0x101D|both\n"), "draw.txt");
        check(rd.guns.size() == 2 && rd.rejected == 2 && rd.guns[0].drawCycle == 1 && rd.guns[1].drawCycle == 3, "DRAWCYCLE views once (1p / both), refusals");
    }
    {   // MODTIERVALUE - G18C at T3 (Glock 19 T3 14 / 1.8 / 0.75 / 2.3 -> 17 / 0.8 / 3.3 / 4.5)
        const auto rt = parse(std::string_view("PACK|haze-gun-pack/v1|Tier\nMODSLOT|glock|type|Type|receiver|Haze_Arsenal.esp|0x354D|\n"
            "MODKIND|glock|type|auto|recoil|pct|5\n"
            "REPLACE|Haze_Arsenal.esp|0x1009|HazePack_Example.esp\nMODSTYLE|Haze_Arsenal.esp|0x1009|fo4|glock\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|G18C|auto|g.nif|receiver|G18C|\n"
            "MODVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|damage|pct|7.1429\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|damage|pct|21.4286\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|recoil|pct|-55.5556\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|spread|pct|340\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|max_spread|pct|95.6522\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|2|damage|pct|7.1429\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|damage|pct|1\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|4|damage|pct|1\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|damage|add|1\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|class|pct|10\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|Nope|3|damage|pct|1\n"
            "MODTIERVALUE|Haze_Arsenal.esp|0x1009|type|GlockType_G18C|3|damage|pct\n"), "tier.txt");   // fields
        const auto& e = rt.guns.size() == 1 ? rt.guns[0].ext : std::optional<ModExt>{};
        check(e && e->looks.size() == 1 && e->looks[0].tierEffects.size() == 5 && e->looks[0].tierEffects[0].tier == 3 &&
              e->looks[0].tierEffects[4].tier == 2 && rt.rejected == 6, "MODTIERVALUE: look above, tier 1-3, pct field, pct, once per tier + field");
        auto value = [](const std::vector<hazeMods::Effect>& v, hazeMods::Field f) { float s = 0; for (const auto& x : v) if (x.field == f && x.op == hazeMods::Op::pct) s += x.value; return s; };
        if (e) {
            const EffectLook x{0, 0, true, false};
            const auto t2 = lookEffects(*e, x, 2), t3 = lookEffects(*e, x, 3), t1 = lookEffects(*e, x, 1), t0 = lookEffects(*e, x);
            check(value(t2, hazeMods::Field::damage) == 7.1429f && value(t2, hazeMods::Field::recoil) == 5.f && value(t2, hazeMods::Field::spread) == 0.f,
                  "MODTIERVALUE at the base tier: the base-tier line replaces MODVALUE, MODKIND kept");
            check(value(t3, hazeMods::Field::damage) == 21.4286f && value(t3, hazeMods::Field::recoil) == -55.5556f &&
                  value(t3, hazeMods::Field::spread) == 340.f && value(t3, hazeMods::Field::maxSpread) == 95.6522f,
                  "MODTIERVALUE at T3: MODVALUE and MODKIND replaced, missing fields added");
            check(value(t1, hazeMods::Field::damage) == 7.1429f && value(t0, hazeMods::Field::damage) == 7.1429f && value(t0, hazeMods::Field::recoil) == 5.f,
                  "MODTIERVALUE: another / unknown tier = MODVALUE / MODKIND");
            check(14.f * (1.f + value(t3, hazeMods::Field::damage) / 100.f) > 16.999f && 14.f * (1.f + value(t3, hazeMods::Field::damage) / 100.f) < 17.001f &&
                  1.8f * (1.f + value(t3, hazeMods::Field::recoil) / 100.f) > .7999f && 1.8f * (1.f + value(t3, hazeMods::Field::recoil) / 100.f) < .8001f &&
                  .75f * (1.f + value(t3, hazeMods::Field::spread) / 100.f) > 3.2999f && .75f * (1.f + value(t3, hazeMods::Field::spread) / 100.f) < 3.3001f &&
                  2.3f * (1.f + value(t3, hazeMods::Field::maxSpread) / 100.f) > 4.4999f && 2.3f * (1.f + value(t3, hazeMods::Field::maxSpread) / 100.f) < 4.5001f,
                  "MODTIERVALUE: Glock 19 T3 x G18C = 17 / 0.8 / 3.3 / 4.5");
        }
    }
    {   // SHOTMOTION
        const auto rs = parse(std::string_view("PACK|haze-gun-pack/v1|Motion\nREPLACE|Haze_Arsenal.esp|0x1028|HazePack_Example.esp\n"
            "SHOTMOTION|Haze_Arsenal.esp|0x1028|1\nSHOTMOTION|Haze_Arsenal.esp|0x1028|1\n"
            "REPLACE|Haze_Arsenal.esp|0x101D|HazePack_Example.esp\nSHOTMOTION|Haze_Arsenal.esp|0x101D|0\nSHOTMOTION|Haze_Arsenal.esp|0x1030|1\n"), "motion.txt");
        check(rs.guns.size() == 2 && rs.rejected == 3 && rs.guns[0].shotMotion && !rs.guns[1].shotMotion, "SHOTMOTION once, value 1, gun above");
    }
    {   // SPINUP
        const auto rs = parse(std::string_view("PACK|haze-gun-pack/v1|Spin\nREPLACE|Haze_Arsenal.esp|0x1030|HazePack_Example.esp\n"
            "SPINUP|Haze_Arsenal.esp|0x1030|1.0|2.0|HazePack_Example.esp|0x9A0\n"
            "SPINUP|Haze_Arsenal.esp|0x1030|1.0|2.0\n"                                    // twice
            "GUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|Spin Test\n"
            "SPINUP|HazePack_Test.esp|0x800|0|1\n"                                        // up below 0.05
            "SPINUP|HazePack_Test.esp|0x800|1|11\n"                                       // down above 10
            "SPINUP|HazePack_Test.esp|0x800|0.5|0.5|Other.esp|0x900\n"                    // a foreign glob
            "SPINUP|HazePack_Test.esp|0x801|0.5|0.5\n"                                    // no gun
            "SPINUP|HazePack_Test.esp|0x800|0.5|0\n"), "spin.txt");
        check(rs.guns.size() == 2 && rs.rejected == 5 && rs.guns[0].spinup && rs.guns[0].spinup->up == 1.f && rs.guns[0].spinup->down == 2.f &&
              rs.guns[0].spinup->globLocal == 0x9A0 && rs.guns[1].spinup && rs.guns[1].spinup->up == .5f && rs.guns[1].spinup->down == 0.f &&
              !rs.guns[1].spinup->globLocal, "SPINUP: REPLACE with its own glob, a pack gun, refusals");
        using hazeSpin::Phase; hazeSpin::Spin s;
        check(!s.tick(false, 1, 2, .1f) && s.phase == Phase::idle, "spin: idle stays idle");
        check(s.tick(true, 1, 2, .1f) && s.phase == Phase::up && !s.ready(), "spin: a press spins up");
        for (int i = 0; i < 9; ++i) s.tick(true, 1, 2, .1f);
        check(s.phase == Phase::up && !s.ready(), "spin: 0.9 s of 1.0 - not yet");
        check(s.tick(true, 1, 2, .11f) && s.ready(), "spin: spun at 1.0 s");
        check(s.tick(false, 1, 2, .1f) && s.phase == Phase::down && s.t == 0.f, "spin: release spins down");
        s.tick(false, 1, 2, 1.f);   // half way down (1 of 2 s)
        check(s.tick(true, 1, 2, .1f) && s.phase == Phase::up && std::fabs(s.t - .5f) < 1e-5f, "spin: re-press half way down = 0.5 s left");
        s.tick(true, 1, 2, .2f);   // 0.7 of the spin-up
        check(s.tick(false, 1, 2, .1f) && s.phase == Phase::down && std::fabs(s.t - .6f) < 1e-5f, "spin: release during spin-up spins down only the spin reached");
        s.tick(false, 1, 2, 1.5f);
        check(s.phase == Phase::idle, "spin: spun down");
        s.tick(true, 1, 2, .1f); check(s.tick(true, 0, 2, .1f) && s.phase == Phase::idle, "spin: up 0 (spinup set 0) = no spin-up, idle");
        s.tick(true, 1, 0, .1f); check(s.tick(false, 1, 0, .1f) && s.phase == Phase::idle, "spin: no spin-down time = idle at once");
        check(hazeSpin::Spin::length(Phase::up, 1, 2) == 1.f && hazeSpin::Spin::length(Phase::down, 1, 2) == 2.f && hazeSpin::Spin::length(Phase::spun, 1, 2) == 0.f, "spin: phase lengths");
    }
    {   // (Uzi): foldLookAt - the installed look, else MODDEFAULT unless the position is blocked
        ModExt e; e.positions.resize(2); e.looks.resize(3);
        e.positions[0].hasDefault = true; e.positions[0].defaultLook = 0; e.looks[2].blocks = {0};
        std::array<std::int16_t, 2> l{-1, -1};
        check(foldLookAt(e, l, 0) == 0 && foldLookAt(e, l, 1) == -1, "foldLookAt: the MODDEFAULT look of an empty position");
        l[0] = 1; check(foldLookAt(e, l, 0) == 1, "foldLookAt: the installed look first");
        l[0] = -1; l[1] = 2; check(foldLookAt(e, l, 0) == -1, "foldLookAt: a blocked position has no default");
    }
    {   // foldStateEffects - a MODDEFAULT fold look counts with no installed look (unmodified gun)
        ModExt e; e.positions.resize(1); e.looks.resize(1); e.positions[0].hasDefault = true; e.positions[0].defaultLook = 0;
        Fold f; f.kind = 0;
        f.effects.push_back({false, true, hazeMods::Effect{hazeMods::Field::recoil, hazeMods::Op::pct, -10.f}});
        f.effects.push_back({true, false, hazeMods::Effect{hazeMods::Field::moveSpeed, hazeMods::Op::pct, 2.f}});
        e.looks[0].fold = f;
        std::array<std::int16_t, 1> none{-1};
        check(foldStateEffects(e, none, 0u, false).empty(), "foldStateEffects: open, not braced - nothing");
        auto x = foldStateEffects(e, none, 0u, true);
        check(x.size() == 1 && x[0].field == hazeMods::Field::recoil && x[0].value == -10.f, "foldStateEffects: open + braced on the MODDEFAULT look");
        x = foldStateEffects(e, none, 1u, true);
        check(x.size() == 1 && x[0].field == hazeMods::Field::moveSpeed, "foldStateEffects: folded - only the folded effects");
        e.looks[0].fold->kind = 1; x = foldStateEffects(e, none, 1u, true);
        check(x.size() == 1 && x[0].field == hazeMods::Field::recoil, "foldStateEffects: a stock reads its own bit (bipod bit set, stock open)");
        e.looks[0].fold->kind = 0;   // not_crouch_still - open and not braced only
        FoldEffect n{false, false, hazeMods::Effect{hazeMods::Field::adsStamina, hazeMods::Op::pct, 4.f}}; n.notCrouchStill = true;
        e.looks[0].fold->effects.push_back(n);
        x = foldStateEffects(e, none, 0u, false);
        check(x.size() == 1 && x[0].field == hazeMods::Field::adsStamina && x[0].value == 4.f, "foldStateEffects: not_crouch_still while not braced");
        x = foldStateEffects(e, none, 0u, true);
        check(x.size() == 1 && x[0].field == hazeMods::Field::recoil, "foldStateEffects: braced - crouch_still only, not_crouch_still off");
        x = foldStateEffects(e, none, 1u, false);
        check(x.size() == 1 && x[0].field == hazeMods::Field::moveSpeed, "foldStateEffects: folded - not_crouch_still of the open state off");
    }
    {   // (Bullpup): MODTIMEPAIR - two positions together win over the single look's MODTIME; - = the default
        const auto rt = parse(std::string_view("PACK|haze-gun-pack/v1|Pair\nMODSLOT|bullpup|receiver|Receiver|rec|Haze_Arsenal.esp|0x354D|\n"
            "MODSLOT|bullpup|magpos|Magazine|mag|Haze_Arsenal.esp|0x3547|\nREPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\n"
            "MODSTYLE|Haze_Arsenal.esp|0x102E|fo4|bullpup\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|rec|Std|Standard|receiver|r.nif|-|-|\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|rec|Felin|FELIN|receiver|f.nif|-|-|\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|mag|Large|Large|magazine|l.nif|receiver|-|\n"
            "MODDEFAULT|Haze_Arsenal.esp|0x102E|receiver|Std|Standard\n"
            "MODTIME|Haze_Arsenal.esp|0x102E|mag|Large|reloadFirst|4.167|0.3|1.2\n"
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|magpos|Large|reloadFirst|4.333|0.3|1.5\n"
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|magpos|-|reloadFirst|3.867|0.3|1.1\n"
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Std|magpos|-|reloadThird|4.167|0.3|1.2\n"
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|magpos|Large|reloadFirst|9|0.3|1\n"   // once per pair and clip
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|receiver|-|reloadFirst|4|0.3|1\n"     // A = B
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|magpos|Large|reload|4|0.3|1\n"        // clip name
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|Felin|magpos|Large|reloadFirst|4|5|1\n"     // sound > length
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|stock|Felin|magpos|Large|tactical|4|0.3|1\n"   // unknown position: dropped
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|magpos|-|receiver|Felin|reloadFirst|6|0.3|1\n"   // line 2 in the other order
            "MODTIMEPAIR|Haze_Arsenal.esp|0x102E|receiver|-|magpos|-|reloadThird|5|0.3|1\n"), "pair.txt");   // line 3 with - for the MODDEFAULT look
        const auto& e = rt.guns.size() == 1 ? rt.guns[0].ext : std::optional<ModExt>{};
        check(e && e->timePairs.size() == 3 && rt.rejected == 7, "MODTIMEPAIR: parsed, 4 refusals + the unknown position + 2 resolved duplicates dropped (counted)");
        const int rec = positionOf(*e, "receiver"), mag = positionOf(*e, "magpos");
        auto at = [&](int r, int m, std::size_t k) { std::array<std::int16_t, 2> l{-1, -1}; l[static_cast<std::size_t>(rec)] = static_cast<std::int16_t>(r); l[static_cast<std::size_t>(mag)] = static_cast<std::int16_t>(m);
            const auto* t = lookTime(*e, l, k); return t ? (*t)[0] : 0.0; };
        check(at(1, 2, 0) == 4.333 && at(1, -1, 0) == 3.867, "MODTIMEPAIR: FELIN + large / FELIN + default (30 rounds)");
        check(at(-1, 2, 0) == 4.167 && at(0, 2, 0) == 4.167, "MODTIMEPAIR: no pair - the large magazine's MODTIME (default receiver either way)");
        check(at(-1, -1, 0) == 0.0 && at(1, -1, 6) == 0.0, "MODTIMEPAIR: nothing - the gun's own time; another clip is not taken");
        check(at(0, -1, 6) == 4.167 && at(-1, -1, 6) == 4.167, "MODTIMEPAIR: the MODDEFAULT look and nothing installed are the same default");
    }
    {   // foreign globals / kits, the EFFECT shape for pack effects, short MODTIME, long lines
        const std::string longLine = "MODLOOK|HazePack_Test.esp|0x800|mag|Long|" + std::string(9000, 'x') + "|magazine|l.nif|-|-|\n";
        const std::string text = std::string("PACK|haze-gun-pack/v1|Hard\nMODSLOT|hard|magpos|Magazine|mag|HazePack_Test.esp|0x810|\n"
            "MODSLOT|hard|muzzle|Muzzle|muzzle|Other.esp|0x811|\n"
            "GUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|Hard\nMODSTYLE|HazePack_Test.esp|0x800|fo4|hard\n"
            "MODLOOK|HazePack_Test.esp|0x800|mag|Std|Std|magazine|s.nif|-|-|\n"
            "MODGLOBAL|HazePack_Test.esp|0x800|magpos|HazePack_Test.esp|0x950\n"
            "MODGLOBAL|HazePack_Test.esp|0x800|muzzle|Haze_Arsenal.esp|0x802\n"
            "MODVALUE|HazePack_Test.esp|0x800|mag|Std|recoil|pct|-5\n"
            "MODVALUE|HazePack_Test.esp|0x800|mag|Std|damage|set|30\n"
            "MODVALUE|HazePack_Test.esp|0x800|mag|Std|recoil|flag|1\n"
            "MODTIME|HazePack_Test.esp|0x800\n") + longLine;
        auto rh = parse(std::string_view(text), "hard.txt");
        { std::vector<std::string> er; rh.rejected += settleKits(rh.guns, er); }   // Other.esp is no plugin of the pack
        const auto& e = rh.guns.size() == 1 ? rh.guns[0].ext : std::optional<ModExt>{};
        check(e && e->globals.size() == 1 && e->globals[0].plugin == "HazePack_Test.esp", "Fable M7: a MODGLOBAL of another plugin is refused");
        check(e && e->positions.size() == 2 && e->positions[0].kitLocal == 0x810 && e->positions[1].kitLocal == 0 && e->positions[1].kitPlugin.empty(),
              "Fable M7: a foreign MODSLOT kit is dropped for the gun (own plugin kit kept)");
        check(e && e->looks.size() == 1 && e->looks[0].effects.size() == 1, "Fable L9: a pack set on damage / flag on recoil is refused like EFFECT");
        check(rh.rejected == 6, "Fable M7 / L9 / M2 / L10 refusals: global, set, flag, short MODTIME, long line, dropped kit");
    }
    {   // a kit of the same pack's other ESP (a GUN plugin or REPLACE resource in another file)
        auto a = parse(std::string_view("PACK|haze-gun-pack/v1|Duo\n"
            "GUN|Duo_A.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|A\n"), "a.txt");
        auto b = parse(std::string_view("PACK|haze-gun-pack/v1|Duo\n"
            "MODSLOT|duo|rail|Rail|rail|Duo_A.esp|0x814|\nMODSLOT|duo|mag|Magazine|mag|Duo_B.esp|0x900|\n"
            "MODSLOT|duo|muzzle|Muzzle|muzzle|Stranger.esp|0x901|\n"
            "REPLACE|Haze_Arsenal.esp|0x1009|Duo_B.esp\nMODSTYLE|Haze_Arsenal.esp|0x1009|fo4|duo\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|rail|Std|Std|magazine|s.nif|-|-|\n"), "b.txt", a.guns);
        auto c = parse(std::string_view("PACK|haze-gun-pack/v1|Other\nMODSLOT|o|rail|Rail|rail|Duo_A.esp|0x814|\n"
            "GUN|Other_C.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|C\nMODSTYLE|Other_C.esp|0x800|fo4|o\n"
            "MODLOOK|Other_C.esp|0x800|rail|Std|Std|magazine|s.nif|-|-|\n"), "c.txt");
        std::vector<Gun> all; for (auto* r : {&a, &b, &c}) for (auto& g : r->guns) all.push_back(g);
        const bool pending = all.size() == 3 && all[1].ext && all[1].ext->positions.size() == 3 && all[1].ext->positions[0].kitPending &&
            !all[1].ext->positions[1].kitPending && b.rejected == 0;
        std::vector<std::string> er; const auto dropped = settleKits(all, er);
        const auto& p = all.size() == 3 && all[1].ext ? all[1].ext->positions : std::vector<ExtPosition>{};
        const auto& q = all.size() == 3 && all[2].ext ? all[2].ext->positions : std::vector<ExtPosition>{};
        check(pending && p.size() == 3 && p[0].kitPlugin == "Duo_A.esp" && p[0].kitLocal == 0x814 && p[1].kitLocal == 0x900 &&
              p[2].kitLocal == 0 && p[2].kitPlugin.empty() && q.size() == 1 && q[0].kitLocal == 0 && dropped == 2 && er.size() == 2 &&
              !p[0].kitPending, "Z110: a kit of the same pack's other plugin kept; a stranger's or another pack's dropped");
    }
    {   // MODPARTCLIP - per look and view, lower case, first position in group order wins
        auto r = parse(std::string_view("PACK|haze-gun-pack/v1|N\n"
            "MODSLOT|n|grip|Grip|grip|N.esp|0x810|\nMODSLOT|n|kit|Kit|kit|N.esp|0x810|\n"
            "REPLACE|Haze_Arsenal.esp|0x1009|N.esp\nMODSTYLE|Haze_Arsenal.esp|0x1009|fo4|n\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|grip|G|G|grip|g.nif|-|-|\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|kit|Roni|Roni|kit|r.nif|-|-|\n"
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|1p|FP_Body_Hip|rk_fp_body_hip\n"
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|3p|tp_body_hip|rk_tp_body_hip\n"
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|grip|G|1p|fp_body_hip|g_fp_body_hip\n"
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|1p|fp_body_hip|again\n"     // same clip twice in a view
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|2p|a|b\n"                     // bad view
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|1p|same|same\n"               // no change
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Nope|1p|a|b\n"                     // unknown look
            "MODPARTCLIP|Haze_Arsenal.esp|0x1009|kit|Roni|1p|a\n"), "n.txt");           // short line
        const auto& e = r.guns.size() == 1 ? r.guns[0].ext : std::optional<ModExt>{};
        check(e && e->looks.size() == 2 && e->looks[1].partClips.size() == 2 && e->looks[0].partClips.size() == 1 && r.rejected == 5,
              "Z168: MODPARTCLIP parsed per look and view; repeated clip, bad view, same id, unknown look, short line refused");
        if (e) {
            std::array<int, 2> looks{-1, 1};
            check(lookPartClip(*e, looks, true, "fp_body_hip") == "rk_fp_body_hip" && lookPartClip(*e, looks, false, "tp_body_hip") == "rk_tp_body_hip" &&
                  lookPartClip(*e, looks, false, "fp_body_hip").empty() && lookPartClip(*e, looks, true, "fp_fire_ready").empty(),
                  "Z168: the installed kit swaps its clips in its view only (ids lower case)");
            looks = {0, 1};
            check(lookPartClip(*e, looks, true, "fp_body_hip") == "g_fp_body_hip", "Z168: two looks swap one clip - the first position wins");
            looks = {-1, -1};
            check(lookPartClip(*e, looks, true, "fp_body_hip").empty(), "Z168: no installed look - the original clip");
        }
    }
    {   // MODGUNNAME, the flashlight start at the lens
        auto r = parse(std::string_view("PACK|haze-gun-pack/v1|N\n"
            "MODSLOT|n|barrel|Barrel|barrel|N.esp|0x810|\nMODSLOT|n|type|Type|type|N.esp|0x810|\nMODSLOT|n|rail|Rail|rail|N.esp|0x810|\n"
            "REPLACE|Haze_Arsenal.esp|0x1009|N.esp\nMODSTYLE|Haze_Arsenal.esp|0x1009|fo4|n\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|barrel|Long|Long|barrel|b.nif|-|-|\n"
            "MODANCHOR|Haze_Arsenal.esp|0x1009|barrel|Long|shift|0|4|0\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|type|G18C|G18C|receiver|t.nif|-|-|\n"
            "MODGUNNAME|Haze_Arsenal.esp|0x1009|type|G18C|Glock 18C\n"
            "MODGUNNAME|Haze_Arsenal.esp|0x1009|type|G18C|Again\n"
            "MODGUNNAME|Haze_Arsenal.esp|0x1009|type|Nope|X\n"
            "MODLOOK|Haze_Arsenal.esp|0x1009|rail|Fl|Fl|flashlight|f.nif|barrel|-|\n"
            "MODANCHOR|Haze_Arsenal.esp|0x1009|rail|Fl|flashlight|1,10,2|0,1,0|N.esp|0xFF0\n"), "n.txt");
        const auto& e = r.guns.size() == 1 ? r.guns[0].ext : std::optional<ModExt>{};
        check(e && e->looks.size() == 3 && e->looks[1].gunName == "Glock 18C" && r.rejected == 2, "Z111: MODGUNNAME parsed, once per look, unknown look refused");
        if (e) {
            std::array<int, 3> looks{-1, 1, -1};
            check(lookGunName(*e, looks) == "Glock 18C" && hazeMods::displayName(withGunName("Haze* Glock 19 (T1)", lookGunName(*e, looks)), 2, 1, 2) == "Haze* Glock 18C (T2) [Mod 2]",
                  "Z111: the installed look names the gun (prefix, tier, [Mod N] kept)");
            looks = {-1, -1, -1};
            check(lookGunName(*e, looks).empty() && withGunName("Haze* Glock 19 (T1)", "") == "Haze* Glock 19 (T1)" && withGunName("Glock", "G18") == "G18" &&
                  withGunName("Haze M4 (T10) x", "Y") == "Haze Y (T10) x", "Z111: no named look - the WEAP name; prefix / tail edge cases");
            looks = {0, -1, 2};
            const auto a = flashStart(*e, looks, e->looks[2], 1.f, false, 0), b = flashStart(*e, looks, e->looks[2], 1.f, true, 3.4f);
            looks = {-1, -1, 2}; const auto c = flashStart(*e, looks, e->looks[2], 1.f, false, 0);
            auto near = [](float x, float y) { return std::fabs(x - y) < 1e-4f; };
            check(near(a[0], 1) && near(a[1], 10 + 4 + flashFront) && near(a[2], 2) && near(b[1], 14 - 3.4f) && near(c[1], 10 + flashFront),
                  "Z111: the light at the lens + the followed barrel shift; the tube puts it depth behind, else 0.5 in front");
        }
    }
    {   // CUESTOP / CUELOOP
        auto r = parse(std::string_view("PACK|haze-gun-pack/v1|C\n"
            "GUN|C.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|C\n"
            "CUE|C.esp|0x800|3p|SpinUp|0|C.esp|0x900\n"
            "CUESTOP|C.esp|0x800|3p|spindown|0.033|C.esp|0x900\n"
            "CUELOOP|C.esp|0x800|3p|SpinLoop|C.esp|0x901\n"
            "CUELOOP|C.esp|0x800|1p|spinloop|C.esp|0x901\n"
            "CUELOOP|C.esp|0x800|3p|spinloop|C.esp|0x902\n"
            "CUELOOP|C.esp|0x800|3p|x|0|C.esp|0x902\n"
            "CUESTOP|C.esp|0x800|3p|x|C.esp|0x902\n"), "c.txt");
        const auto& q = r.guns.size() == 1 ? r.guns[0].cues : std::vector<Cue>{};
        check(q.size() == 4 && r.rejected == 3 && q[0].kind == cuePlay && q[1].kind == cueStop && q[1].time == .033f && q[1].clip == "spindown" &&
              q[2].kind == cueLoop && q[2].clip == "spinloop" && q[2].sound.local == 0x901 && !q[2].first && q[3].first,
              "Z113: CUESTOP / CUELOOP parsed (clip lower case, one loop per clip and view, field counts)");
    }
    {   // MAGTHROW
        auto r = parse(std::string_view("PACK|haze-gun-pack/v1|T\n"
            "GUN|T.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|T\n"
            "MAGTHROW|T.esp|0x800|WeaponExtra3\n"
            "MAGDROP|T.esp|0x800|WeaponExtra3|0|0|0|0|0|1|1|0|0|6|4|2\nMAGDROP|T.esp|0x800|WeaponMagazine|0|0|0|0|0|1|1|0|0|6|4|2\n"
            "MAGTHROW|T.esp|0x800|WeaponExtra3\nMAGTHROW|T.esp|0x800|WeaponExtra3\nMAGTHROW|T.esp|0x800|Nope\nMAGTHROW|T.esp|0x800\n"), "t.txt");
        const auto& d = r.guns.size() == 1 ? r.guns[0].magDrops : std::vector<MagDrop>{};
        check(d.size() == 2 && d[0].thrown && !d[1].thrown && r.rejected == 4, "Z114: MAGTHROW after its MAGDROP, once per node; unknown node / field count refused");
    }
    {   // fold|sight, sightLooks
        auto r = parse(std::string_view("PACK|haze-gun-pack/v1|S\n"
            "MODSLOT|s|front|Front|front|S.esp|0x810|\nMODSLOT|s|optic|Optic|optic|S.esp|0x811|\n"
            "GUN|S.esp|0x800|0x1000|assault|0|automatic|30|0.15|0.2|S\nMODSTYLE|S.esp|0x800|fo4|s\n"
            "MODLOOK|S.esp|0x800|front|Mbus|MBUS|sight|m.nif|-|-|\n"
            "MODANCHOR|S.esp|0x800|front|Mbus|fold|sight|MbusFolded|MbusUp\n"
            "MODANCHOR|S.esp|0x800|front|Mbus|sightline|0,0,5|0,10,5\n"
            "MODSTATEVALUE|S.esp|0x800|front|Mbus|folded|always|recoil|pct|-1\n"
            "MODLOOK|S.esp|0x800|optic|Dot|Dot|sight|d.nif|-|-|\n"
            "MODANCHOR|S.esp|0x800|optic|Dot|sightline|0,0,8|0,10,8\n"
            "MODANCHOR|S.esp|0x800|optic|Dot|fold|scope|-|-\n"), "s.txt");
        const auto& e = r.guns.size() == 1 ? r.guns[0].ext : std::optional<ModExt>{};
        check(e && e->looks.size() == 2 && e->looks[0].fold && e->looks[0].fold->kind == foldSight && e->looks[0].fold->openHides[0] == "MbusFolded" &&
              e->looks[0].fold->effects.size() == 1 && !e->looks[1].fold && r.rejected == 1, "Z115: fold|sight parsed with MODSTATEVALUE; an unknown kind refused");
        if (e) {
            std::array<int, 2> looks{0, -1};
            check(sightLooks(&*e, looks, 0)[0] == 0 && sightLooks(&*e, looks, 3)[0] == 0 && sightLooks(&*e, looks, 4)[0] == -1, "Z115: only folded sights (bit 4) are masked");
            const auto open = sightChoice(r.guns[0], sightLooks(&*e, looks, 0)), shut = sightChoice(r.guns[0], sightLooks(&*e, looks, 4));
            check(open.look == "front/Mbus" && shut.look.empty(), "Z115: a folded sight gives no sight choice (the gun's own line / barrel aims)");
            looks = {0, 1}; const auto both = sightChoice(r.guns[0], sightLooks(&*e, looks, 4));
            check(both.look == "optic/Dot" && foldStateEffects(*e, looks, 4, false).size() == 1 && foldStateEffects(*e, looks, 0, false).empty(),
                  "Z115: folded sights - the mounted optic aims; the folded state effect applies");
        }
    }
    // MODANCHOR fold + MODSTATEVALUE
    {
        const auto rf = parse(std::string_view("PACK|haze-gun-pack/v1|Fold\nMODSLOT|m249|stockpos|Stock|stock|Haze_Arsenal.esp|0x354D|\n"
            "MODSLOT|m249|bipodpos|Bipod|bipod|Haze_Arsenal.esp|0x3547|\nREPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\n"
            "MODSTYLE|Haze_Arsenal.esp|0x102E|fo4|m249\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|stock|Fold|Folding|stock|s.nif|receiver|Folding stock|\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|bipod|Bi|Bipod|bipod|b.nif|receiver|Bipod|\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|stock|Fixed|Fixed|stock|f.nif|receiver|Fixed stock|\n"
            "MODANCHOR|Haze_Arsenal.esp|0x102E|stock|Fold|fold|stock|StockFolded|StockOpen\n"
            "MODANCHOR|Haze_Arsenal.esp|0x102E|bipod|Bi|fold|bipod|LegsUp|LegsDown,Feet\n"
            "MODANCHOR|Haze_Arsenal.esp|0x102E|stock|Fold|fold|stock|-|-\n"                  // once per look
            "MODANCHOR|Haze_Arsenal.esp|0x102E|stock|Fixed|fold|sling|-|-\n"                // kind
            "MODANCHOR|Haze_Arsenal.esp|0x102E|bipod|Bi|fold|bipod|A,,B|-\n"                 // empty name
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|stock|Fold|folded|always|move_speed|pct|2\n"
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|stock|Fold|folded|always|ads_max_spread|pct|10\n"
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|bipod|Bi|open|crouch_still|recoil|pct|-30\n"
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|bipod|Bi|open|not_crouch_still|ads_stamina|pct|4\n"
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|stock|Fixed|folded|always|recoil|pct|1\n"   // no fold on that look
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|bipod|Bi|half|always|recoil|pct|1\n"       // state
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|bipod|Bi|open|prone|recoil|pct|1\n"        // condition
            "MODSTATEVALUE|Haze_Arsenal.esp|0x102E|bipod|Bi|open|always|nope|pct|1\n"), "fold.txt");   // field
        const auto& e = rf.guns.size() == 1 ? rf.guns[0].ext : std::optional<ModExt>{};
        check(e && e->looks.size() == 3 && e->looks[0].fold && e->looks[0].fold->kind == 1 && e->looks[0].fold->openHides.size() == 1 &&
              e->looks[0].fold->foldedHides[0] == "StockOpen" && e->looks[1].fold && e->looks[1].fold->kind == 0 &&
              e->looks[1].fold->foldedHides.size() == 2 && !e->looks[2].fold, "MODANCHOR fold: kind, hides per state, once per look");
        check(e && e->looks[0].fold->effects.size() == 2 && e->looks[0].fold->effects[0].folded && !e->looks[0].fold->effects[0].crouchStill &&
              e->looks[1].fold->effects.size() == 2 && !e->looks[1].fold->effects[0].folded && e->looks[1].fold->effects[0].crouchStill &&
              !e->looks[1].fold->effects[0].notCrouchStill && e->looks[1].fold->effects[0].effect.value == -30.f &&
              e->looks[1].fold->effects[1].notCrouchStill && !e->looks[1].fold->effects[1].crouchStill &&
              e->looks[1].fold->effects[1].effect.field == hazeMods::Field::adsStamina && e->looks[1].fold->effects[1].effect.value == 4.f,
              "MODSTATEVALUE: state, condition (crouch_still, not_crouch_still), effect");
        check(rf.rejected == 7, "MODANCHOR fold / MODSTATEVALUE refusals");
    }
    {   // MODSTATEDEFAULT - a look that starts folded
        const std::string head = "PACK|haze-gun-pack/v1|Def\nMODSLOT|g3|hand|Handguard|handguard|Haze_Arsenal.esp|0x354D|\nMODSLOT|g3|stock|Stock|stock|Haze_Arsenal.esp|0x3547|\n"
            "REPLACE|Haze_Arsenal.esp|0x1022|HazePack_Example.esp\nMODSTYLE|Haze_Arsenal.esp|0x1022|fo4|g3\n"
            "MODLOOK|Haze_Arsenal.esp|0x1022|handguard|Bi|Bipod|handguard|b.nif|receiver|Bipod|\nMODLOOK|Haze_Arsenal.esp|0x1022|handguard|Other|Other|handguard|o.nif|receiver|Other|\n"
            "MODLOOK|Haze_Arsenal.esp|0x1022|handguard|Same|Same|handguard|s.nif|receiver|Same|\nMODLOOK|Haze_Arsenal.esp|0x1022|handguard|Plain|Plain|handguard|p.nif|receiver|Plain|\n"
            "MODANCHOR|Haze_Arsenal.esp|0x1022|handguard|Bi|fold|bipod|Up|Down\nMODANCHOR|Haze_Arsenal.esp|0x1022|handguard|Other|fold|bipod|Up|Down\nMODANCHOR|Haze_Arsenal.esp|0x1022|handguard|Same|fold|bipod|Up|Down\n"
            "MODSTATEVALUE|Haze_Arsenal.esp|0x1022|handguard|Bi|open|crouch_still|recoil|pct|-5\nMODSTATEVALUE|Haze_Arsenal.esp|0x1022|handguard|Bi|folded|always|move_speed|pct|2\n"
            "MODDEFAULT|Haze_Arsenal.esp|0x1022|hand|Bi|Bipod\n";
        const auto plain = parse(std::string_view(head), "d.txt");
        const auto rd = parse(std::string_view(head + "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Bi|folded\nMODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Same|folded\nMODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Other|open\n"
            "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Bi|open\n"          // once per look
            "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Plain|folded\n"     // no fold on that look
            "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|None|folded\n"      // no such look
            "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Other\n"            // fields
            "MODSTATEDEFAULT|Haze_Arsenal.esp|0x1022|handguard|Other|half\n"), "d.txt");
        check(plain.rejected == 0 && rd.rejected == 5, "MODSTATEDEFAULT: accepted and refused lines");
        const auto& e0 = plain.guns.at(0).ext; const auto& e = rd.guns.at(0).ext;
        std::array<std::int16_t, maxExtPositions> none; none.fill(-1); auto bi = none, other = none, same = none, bare = none; bi[0] = 0; other[0] = 1; same[0] = 2; bare[0] = 3;
        check(e0 && e && defaultFolds(*e0, none) == 0 && defaultFolds(*e0, bi) == 0 && defaultFolds(*e, none) == 1 && defaultFolds(*e, bi) == 1 && defaultFolds(*e, other) == 0 && defaultFolds(*e, bare) == 0,
              "defaultFolds: only looks with the line, on an unmodified gun (MODDEFAULT) too");
        const auto effects = [&](unsigned stored, bool braced) { return foldStateEffects(*e, none, stored ^ defaultFolds(*e, none), braced); };
        check(effects(0, true).size() == 1 && effects(0, true)[0].field == hazeMods::Field::moveSpeed && effects(1, true).size() == 1 && effects(1, true)[0].field == hazeMods::Field::recoil && effects(1, false).empty(),
              "MODSTATEDEFAULT: never used = folded effects, one press = open effects");
        check(foldsAfter(*e, bi, other, 1u) == 0 && foldsAfter(*e, bi, other, 0u) == 0 && foldsAfter(*e, bi, same, 1u) == 1 && foldsAfter(*e, bi, other, 3u) == 2 && foldsAfter(*e, other, none, 1u) == 0 &&
              foldsAfter(*e0, bi, other, 3u) == 3, "foldsAfter: a changed default starts in it, an equal one and other kinds keep their state");
    }
    {   // MODANCHOR flashtube
        const auto rt = parse(std::string_view("PACK|haze-gun-pack/v1|Tube\nMODSLOT|t|rail|Rail|rail|HazePack_Test.esp|0x900|\nGUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|Tube Test\n"
            "MODSTYLE|HazePack_Test.esp|0x800|fo4|t\nMODLOOK|HazePack_Test.esp|0x800|rail|Light|Light|flashlight|f.nif|-|-|x\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Light|flashtube|Haze\\Tube.nif|4\n"                                 // before the flashlight line
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Light|flashlight|0,1,0|0,1,0|HazePack_Example.esp|0xFF0\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Light|flashtube|Haze\\Tube.nif|101\n"                               // depth
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Light|flashtube|Haze\\Tube.nif|6.5\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Light|flashtube|Haze\\Tube.nif|2\n"), "tube.txt");                // once
        const hazePack::ExtLook* L = nullptr; if (!rt.guns.empty() && rt.guns[0].ext) for (const auto& o : rt.guns[0].ext->looks) if (o.id == "Light") L = &o;
        check(rt.rejected == 3 && L && L->flashlight && L->flashlight->tube == "Haze\\Tube.nif" && L->flashlight->tubeDepth == 6.5f, "MODANCHOR flashtube: after the flashlight line, depth 0-100, once");
    }
    {   // MODANCHOR laserbeam
        const auto rl = parse(std::string_view("PACK|haze-gun-pack/v1|Beam\nMODSLOT|t|rail|Rail|rail|HazePack_Test.esp|0x900|\nGUN|HazePack_Test.esp|0x800|0x1000|assault|0|automatic|30|0.1|0|Beam Test\n"
            "MODSTYLE|HazePack_Test.esp|0x800|fo4|t\n"
            "MODLOOK|HazePack_Test.esp|0x800|rail|Laser|Laser|laser|l.nif|-|-|x\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam|0,0,0|0,1,0|760|Dot\n"          // before the laser line
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laser|Beam,Beam2|Dot\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam|0,0.5,0|0,2,0|760|Dot\n"
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam|0,0,0|0,1,0|760|-\n"            // once per shape
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Other|0,0,0|0,1,0|760|-\n"           // not listed
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam2|0,0,0|0,0,0|760|-\n"           // zero axis
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam2|0,0|0,1,0|760|-\n"             // two numbers
            "MODANCHOR|HazePack_Test.esp|0x800|rail|Laser|laserbeam|Beam2|0,0,0|1,0,0|53|-\n"), "beam.txt");
        if (rl.rejected != 5) for (const auto& m : rl.errors) std::printf("beam: %s\n", m.c_str());
        const hazePack::ExtLook* L = nullptr; if (!rl.guns.empty() && rl.guns[0].ext) for (const auto& o : rl.guns[0].ext->looks) if (o.id == "Laser") L = &o;
        check(L && L->laserAims.size() == 2 && L->laserAims[0].shape == "Beam" && L->laserAims[0].axis[1] == 1.f && L->laserAims[0].start[1] == .5f &&
              L->laserAims[0].length == 760.f && L->laserAims[0].dot == "Dot" && L->laserAims[1].shape == "Beam2" && L->laserAims[1].dot.empty() &&
              L->laserAims[1].axis[0] == 1.f, "MODANCHOR laserbeam: after the laser line, listed shapes once, unit axis, dot or -");
    }
    {   // SHOTDROP
        const auto rd = parse(std::string_view("PACK|haze-gun-pack/v1|Drop\nREPLACE|Haze_Arsenal.esp|0x1028|HazePack_Example.esp\n"
            "SHOTDROP|Haze_Arsenal.esp|0x1028|1p|FP_Fire_Last|0.28\nSHOTDROP|Haze_Arsenal.esp|0x1028|3p|tp_fire_last|0.48\n"
            "SHOTDROP|Haze_Arsenal.esp|0x1028|1p|fp_fire_sighted_last|0.28\n"   // a second 1p clip
            "SHOTDROP|Haze_Arsenal.esp|0x1028|1p|fp_fire_last|0.1\n"          // once per clip
            "SHOTDROP|Haze_Arsenal.esp|0x1028|side|x|0.1\n"            // view
            "SHOTDROP|Haze_Arsenal.esp|0x1028|3p|x|31\n"               // time
            "SHOTDROP|Haze_Arsenal.esp|0x1099|3p|x|0.1\n"), "drop.txt");   // no gun
        check(rd.guns.size() == 1 && rd.rejected == 4 && rd.guns[0].shotDrop[1].size() == 2 && rd.guns[0].shotDrop[1][0].clip == "fp_fire_last" && rd.guns[0].shotDrop[1][0].at == .28f &&
              rd.guns[0].shotDrop[1][1].clip == "fp_fire_sighted_last" && rd.guns[0].shotDrop[0].size() == 1 && rd.guns[0].shotDrop[0][0].clip == "tp_fire_last" &&
              rd.guns[0].shotDrop[0][0].at == .48f, "SHOTDROP: per clip (Z109 several per view), lower-case clip id, refusals");
    }
    // (R): MAGDROP and MODANCHOR hide
    {
        const auto rq = parse(std::string_view("PACK|haze-gun-pack/v1|Hide\nMODSLOT|m249|magpos|Magazine|mag|Haze_Arsenal.esp|0x354D|\nREPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\n"
            "MAGDROP|Haze_Arsenal.esp|0x102E|WeaponMagazine|0|1|-2|0|0|1|1|0|0|6|4|2\n"
            "MAGDROP|Haze_Arsenal.esp|0x102E|WeaponMagazine|0|0|0|0|0|1|1|0|0|1|1|1\n"          // once per node
            "MAGDROP|Haze_Arsenal.esp|0x102E|Drum|0|0|0|0|0|1|1|0|0|1|0|1\n"                     // half size 0
            "MAGDROP|Haze_Arsenal.esp|0x102E|Drum|0|0|0|0|0|1|1|0|0|1|1\n"                       // field count
            "MODSTYLE|Haze_Arsenal.esp|0x102E|fo4|m249\n"
            "MODLOOK|Haze_Arsenal.esp|0x102E|mag|Stanag|STANAG|magazine|s.nif|receiver|P-Mag|\n"
            "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|Stanag|hide|WeaponMagazineChild1,WeaponMagazineChild2,BoxCover\n"
            "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|Stanag|hide|X\n"                                // once per look
            "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|Nope|hide|X\n"                                  // no look
            "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|Stanag|hide|A,,B\n"), "hide.txt");             // empty name
        check(rq.guns.size() == 1 && rq.guns[0].magDrops.size() == 1 && rq.guns[0].magDrops[0].node == "WeaponMagazine" &&
              rq.guns[0].magDrops[0].box[2] == -2.f && rq.guns[0].magDrops[0].box[9] == 6.f, "MAGDROP: node and box, once per node, sizes > 0");
        check(rq.guns[0].ext && rq.guns[0].ext->looks.size() == 1 && rq.guns[0].ext->looks[0].hideNodes.size() == 3 &&
              rq.guns[0].ext->looks[0].hideNodes[2] == "BoxCover", "MODANCHOR hide: names once per look");
        check(rq.rejected >= 6, "MAGDROP / MODANCHOR hide refusals");
        {   // 32 names accepted, 33 refused
            auto list = [](int n) { std::string s; for (int i = 1; i <= n; ++i) { if (i > 1) s += ","; s += "N" + std::to_string(i); } return s; };
            const std::string text = "PACK|haze-gun-pack/v1|Hide32\nMODSLOT|m249|magpos|Magazine|mag|Haze_Arsenal.esp|0x354D|\n"
                "REPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\nMODSTYLE|Haze_Arsenal.esp|0x102E|fo4|m249\n"
                "MODLOOK|Haze_Arsenal.esp|0x102E|mag|S30|S30|magazine|s.nif|receiver|P-Mag|\n"
                "MODLOOK|Haze_Arsenal.esp|0x102E|mag|S60|S60|magazine|s.nif|receiver|P-Mag|\n"
                "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|S30|hide|" + list(32) + "\n"
                "MODANCHOR|Haze_Arsenal.esp|0x102E|mag|S60|hide|" + list(33) + "\n";
            const auto r32 = parse(std::string_view(text), "hide32.txt");
            check(r32.guns.size() == 1 && r32.guns[0].ext && r32.guns[0].ext->looks[0].hideNodes.size() == 32 &&
                  r32.guns[0].ext->looks[1].hideNodes.empty() && r32.rejected == 1, "MODANCHOR hide: 32 names, 33 refused");
        }
        ModExt e; e.positions.resize(2); e.looks.resize(2); e.looks[0].hideNodes = {"A", "B"}; e.looks[1].hideNodes = {"C"};
        std::array<std::int16_t, 2> shown{1, -1}; std::vector<std::string> out; lookHides(e, shown, out);
        check(out == std::vector<std::string>{"C"}, "lookHides: the shown looks only");
        shown = {1, 0}; out.clear(); lookHides(e, shown, out); check(out == (std::vector<std::string>{"C", "A", "B"}), "lookHides: in position order");
    }
    // allowingParents - the parent states that allow a child look
    {
        ModExt e; e.positions.resize(2); e.positions[0].list = "rec"; e.positions[1].list = "rail";
        e.looks.resize(4); e.looks[0].list = "rec"; e.looks[1].list = "rec"; e.looks[2].list = "rail"; e.looks[3].list = "rail";
        e.depends.resize(2); e.depends[1].parent = 0;
        ExtAllow a; a.parentLook = -1; a.looks = {2}; e.depends[1].allow.push_back(a);      // nothing on the receiver: only rail look 2
        ExtAllow b; b.parentLook = 0; b.all = true; e.depends[1].allow.push_back(b);         // receiver look 0: every rail look
        ExtAllow c; c.parentLook = 1; e.depends[1].allow.push_back(c);                        // receiver look 1: none
        check(allowingParents(e, 1, 3) == std::vector<int>{0} && allowingParents(e, 1, 2) == (std::vector<int>{-1, 0}) && allowingParents(e, 0, 0) == std::vector<int>{-1},
              "allowingParents: look 3 needs receiver look 0; look 2 the empty receiver or look 0; no rule = always");
        // a display look no parent state allows is display-only; an allowed display look is not
        e.looks.resize(5); e.looks[4].list = "rail";
        e.depends[1].allow[0].looks = {2}; e.depends[1].allow[1].all = false; e.depends[1].allow[1].looks = {2, 3};
        ExtVariant v1; v1.childLook = 2; v1.parentLook = 0; v1.display = 4; e.depends[1].variants.push_back(v1);
        ExtVariant v2; v2.childLook = 3; v2.parentLook = 0; v2.display = 2; e.depends[1].variants.push_back(v2);
        check(displayOnly(e, 1, 4) && !displayOnly(e, 1, 2) && !displayOnly(e, 1, 3) && !displayOnly(e, 0, 0) && !displayOnly(e, 1, -1),
              "displayOnly: a variant display no parent allows; an allowed display look and a non-display look are choices");
    }
    // BELT - parse, refusals, the look rule
    {
        const auto rb = parse(std::string_view("PACK|haze-gun-pack/v1|Belt\nREPLACE|Haze_Arsenal.esp|0x102E|HazePack_Example.esp\n"
            "BELT|Haze_Arsenal.esp|0x102E|mag/Belt100,mag/Belt200|MWBullets001|MWBullets002|MWBullets003\n"
            "BELT|Haze_Arsenal.esp|0x102E|*|A\n"                                  // twice
            "REPLACE|Haze_Arsenal.esp|0x1013|HazePack_Example.esp\n"
            "BELT|Haze_Arsenal.esp|0x1013|mag/Belt100|A|A\n"                       // duplicate node
            "BELT|Haze_Arsenal.esp|0x1013|magBelt100|A\n"                          // look without a list
            "BELT|Haze_Arsenal.esp|0x1013|*\n"                                     // no node
            "BELT|Haze_Arsenal.esp|0x1013|*|A|B\n"), "belt.txt");
        check(rb.guns.size() == 2 && rb.rejected == 4 && rb.guns[0].belt && rb.guns[0].belt->nodes.size() == 3 && rb.guns[0].belt->looks.size() == 2 &&
              rb.guns[0].belt->looks[1].id == "Belt200" && rb.guns[1].belt && rb.guns[1].belt->any && rb.guns[1].belt->nodes.size() == 2, "BELT parse / refusals");
        ModExt e; e.positions.push_back({}); e.positions[0].list = "mag"; e.positions.push_back({}); e.positions[1].list = "barrel";
        e.looks.push_back({}); e.looks[0].list = "mag"; e.looks[0].id = "Belt100"; e.looks.push_back({}); e.looks[1].list = "mag"; e.looks[1].id = "Stanag";
        std::array<std::int16_t, maxExtPositions> idx{}; idx.fill(-1); std::string what;
        check(!beltApplies(*rb.guns[0].belt, &e, &idx, what) && what == "-", "BELT: nothing installed and no <list>/- entry = off");
        idx[0] = 0; check(beltApplies(*rb.guns[0].belt, &e, &idx, what) && what == "mag/Belt100", "BELT: the listed look = on");
        idx[0] = 1; check(!beltApplies(*rb.guns[0].belt, &e, &idx, what), "BELT: another magazine look (STANAG) = off");
        check(beltApplies(*rb.guns[1].belt, &e, &idx, what) && what == "*", "BELT *: always on");
        Belt d; d.looks.push_back({"mag", "-"}); idx[0] = -1;
        check(beltApplies(d, &e, &idx, what) && beltApplies(d, nullptr, static_cast<std::array<std::int16_t, maxExtPositions>*>(nullptr), what), "BELT <list>/-: the default look");
    }
    // R9: the warhead split - own table first, the class default for a converted instance, nothing otherwise.
    {
        const hazeShotgun::ShotgunSpec own{}, classDefault{};
        check(hazeShotgun::warheadOf(&own, true, &classDefault) == &own && hazeShotgun::warheadOf(nullptr, true, &classDefault) == &classDefault &&
              hazeShotgun::warheadOf(nullptr, false, &classDefault) == nullptr && hazeShotgun::shotgunClass == 5 && hazeMods::classNames[5] == "shotgun",
              "warhead: own table, else the class default for a converted instance, else none");
        hazeShotgun::ShotgunSpec m{hazeShotgun::ActionType::SemiAutomatic, hazeShotgun::ReloadType::DetachableMagazine, {8}, {4}, {4},
                                   {hazeShotgun::feet(35), hazeShotgun::feet(80), {0.4}}, {.4}};
        check(hazeShotgun::valid(m) && !hazeShotgun::pumpAction(&m) && !hazeShotgun::automaticAction(&m), "a semi shotgun table: valid, neither pump nor automatic");
    }

    // 29. (S1 laser, S2 flashlight, S4 selector).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Att\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|att\n"
        "MODSLOT|att|rail|Rail|rail|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|att|receiver|Receiver|receiver|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Las|Laser|laser|l.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Fl|Light|light|f.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|receiver|Auto|Auto|auto|r.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|laser|LaserSightBeam_A,LaserSightBeam_B|LaserSightDot_A\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|laser|Beam|-\n"                                   // twice
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|laser|-|Dot\n"                                     // no beam
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|laser|A,A|-\n"                                     // duplicate name
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|laser|B|-|0,1.5,0\n"                               // colour > 1
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|laser|B|-|0,1\n"                                   // colour 2 values
        "MODANCHOR|Haze_Arsenal.esp|0x1020|receiver|Auto|laser|B|-|0,1,0.037\n"                           // valid, with colour
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Fl|flashlight|1,2,3|0,2,0|HazePack_Example.esp|0x8C0\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|flashlight|1,2|0,1,0|HazePack_Example.esp|0x8C0\n"   // lens
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|flashlight|1,2,3|0,0.1,0|HazePack_Example.esp|0x8C0\n" // direction
        "MODANCHOR|Haze_Arsenal.esp|0x1020|rail|Las|flashlight|1,2,3|0,1,0|Bad|0x8C0\n"               // plugin
        "MODVALUE|Haze_Arsenal.esp|0x1020|receiver|Auto|selector|set|semi,auto\n"
        "MODVALUE|Haze_Arsenal.esp|0x1020|rail|Las|selector|set|semi,semi\n"                          // twice
        "MODVALUE|Haze_Arsenal.esp|0x1020|rail|Fl|selector|pct|10\n"), "p32.txt");                    // op
    check(r.guns.size() == 1 && r.rejected == 10 && r.guns[0].ext, "laser / flashlight / selector lines: 10 invalid refused");
    {
        const auto& L = r.guns[0].ext->looks;
        check(L[0].laser && L[0].laserBeams.size() == 2 && L[0].laserBeams[1] == "LaserSightBeam_B" && L[0].laserHides.size() == 1 && !L[0].flashlight,
              "laser look: beam and hide shapes stored");
        check(!L[0].laserColor && L[2].laser && L[2].laserColor && (*L[2].laserColor)[1] == 1.f && std::abs((*L[2].laserColor)[2] - .037f) < 1e-6f,
              "laser colour: optional, r,g,b stored");
        const auto& E = *r.guns[0].ext;
        std::array<std::int16_t, hazePack::maxExtPositions> none{}; none.fill(-1);
        auto red = none, green = none, both = none; red[0] = 0; green[1] = 2; both[0] = 0; both[1] = 2;
        check(hazePack::laserDotColour(E, none) == hazePack::laserDotRed && hazePack::laserDotColour(E, red) == hazePack::laserDotRed &&
              hazePack::laserDotColour(E, green)[1] == 1.f && hazePack::laserDotColour(E, both) == hazePack::laserDotRed,
              "dot colour: none / no colour = red, the first shown laser in position order wins");
        check(!L[1].laser && L[1].flashlight && L[1].flashlight->lens[2] == 3.f && L[1].flashlight->direction[1] == 1.f && L[1].flashlight->local == 0x8C0 &&
              L[1].flashlight->plugin == "HazePack_Example.esp", "flashlight look: lens, normalised direction, LIGH");
        hazeMods::Modifiers m; check(hazeMods::addEffects(m, L[2].effects) && m.selector && *m.selector == 2 + 1 * 4, "receiver selector semi,auto = code 2 + 1*4");
        check(hazePack::laserGated(L[0]) && !hazePack::laserGated(L[1]) && L[2].laser && !hazePack::laserGated(L[2]),
              "Z77: the laser-on gate = a laser anchor on a look of kind laser (a receiver with a laser anchor is not gated)");
        hazeMods::Modifiers twice = m; check(hazeMods::addEffects(twice, L[2].effects) && !hazeMods::addEffects(twice, {{hazeMods::Field::selector, hazeMods::Op::set, 2}}),
                                             "Z118: the same selector set again is accepted, another value refused");
    }
    {   // the selector ring 
        using namespace hazeAttach;
        const auto names = hazeMods::actionNames;
        check(selectorCode("semi,auto", names) && *selectorCode("semi,auto", names) == 6.f && !selectorCode("semi,semi", names) && !selectorCode("", names) &&
              !selectorCode("burst", names) && !selectorCode("auto,semi,pump,auto", names), "selectorCode: order, each once, names");
        const auto core = ring(semi, 0, false, false);                       // a Haze semi gun: safe + semi
        check(core.count == 1 && core.modes[0] == semi && current(core, unset, semi) == semi && next(core, semi) == safe && next(core, safe) == semi,
              "Haze gun: safe <-> its own mode; old saves (unset) = own mode, not safe");
        const auto scar = ring(automatic, 6, false, false);                  // receiver semi,auto
        check(scar.count == 2 && scar.modes[0] == semi && scar.modes[1] == automatic && current(scar, unset, automatic) == automatic &&
              next(scar, safe) == semi && next(scar, semi) == automatic && next(scar, automatic) == safe, "receiver: safe -> semi -> auto -> safe");
        check(current(scar, pump, automatic) == automatic && current(ring(semi, 1, false, false), automatic, semi) == automatic,
              "a stored mode outside the ring falls back to the default");
        const auto boltGun = ring(bolt, 6, true, false);
        check(boltGun.count == 1 && boltGun.modes[0] == bolt && next(boltGun, safe) == bolt, "bolt / lever: safe + its own action only");
        const auto noPump = ring(semi, 3 + 2 * 4, false, false);             // pump,semi on a rifle: pump dropped
        check(noPump.count == 1 && noPump.modes[0] == semi && ring(pump, 3 + 2 * 4, false, true).count == 2, "pump only on a shotgun");
        check(Cells{}.count() == 2 && Cells{true, false}.count() == 3 && Cells{true, true}.count() == 4, "wheel cells: 2-4 (A11)");
    }

    // 30b. FN57 request /: 512 sound cues per gun (129 / 257 / 352 / 512 accepted, the 513th refused).
    {
        auto cues = [](int n) {
            std::string text = "PACK|haze-gun-pack/v1|Cues\nREPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n";
            for (int i = 0; i < n; ++i) text += std::string("CUE|Haze_Arsenal.esp|0x1020|") + (i % 2 ? "1p" : "3p") + "|clip" + std::to_string(i % 16) + "|" +
                                                std::to_string(i % 50) + "|HazePack_Example.esp|0x825\n";
            return text;
        };
        for (int n : {129, 257, 352, 512, 1024}) {
            const auto ok = parse(std::string_view(cues(n)), "p37.txt");
            check(ok.guns.size() == 1 && ok.rejected == 0 && ok.guns[0].cues.size() == static_cast<std::size_t>(n), "129 / 257 / 352 / 512 / 1024 cues accepted");
        }
        const auto over = parse(std::string_view(cues(1025)), "p38.txt");
        check(over.rejected == 1 && over.guns[0].cues.size() == 1024 && maxCues == 1024, "the 1025th cue refused (Z119 limit 1024)");
    }
    // 30. R01: 256 looks per gun (128 / 129 / 167 / 256 accepted, 257 refused), defaults above index 127.
    {
        auto pack = [](int looks, const char* extra) {
            std::string text = "PACK|haze-gun-pack/v1|Many\nREPLACE|Haze_Arsenal.esp|0x1003|HazePack_Example_dev_SMG528.esp\n"
                               "MODSTYLE|Haze_Arsenal.esp|0x1003|fo4|many\nMODSLOT|many|rail|Rail|rail|Haze_Arsenal.esp|0x354D|\n";
            for (int i = 0; i < looks; ++i) text += "MODLOOK|Haze_Arsenal.esp|0x1003|rail|L" + std::to_string(i) + "|Look " + std::to_string(i) + "|k|x.nif|-|-|x\n";
            return text + extra;
        };
        for (int n : {128, 129, 167, 256}) {
            const auto many = parse(std::string_view(pack(n, "")), "p33.txt");
            check(many.guns.size() == 1 && many.rejected == 0 && many.guns[0].ext && many.guns[0].ext->looks.size() == static_cast<std::size_t>(n), "128 / 129 / 167 / 256 looks accepted");
        }
        auto over = parse(std::string_view(pack(257, "")), "p34.txt");
        check(over.rejected == 1 && over.guns[0].ext->looks.size() == 256 && maxExtLooks == 256, "the 257th look refused (finite limit 256)");
        auto extra = parse(std::string_view(pack(200, "MODLOOK|Haze_Arsenal.esp|0x1003|rail|L5|Again|k|x.nif|-|-|x\n"
                                                     "MODDEFAULT|Haze_Arsenal.esp|0x1003|rail|L199|Default\n")), "p35.txt");
        check(extra.rejected == 1 && extra.guns[0].ext->positions[0].hasDefault && extra.guns[0].ext->positions[0].defaultLook == 199,
              "a duplicate look refused, a default at index 199 kept");
        auto badDefault = parse(std::string_view(pack(200, "MODDEFAULT|Haze_Arsenal.esp|0x1003|rail|L999|Default\n")), "p36.txt");
        check(badDefault.rejected == 1 && !badDefault.guns[0].ext->positions[0].hasDefault, "a default naming an unknown look refused");
        std::array<std::int16_t, maxExtPositions> idx{}; idx.fill(-1); idx[0] = 199;
        check(lookCount(*extra.guns[0].ext, idx) == 1 && idx[0] == 199, "an index above 127 counts for [Mod N] (int16 indices)");
    }

    // 31. per-look free: MODCOST ...|look|<id>|free|kit and the kit rule.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Cost\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|cost\n"
        "MODSLOT|cost|rail|Rail|rail|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|cost|stock|Stock|stock|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Cap|Cap|k|x.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|rail|Laser|Laser|k|x.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|stock|Short|Short|k|x.nif|-|-|x\n"
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Cap|free\n"
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Laser|kit\n"
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Cap|free\n"           // twice
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Nope|free\n"          // unknown look
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Short|gratis\n"       // value
        "MODCOST|Haze_Arsenal.esp|0x1020|rail|look|Short|free\n"         // outside the rail list: dropped at the end
        "MODCOST|Haze_Arsenal.esp|0x1020|grip|look|Cap|free\n"           // unknown position: dropped at the end
        "MODCOST|Haze_Arsenal.esp|0x1020|stock|free\n"), "p37.txt");     // position free (5 fields) still works
    check(r.guns.size() == 1 && r.rejected == 5 && r.guns[0].ext, "MODCOST look: twice / unknown look / value refused, outside list / unknown position dropped");
    {
        const auto& e = *r.guns[0].ext;
        check(e.looks[0].free && !e.looks[1].free && !e.looks[2].free && e.positions[1].free && !e.positions[0].free, "Cap free, Laser paid, stock position free");
        // rail: 0 = Cap (free), 1 = Laser (paid)
        check(kitDelta(e, 0, -1, 1) == -1 && kitDelta(e, 0, 1, -1) == 1 && kitDelta(e, 0, -1, 0) == 0 && kitDelta(e, 0, 0, -1) == 0,
              "default -> paid one used, paid -> default one back, free <-> default nothing");
        check(kitDelta(e, 0, 1, 0) == 1 && kitDelta(e, 0, 0, 1) == -1 && kitDelta(e, 0, 1, 1) == 0, "paid -> free one back, free -> paid one used");
        check(!paidLook(e, 0, 0) && paidLook(e, 0, 1) && !paidLook(e, 1, 2) && !paidLook(e, 0, -1), "paidLook: free look, free position, none");
    }

    // 32. magazine variant clips: MODTIME, charge_in_reload, 99 MAGHAND seats.
    {
        std::string text = "PACK|haze-gun-pack/v1|Mag\nREPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
            "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|mag\nMODSLOT|mag|magazine|Magazine|magazine|Haze_Arsenal.esp|0x354D|\n"
            "MODLOOK|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|Quick|dual|q.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1020|magazine|Mag_20|Std|std|s.nif|-|-|x\n"
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|reloadFirst|2.333|0.4|1.4\n"
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|tactical|2.1|0.3|1.2\n"
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|reloadFirst|2|0|1\n"        // twice
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|sprint|2|0|1\n"             // clip name
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|charge|2|0|3\n"             // attach > length
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Nope|charge|2|0|1\n"                  // no look
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|insert_empty|0.05|0|0\n"    // length
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_20|cycle|1.667|0|0.4\n"          // the cycle clip
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|reloadThird|4.4|0.5|2\n"    // third person
            "MODTIME|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|reloadThirdSneak|4.6|0.5|2.1\n"
            "MODVALUE|Haze_Arsenal.esp|0x1020|magazine|Mag_Quick|charge_in_reload|flag|1\n";
        for (int i = 1; i <= 99; ++i) text += "MAGHAND|Haze_Arsenal.esp|0x1020|" + std::to_string(i) + "|0|0|0|0|0|0|1\n";
        r = parse(std::string_view(text), "p38.txt");
        check(r.guns.size() == 1 && r.rejected == 5 && r.guns[0].ext && r.guns[0].handSeats.size() == 99, "MODTIME refusals (5), 99 MAGHAND seats accepted");
        const auto& e = *r.guns[0].ext;
        check(e.looks[0].times[0] && (*e.looks[0].times[0])[0] == 2.333 && (*e.looks[0].times[0])[2] == 1.4 && e.looks[0].times[1] && !e.looks[0].times[2] && !e.looks[1].times[0],
              "MODTIME stored per look and clip");
        std::array<std::int16_t, maxExtPositions> idx{}; idx.fill(-1);
        check(!lookTime(e, idx, 0), "no look installed: the gun's own time");
        idx[0] = 0; check(lookTime(e, idx, 0) && (*lookTime(e, idx, 0))[0] == 2.333 && lookTime(e, idx, 1) && !lookTime(e, idx, 3), "the installed look's first-person times");
        idx[0] = 1; check(!lookTime(e, idx, 0), "another magazine look: the gun's own time");
        check(lookTime(e, idx, 5) && (*lookTime(e, idx, 5))[0] == 1.667 && (*lookTime(e, idx, 5))[2] == .4 && lookTimeNames[5] == "cycle", "MODTIME cycle (Z31)");
        idx[0] = 0; check(lookTime(e, idx, 6) && (*lookTime(e, idx, 6))[0] == 4.4 && lookTime(e, idx, 12) && (*lookTime(e, idx, 12))[0] == 4.6 && !lookTime(e, idx, 7) &&
              lookTimeNames[6] == "reloadThird" && lookTimeNames[17] == "cycleThirdSneak", "MODTIME third-person / sneak times (Z53)");
        hazeMods::Modifiers m; check(hazeMods::addEffects(m, e.looks[0].effects) && m.chargeInReload && !m.sniperScope, "charge_in_reload flag (not the scope flag)");
    }

    // 33. phase 3: effective class, class falloff, falloff parts.
    {
        using namespace hazeInstance;
        check(effectiveClass(std::nullopt, 3) == 3 && effectiveClass(std::uint8_t{0}, 3) == 0 && effectiveClass(std::uint8_t{9}, 3) == 3, "effective class: instance, else own (out of range ignored)");
        check(!classChanged(std::nullopt, 3) && !classChanged(std::uint8_t{3}, 3) && classChanged(std::uint8_t{0}, 3), "class changed only when it differs");
        const auto ar = classFalloff(0), smg = classFalloff(1), pistol = classFalloff(2);
        check(ar && ar->minimum.value == .7 && std::fabs(ar->start.value - hazeShotgun::feet(100).value) < 1e-9 && std::fabs(ar->end.value - hazeShotgun::feet(150).value) < 1e-9 &&
              smg && smg->minimum.value == .5 && pistol && !classFalloff(3) && !classFalloff(4) && !classFalloff(5), "class falloff defaults (D3): AR .7, SMG / pistol .5, DMR / sniper / shotgun none");
        check(!withParts(std::nullopt, 50, 50, .2f), "no base: falloff parts do nothing (D6)");
        const auto w = withParts(ar, 20, 20, -.3f);
        check(w && std::fabs(w->start.value - hazeShotgun::feet(120).value) < 1e-9 && std::fabs(w->end.value - hazeShotgun::feet(180).value) < 1e-9 && std::fabs(w->minimum.value - .4) < 1e-6,
              "parts: start +20%, end +20%, minimum -0.3");
        const auto c = withParts(ar, 100, -60, 2.f);
        check(c && c->end.value > c->start.value && c->minimum.value == 1.0, "clamped: end past start, minimum <= 1");
        check(partsTouchFalloff(0, 0, .1f) && !partsTouchFalloff(0, 0, 0), "parts touch falloff");
    }

    // 34. G07-RAIL-01: MODALLOW / MODVARIANT (rail -> sight / tactical), refusals, display variants.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Rail\n"
        "REPLACE|Haze_Arsenal.esp|0x1003|HazePack_Example_dev_SMG528.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1003|fo4|rail\n"
        "MODSLOT|rail|rail|Rail|rails|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|rail|sight|Sight|sights|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|rail|tac|Tactical|tacs|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Light|Light|r|l.nif|-|-|x\n"           // 0
        "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Reflex|Reflex|r|x.nif|-|-|x\n"         // 1
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Dot|Dot|s|d.nif|-|-|x\n"                   // 2
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Acog|Acog|s|a.nif|-|-|x\n"                 // 3
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Dot_Lgt|Dot|s|dl.nif|-|-|x\n"              // 4 (light-rail model of Dot)
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Irons_Lgt|Irons|s|il.nif|-|-|x\n"          // 5 (light-rail default sight)
        "MODLOOK|Haze_Arsenal.esp|0x1003|tacs|Laser|Laser|t|las.nif|-|-|x\n"               // 6
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Rail_Light|Dot\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Rail_Reflex|-\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|-|*\n"
        "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|Dot|rail|Rail_Light|Dot_Lgt\n"
        "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|-|rail|Rail_Light|Irons_Lgt\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Rail_Light|Acog\n"                // a second line for that parent look: dropped
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|tac|-|*\n"                             // a second parent position: kept
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Nope|*\n"                         // unknown parent look: dropped
        "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|Laser|rail|-|-\n"                    // a child look outside the child list: dropped
        "MODALLOW|Haze_Arsenal.esp|0x1003|rail|sight|-|*\n"                            // a cycle (rail <-> sight): the rail's rules dropped
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail\n"), "p39.txt");                   // field count: refused at once
    check(r.guns.size() == 1 && r.guns[0].ext && r.rejected == 5 && r.guns[0].ext->depends[1].more.size() == 1, "MODALLOW / MODVARIANT: 4 drops (incl. a cycle), a field-count refusal, a second parent kept (Z91)");
    {   // the cycle dropped both positions' rules; check the rules on a file without it
        r = parse(std::string_view("PACK|haze-gun-pack/v1|Rail\n"
            "REPLACE|Haze_Arsenal.esp|0x1003|HazePack_Example_dev_SMG528.esp\n"
            "MODSTYLE|Haze_Arsenal.esp|0x1003|fo4|rail\n"
            "MODSLOT|rail|rail|Rail|rails|Haze_Arsenal.esp|0x354D|\n"
            "MODSLOT|rail|sight|Sight|sights|Haze_Arsenal.esp|0x354D|\n"
            "MODSLOT|rail|tac|Tactical|tacs|Haze_Arsenal.esp|0x354D|\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Light|Light|r|l.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Reflex|Reflex|r|x.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Dot|Dot|s|d.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Acog|Acog|s|a.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Dot_Lgt|Dot|s|dl.nif|-|-|x\n"
            "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Irons_Lgt|Irons|s|il.nif|-|-|x\n"
            "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Rail_Light|Dot\n"
            "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|Rail_Reflex|-\n"
            "MODALLOW|Haze_Arsenal.esp|0x1003|sight|rail|-|Dot,Acog\n"
            "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|Dot|rail|Rail_Light|Dot_Lgt\n"
            "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|-|rail|Rail_Light|Irons_Lgt\n"), "p40.txt");
        check(r.rejected == 0 && r.guns[0].ext->hasDepends && r.guns[0].ext->depends[1].parent == 0 && r.guns[0].ext->depends[1].allow.size() == 3, "rules resolved: sight depends on rail");
        const auto& e = *r.guns[0].ext;
        std::array<std::int16_t, maxExtPositions> L{}; L.fill(-1);                       // standard rail (default)
        check(allowedLook(e, L, 1, 2) && allowedLook(e, L, 1, 3) && !allowedLook(e, L, 1, 4) && allowedLook(e, L, 1, -1), "standard rail: Dot / Acog, not the light-rail model; default always");
        L[0] = 0;                                                                          // light rail
        check(allowedLook(e, L, 1, 2) && !allowedLook(e, L, 1, 3), "light rail: Dot only");
        L[0] = 1; check(!allowedLook(e, L, 1, 2) && allowedLook(e, L, 1, -1), "reflex rail: only the default sight");
        L.fill(-1); L[1] = 3;                                                              // Acog on the standard rail
        check(blockingChild(e, L, 0, 0) == 1 && blockingChild(e, L, 0, 1) == 1 && blockingChild(e, L, 0, -1) == -1, "rail change refused while the Acog would not fit");
        L[1] = 2; check(blockingChild(e, L, 0, 0) == -1 && blockingChild(e, L, 0, 1) == 1, "Dot fits the light rail, not the reflex rail");
        L[0] = 0; auto v = visualLooks(e, L);
        check(v[1] == 4 && v[0] == 0 && L[1] == 2, "light rail + Dot shows the light-rail Dot model (installed look unchanged)");
        L[1] = -1; v = visualLooks(e, L); check(v[1] == 5, "light rail + default sight shows the light-rail irons");
        L[0] = -1; v = visualLooks(e, L); check(v[1] == -1, "standard rail + default sight: the base model");
        std::array<std::int16_t, maxExtPositions> I{}; I.fill(-1); I[0] = 0;
        check(lookCount(e, I) == 1 && lookCount(e, visualLooks(e, I)) == 2, "[Mod N] counts the installed looks (1), not the shown variant (2)");
    }

    // (Bullpup): one child (sight) with two parent positions - the scope rail on the standard receiver, the
    // receiver itself on FELIN; any parent allowing = allowed, the first parent with a matching MODVARIANT decides the display.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Bullpup\n"
        "REPLACE|Haze_Arsenal.esp|0x1003|HazePack_Test.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1003|fo4|fam\n"
        "MODSLOT|fam|receiver|Receiver|recv|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|fam|railscope|Scope Rail|rails|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|fam|sight|Sight|sights|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|recv|Felin|FELIN|r|f.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Std|PGM|r|p.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Scope|Scope|s|s.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Scope_Felin|Scope|s|sf.nif|-|-|x\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|railscope|-|-\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|railscope|Rail_Std|Scope\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|receiver|-|-\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|receiver|Felin|Scope\n"
        "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|Scope|receiver|Felin|Scope_Felin\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|receiver|sight|-|*\n"), "z91.txt");   // a cycle sight <-> receiver: receiver's rule dropped
    {
        const auto& e = *r.guns[0].ext;
        check(e.depends[2].parent == 1 && e.depends[2].more.size() == 1 && e.depends[2].more[0].parent == 0 && e.depends[0].parent < 0,
              "Z91: sight has two parents (railscope first, receiver second); the receiver <- sight cycle dropped");
        std::array<std::int16_t, maxExtPositions> L{}; L.fill(-1);
        check(!allowedLook(e, L, 2, 2) && allowedLook(e, L, 2, -1), "Z91: standard receiver, no rail: default sight only");
        L[1] = 1; check(allowedLook(e, L, 2, 2), "Z91: rail installed: the scope (railscope allows)");
        L[1] = -1; L[0] = 0; check(allowedLook(e, L, 2, 2), "Z91: FELIN: the scope (receiver allows)");
        L[2] = 2; check(visualLooks(e, L)[2] == 3, "Z91: FELIN + scope shows the FELIN-height scope");
        check(blockingChild(e, L, 0, -1) == 2 && blockingChild(e, L, 1, 1) == -1, "Z91: back to the standard receiver refused while the scope has no rail");
        L[1] = 1; check(blockingChild(e, L, 0, -1) == -1 && visualLooks(e, L)[2] == 3, "Z91: with the rail the receiver may go back; FELIN variant still first matching");
        const auto need = allowingAll(e, 2, 2);
        check(need.size() == 2 && need[0].position == 1 && need[0].states == std::vector<int>{1} && need[1].position == 0 && need[1].states == std::vector<int>{0},
              "Z91: needs = railscope PGM / receiver FELIN");
        check(displayOnly(e, 2, 3), "Z91: the FELIN-height scope is a display look only");
    }
    // (0.99.10 release review): a parent with MODVARIANT lines only (and one with a dropped MODALLOW line) does not lift
    // the other parent's MODALLOW limit.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Bullpup2\n"
        "REPLACE|Haze_Arsenal.esp|0x1003|HazePack_Test.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1003|fo4|fam\n"
        "MODSLOT|fam|receiver|Receiver|recv|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|fam|railscope|Scope Rail|rails|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|fam|sight|Sight|sights|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|fam|grip|Grip|grips|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|recv|Felin|FELIN|r|f.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|rails|Rail_Std|PGM|r|p.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Scope|Scope|s|s.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|sights|Scope_Felin|Scope|s|sf.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1003|grips|Vert|Vertical|g|g.nif|-|-|x\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|railscope|-|-\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|railscope|Rail_Std|Scope\n"
        "MODALLOW|Haze_Arsenal.esp|0x1003|sight|grip|Nope|*\n"                            // dropped: no rule for grip
        "MODVARIANT|Haze_Arsenal.esp|0x1003|sight|Scope|receiver|Felin|Scope_Felin\n"), "z92.txt");
    {
        const auto& e = *r.guns[0].ext;
        check(r.rejected == 1 && e.depends[2].parent == 1 && e.depends[2].more.size() == 1 && e.depends[2].more[0].parent == 0,
              "Z92: sight parents = railscope (allow) + receiver (variant only); the dropped grip line made no rule");
        std::array<std::int16_t, maxExtPositions> L{}; L.fill(-1);
        check(!allowedLook(e, L, 2, 2), "Z92: no rail: the scope stays refused (the variant-only receiver does not allow)");
        L[0] = 0; check(!allowedLook(e, L, 2, 2), "Z92: FELIN without a receiver MODALLOW: still refused");
        L[1] = 1; check(allowedLook(e, L, 2, 2), "Z92: rail installed: allowed");
        L[2] = 2; check(visualLooks(e, L)[2] == 3 && blockingChild(e, L, 1, -1) == 2, "Z92: FELIN variant shown; removing the rail refused");
        const auto need = allowingAll(e, 2, 2);
        check(need.size() == 1 && need[0].position == 1 && need[0].states == std::vector<int>{1}, "Z92: needs = railscope PGM only");
    }

    // 35. MODBLOCK: an integral suppressed barrel blocks the muzzle position.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Block\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|blk\n"
        "MODSLOT|blk|barrel|Barrel|barrel|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|blk|muzzle|Muzzle|muzzle|Haze_Arsenal.esp|0x354D|MuzzleBase\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Suppressed|Integral|b|s.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Long|Long|b|l.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|muzzle|Brake|Brake|m|m.nif|-|-|x\n"
        "MODBLOCK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Suppressed|muzzle\n"
        "MODBLOCK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Suppressed|muzzle\n"      // twice
        "MODBLOCK|Haze_Arsenal.esp|0x1020|barrel|Nope|muzzle\n"                   // no look
        "MODBLOCK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Long|grip\n"              // unknown position: dropped at the end
        "MODBLOCK|Haze_Arsenal.esp|0x1020|barrel|Barrel_Long|barrel\n"), "p41.txt");   // its own list: dropped at the end
    check(r.guns.size() == 1 && r.rejected == 4 && r.guns[0].ext, "MODBLOCK: twice / no look refused, unknown / own-list position dropped");
    {
        const auto& e = *r.guns[0].ext;
        check(e.looks[0].blocks.size() == 1 && e.looks[0].blocks[0] == 1 && e.looks[1].blocks.empty(), "Barrel_Suppressed blocks muzzle");
        std::array<std::int16_t, maxExtPositions> L{}; L.fill(-1);
        check(blockerOf(e, L, 1) == -1, "nothing installed: the muzzle is free");
        L[0] = 0; check(blockerOf(e, L, 1) == 0 && blockerOf(e, L, 0) == -1, "the suppressed barrel blocks the muzzle");
        L[0] = 1; L[1] = 2; check(blockerOf(e, L, 1) == -1, "another barrel: the brake stays");
    }

    // a position blocked by an installed look gives no sight line (Glock G18C sight under the Roni kit).
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Kit\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|kt\n"
        "MODSLOT|kt|sight|Sight|sight|Haze_Arsenal.esp|0x354D|\n"
        "MODSLOT|kt|kit|Kit|kit|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Iron|Iron|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|kit|Roni|Roni|kit|k.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|Iron|sightline|0,-2,5|0,10,5\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|kit|Roni|sightline|0,-8,9|0,12,9\n"
        "MODBLOCK|Haze_Arsenal.esp|0x1020|kit|Roni|sight\n"), "p127.txt");
    check(r.guns.size() == 1 && r.rejected == 0 && r.guns[0].ext, "Z127 kit pack parses");
    {
        const auto& g = r.guns[0]; std::array<std::int16_t, maxExtPositions> L{}; L.fill(-1);
        L[0] = 0; check(sightChoice(g, L).look == "sight/Iron", "no kit: the iron sight aims");
        L[1] = 1; const auto c = sightChoice(g, L);
        check(c.look == "kit/Roni" && c.line && (*c.line)[2] == 9.f, "Z127: the kit blocks the sight - its own line aims");
    }

    // folded sights on the default sight = no first-person ADS bonus; an installed optic keeps it.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Fold\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MODSTYLE|Haze_Arsenal.esp|0x1020|fo4|kt\n"
        "MODSLOT|kt|sight|Sight|sight|Haze_Arsenal.esp|0x354D|\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Iron|Iron|sight|i.nif|-|-|x\n"
        "MODLOOK|Haze_Arsenal.esp|0x1020|sight|Optic|Optic|sight|o.nif|-|-|x\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|Iron|sightline|0,-2,5|0,10,5\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|Optic|sightline|0,-2,7|0,10,7\n"
        "MODANCHOR|Haze_Arsenal.esp|0x1020|sight|Iron|fold|sight|-|IronUp\n"), "p129.txt");
    check(r.guns.size() == 1 && r.rejected == 0 && r.guns[0].ext, "Z129 fold pack parses");
    {
        const auto& g = r.guns[0]; std::array<std::int16_t, maxExtPositions> in{}, shown{}; in.fill(-1); shown.fill(-1);
        shown[0] = 0;   // the iron sight shown as the default (nothing installed)
        check(!basicSightFolded(g, in, shown, 0u), "Z129: open sights keep the first-person bonus");
        check(basicSightFolded(g, in, shown, 4u), "Z129: folded default iron sight - no first-person bonus");
        in[0] = shown[0] = 1; check(!basicSightFolded(g, in, shown, 4u), "Z129: an installed optic keeps the bonus");
    }

    // MAGTHROWV after MAGTHROW, once per clip, ranges.
    r = parse(std::string_view("PACK|haze-gun-pack/v1|Throw\n"
        "REPLACE|Haze_Arsenal.esp|0x1020|HazePack_Example.esp\n"
        "MAGDROP|Haze_Arsenal.esp|0x1020|WeaponMagazine|0|0|0|0|0|1|1|0|0|1|1|1\n"
        "MAGTHROWV|Haze_Arsenal.esp|0x1020|WeaponMagazine|tp_a|1|2|3|4\n"
        "MAGTHROW|Haze_Arsenal.esp|0x1020|WeaponMagazine\n"
        "MAGTHROWV|Haze_Arsenal.esp|0x1020|WeaponMagazine|tp_a|520|-191|-108|8.5\n"
        "MAGTHROWV|Haze_Arsenal.esp|0x1020|WeaponMagazine|tp_a|1|1|1|1\n"
        "MAGTHROWV|Haze_Arsenal.esp|0x1020|WeaponMagazine|tp_b|1|1|1|50\n"), "p130.txt");
    check(r.guns.size() == 1 && r.rejected == 3 && r.guns[0].magDrops.size() == 1, "Z130 MAGTHROWV: before MAGTHROW / twice / spin 50 refused");
    {
        const auto& v = r.guns[0].magDrops[0].velocities;
        check(v.size() == 1 && v[0].clip == "tp_a" && v[0].v[0] == 520.f && v[0].v[1] == -191.f && v[0].spin == 8.5f, "Z130 MAGTHROWV value kept");
    }

    std::printf("gun_pack: %d checks passed\n", checks);
    return 0;
}
