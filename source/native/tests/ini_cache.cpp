// (review P1): a cached MCM ini read parses exactly like the old per-value std::ifstream reads.
#include "IniCache.h"
#include "AdsPolicy.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>

static float number(std::istream& in, const char* key) { return hazeADS::sectionNumber(in, "[NpcGun]", key, -1.f, 0.f, 5.f); }

int main() {
    const char* path = "haze_ini_cache_test.ini";
    { std::ofstream out(path, std::ios::binary); out << "\xEF\xBB\xBF[NpcGun]\r\nfSpread=1.5\r\nfSpreadFollower = 9\r\nbEnabled=1\r\n[Other]\r\nfSpread=3\r\n"; }
    float direct[2], cached[2];
    { std::ifstream a(path); direct[0] = number(a, "fSpread"); std::ifstream b(path); direct[1] = number(b, "fSpreadFollower"); }
    {
        const hazeIni::Scope once;
        { auto a = hazeIni::open(path); assert(a); cached[0] = number(a, "fSpread"); }
        { auto b = hazeIni::open(path); cached[1] = number(b, "fSpreadFollower"); }
        assert(hazeIni::cache().reads == 1 && hazeIni::cache().hits == 1);
        { const hazeIni::Scope inner; auto c = hazeIni::open(path); assert(hazeIni::cache().reads == 1 && hazeIni::cache().hits == 2); }
        assert(hazeIni::cache().files.size() == 1);   // the inner scope keeps the outer cache
        auto missing = hazeIni::open("haze_ini_cache_missing.ini");
        assert(!missing);
        std::string line; assert(!std::getline(missing, line));
    }
    assert(hazeIni::cache().files.empty() && hazeIni::cache().depth == 0);
    assert(direct[0] == cached[0] && direct[1] == cached[1]);
    assert(cached[0] == 1.5f);
    { std::ifstream d(path); auto c = hazeIni::open(path); std::string x, y; while (std::getline(d, x)) { assert(std::getline(c, y) && x == y); } assert(!std::getline(c, y)); }
    { auto c = hazeIni::open(path); assert(c && hazeIni::cache().files.empty()); }   // no scope: read directly, nothing kept
    std::remove(path);
    std::puts("ini_cache ok");
}
