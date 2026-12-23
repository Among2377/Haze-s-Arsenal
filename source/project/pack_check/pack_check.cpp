// Checks gun pack files (haze-gun-pack/v1) with the parser the game DLL uses. Needs no game and no SKSE.
// usage: HazePackCheck <pack.txt> [<pack.txt> ...]     exit code 0 = nothing rejected, 1 = something rejected, 2 = usage
#include "../../native/src/GunPackPolicy.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: HazePackCheck <pack.txt> [<pack.txt> ...]"); return 2; }
    std::vector<hazePack::Gun> all;
    unsigned rejected = 0;
    for (int i = 1; i < argc; ++i) {
        std::ifstream in(argv[i], std::ios::binary);
        if (!in) { std::printf("%s: cannot open\n", argv[i]); ++rejected; continue; }
        const auto r = hazePack::parse(in, std::filesystem::path(argv[i]).filename().string(), all);
        std::printf("%s: pack '%s', guns %zu, rejected %u, unknown records %u\n", argv[i], r.pack.c_str(), r.guns.size(), r.rejected, r.ignored);
        for (const auto& e : r.errors) std::printf("  rejected  %s\n", e.c_str());
        for (const auto& g : r.guns)
            std::printf("  %s %s 0x%06X  base 0x%04X  %s\n", g.replace ? "REPLACE" : "GUN    ", g.plugin.c_str(), g.local, g.base, g.name.c_str());
        rejected += r.rejected;
        if (!r.fileRejected) all.insert(all.end(), r.guns.begin(), r.guns.end());
    }
    std::vector<std::string> kits;
    rejected += hazePack::settleKits(all, kits);   // kits shared between the files of one pack
    for (const auto& e : kits) std::printf("  rejected  %s\n", e.c_str());
    return rejected ? 1 : 0;
}
