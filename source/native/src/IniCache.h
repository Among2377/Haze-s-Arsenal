#pragma once
// (review P1): a settings refresh read the two MCM ini files once per value (about 50
// opens, 12-17 ms on an MCM / Journal close under MO2). Inside a Scope each file is read once (text mode, exactly as the old
// std::ifstream readers saw it) and every reader parses its own copy; outside a Scope open() reads the file directly. A missing
// file gives a stream in the fail state, like a std::ifstream that did not open. The cache belongs to the calling thread.
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

namespace hazeIni {
struct File { bool present = false; std::string text; };
struct Cache { int depth = 0; std::unordered_map<std::string, File> files; unsigned reads = 0, hits = 0; };
inline Cache& cache() { thread_local Cache c; return c; }
inline File readFile(const std::string& path) {
    std::ifstream in(path);   // text mode, as before
    if (!in) return {};
    return {true, std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>())};
}
inline std::istringstream stream(const File& f) {
    std::istringstream s(f.text);
    if (!f.present) s.setstate(std::ios::failbit);
    return s;
}
inline std::istringstream open(const char* path) {
    auto& c = cache();
    if (c.depth <= 0) return stream(readFile(path));
    auto it = c.files.find(path);
    if (it == c.files.end()) { it = c.files.emplace(path, readFile(path)).first; ++c.reads; }
    else ++c.hits;
    return stream(it->second);
}
struct Scope {
    Scope() { auto& c = cache(); if (c.depth++ <= 0) { c.depth = 1; c.reads = c.hits = 0; } }
    ~Scope() { auto& c = cache(); if (--c.depth <= 0) { c.depth = 0; c.files.clear(); } }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
}
