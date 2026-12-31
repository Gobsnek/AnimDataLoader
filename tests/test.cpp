// Usage: test BASE_DIR OUT_DIR EXAMPLE_MESHES OTHER_MESHES
#include "../src/patch.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include "../src/loader.h"
namespace fs = std::filesystem;
using namespace adl;
static int bad = 0, total = 0;
#define CHECK(x) do { ++total; if (!(x)) { ++bad; std::cout << "FAIL line " << __LINE__ << ": " #x "\n"; } } while (0)
static std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static std::string low(std::string s) { for (auto& c : s) c = c == '\\' ? '/' : char(tolower((unsigned char)c)); return s; }
static std::map<std::string, std::string> files;
static int opens = 0;
static std::vector<std::string> logs;
static int fakeOpen(const char* p, Stream** out, bool, void*) {
    auto i = files.find(low(p));
    if (i == files.end()) return 1;
    ++opens;
    *out = makeStream(std::make_shared<const std::string>(i->second));
    return 0;
}
static void addDir(const fs::path& meshes) {
    for (auto& e : fs::recursive_directory_iterator(meshes)) {
        auto r = low("Meshes/" + fs::relative(e.path(), meshes).generic_string());
        if (e.is_regular_file() && r.find("singlefile") == std::string::npos && r.starts_with("meshes/animation")) files[r] = slurp(e.path());
    }
}
// Reads like the game: open, 7-byte reads, close, release.
static std::string gameRead(Stream* s) {
    std::string t; char b[7]; uint64_t n;
    CHECK(s->vtbl->open(s) == 0);
    do { CHECK(s->vtbl->read(s, b, 7, &n) == 0); t.append(b, size_t(n)); } while (n);
    CHECK(t.size() == s->totalSize);
    s->vtbl->close(s); release(s);
    return t;
}
static std::pair<std::string, std::string> run(const std::vector<std::string>& projects) {
    Loader l; l.open = fakeOpen; l.projects = projects; l.log = [](const std::string& s) { logs.push_back(s); };
    std::string t[2];
    for (int k = 0; k < 2; ++k) {
        Stream* s = nullptr;
        CHECK(l.openSingle(k, k ? "Meshes/AnimationSetDataSingleFile.txt" : "Meshes/AnimationDataSingleFile.txt", &s, false, nullptr) == 0 && s);
        if (s) t[k] = gameRead(s);
    }
    return {t[0], t[1]};
}
int main(int, char** v) {
    const fs::path base = v[1], out = v[2];
    const std::string D = slurp(base / "animationdatasinglefile.txt"), S = slurp(base / "animationsetdatasinglefile.txt");
    CHECK(D.size() > 1000000 && S.size() > 500000);
    const std::string LV = "MyCreatureProject", BS = "MyOtherCreatureProject";
    files["meshes/animationdatasinglefile.txt"] = D; files["meshes/animationsetdatasinglefile.txt"] = S;
    addDir(v[3]); addDir(v[4]);

    // The strict checks must accept every vanilla project, or they are wrong.
    {
        auto l = splitLines(D); size_t n = std::stoul(l[0]), i = n + 1, ok = 0, okm = 0, motions = 0;
        for (size_t k = 0; k < n; ++k) {
            size_t c = std::stoul(l[i]); std::vector<std::string> b(l.begin() + long(i) + 1, l.begin() + long(i + 1 + c)); i += c + 1; bool m = false;
            try { checkDataBlock(b, m); ++ok; } catch (const std::exception& e) { std::cout << l[k + 1] << ": " << e.what() << "\n"; m = b[2 + std::stoul(b[1])] == "1"; }
            if (m) { ++motions; c = std::stoul(l[i]); b.assign(l.begin() + long(i) + 1, l.begin() + long(i + 1 + c)); i += c + 1;
                try { checkMotionBlock(b); ++okm; } catch (const std::exception& e) { std::cout << l[k + 1] << " motion: " << e.what() << "\n"; } }
        }
        std::cout << "vanilla projects accepted " << ok << "/" << n << ", motion blocks " << okm << "/" << motions << "\n";
        CHECK(ok == n && okm == motions);
    }
    const std::string FD = "meshes/animationdatasinglefile.txt", FS = "meshes/animationsetdatasinglefile.txt";
    const auto num = [](const std::string& t) { return std::stoul(t); };
    // No projects: the game's own files, unchanged.
    CHECK(run({}) == std::make_pair(D, S));
    // One creature alone, then both.
    { auto t = std::chrono::steady_clock::now(); auto [d, q] = run({LV});
      std::cout << "one project, both files: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() << " ms\n";
      std::ofstream(out / "one_data.txt", std::ios::binary) << d; std::ofstream(out / "one_set.txt", std::ios::binary) << q; }
    const auto both = run({LV, BS}), onlyOther = run({BS});
    CHECK(num(both.first) == num(D) + 2 && num(both.second) == num(S) + 2 && num(onlyOther.first) == num(D) + 1);
    // Already present, also in other case: nothing changes. In one file only: the other still gets it.
    files[FD] = both.first; CHECK(run({low(LV), BS}).first == both.first); CHECK(run({LV, BS}) == both);
    files[FS] = both.second; CHECK(run({LV, BS}) == both); files[FD] = D; files[FS] = S;
    const std::string k = "meshes/animationdata/" + low(LV) + ".txt", m = "meshes/animationdata/boundanims/anims_" + low(LV) + ".txt",
                      x = "meshes/animationsetdata/" + low(LV) + "data/" + low(LV) + ".txt", q = "meshes/animationsetdata/" + low(LV) + "data/fullcharacter.txt";
    const auto a = files[k], b = files[m], c = files[q], xi = files[x];
    CHECK(!a.empty() && !b.empty() && !c.empty() && !xi.empty());
    // Damage in one creature: it is in neither file and the other creature is exactly as if alone.
    auto broken = [&](int line, const std::string& f, const std::string& text, bool drop = false) {
        const auto keep = files[f]; if (drop) files.erase(f); else { if (text == keep) std::cout << "no damage, line " << line << "\n"; CHECK(text != keep); files[f] = text; }
        const bool good = run({LV, BS}) == onlyOther; if (!good) std::cout << "damage of line " << line << " got through\n"; CHECK(good); files[f] = keep;
    };
    auto rep = [](std::string t, const std::string& from, const std::string& to) { auto i = t.find(from); return i == std::string::npos ? t : t.replace(i, from.size(), to); };
#define BROKEN(...) broken(__LINE__, __VA_ARGS__)
    BROKEN(k, "", true); BROKEN(m, "", true); BROKEN(q, "", true); BROKEN(k, "");
    BROKEN(k, a.substr(0, a.size() / 2) + "junk"); BROKEN(m, b.substr(0, b.size() / 2)); BROKEN(q, c.substr(0, c.size() - 8)); BROKEN(q, c + "1\r\n");
    BROKEN(k, a + std::string(2000, 'x') + "\r\n"); BROKEN(m, "0\r\nnan\r\n0\r\n0\r\n\r\n"); BROKEN(k, std::string("\0\0", 2) + a);
    // More: separators, long lines, set version, zero flag, comment names, colons, octal hashes, float range.
    BROKEN(m, rep(b, " 0 0 0", "\t0\t0\t0")); BROKEN(m, rep(b, " 0 0 0", "  0 0 0")); BROKEN(m, rep(b, " 0 0 0", "+0+0+0")); BROKEN(m, rep(b, " 0 0 0", " 0 0 0 ")); BROKEN(m, rep(b, " 0 0 0", " 0 0 0." + std::string(130, '0')));
    BROKEN(m, rep(b, " 0 0 0", " 0 0 1e39")); BROKEN(q, rep(c, "V3", "V2")); BROKEN(q, rep(c, "V3\r\n", "")); BROKEN(k, rep(a, "MainIdle", "#MainIdle")); BROKEN(k, rep(a, "MainIdle", "\rMainIdle")); BROKEN(q, rep(c, "attackStart", "\rattackStart"));
    BROKEN(k, rep(a, "HitFrame:0.5", "HitFrame:X:0.5")); BROKEN(k, rep(a, "skeleton.HKX\r\n1", "skeleton.HKX\r\n0")); BROKEN(k, rep(a, "MainIdle\r\n0\r\n1\r\n", "MainIdle\r\n0\r\n1." + std::string(70, '0') + "\r\n"));
    BROKEN(q, rep(c, "\r\n494553375\r\n", "\r\n0494553375\r\n"));
    // No set files at all is allowed.
    files.erase(x); { auto r = run({LV, BS}); CHECK(r.first == both.first && r.second == onlyOther.second); } files[x] = xi;
    // Unix line ends, no final blank line and a byte order mark are fine, in a creature and in the base.
    { auto u = a; std::erase(u, '\r'); while (u.back() == '\n') u.pop_back(); files[k] = "\xEF\xBB\xBF" + u; CHECK(run({LV, BS}) == both); files[k] = a; }
    { auto u = D; std::erase(u, '\r'); files[FD] = u; CHECK(run({LV, BS}) == both); files[FD] = D; }
    // Damaged base data: the game gets its own files and no sets are added.
    for (auto t : {D.substr(0, D.size() / 2), std::string("abc\r\n"), D + "5\r\n"}) { files[FD] = t; CHECK(run({LV}) == std::make_pair(t, S)); } files[FD] = D;
    // Damaged or missing set file: no creature in either file, so none is half there.
    for (auto t : {S.substr(0, S.size() / 2), std::string("abc\r\n"), S + "5\r\n"}) { files[FS] = t; CHECK(run({LV}) == std::make_pair(D, t)); }
    files.erase(FS); { Loader l; l.open = fakeOpen; l.projects = {LV}; Stream* s = nullptr; CHECK(l.openSingle(false, FD.c_str(), &s, false, nullptr) == 0); CHECK(gameRead(s) == D); } files[FS] = S;
    // Names that point to nothing are reported, and the creature is still added.
    auto warns = [&](const std::string& f, const std::string& text, const std::string& want) {
        const auto keep = files[f]; CHECK(text != keep); files[f] = text; logs.clear(); const auto r = run({LV, BS}); files[f] = keep;
        size_t hits = 0; for (auto& s : logs) if (s.find("WARNING") != std::string::npos) { ++hits; CHECK(s.find(want) != std::string::npos && s.find(LV) != std::string::npos); }
        CHECK(hits == 1 && num(r.first) == num(D) + 2 && num(r.second) == num(S) + 2);
    };
    logs.clear(); run({LV, BS}); for (auto& s : logs) CHECK(s.find("WARNING") == std::string::npos);
    warns(q, rep(c, "Attack_Bite.hkx", "Attack_Bite"), "different ending"); warns(q, rep(c, "Attack_Bite.hkx", "Attack_Nip.hkx"), "is not a clip name");
    { auto i = b.rfind("\r\n\r\n", b.size() - 5); CHECK(i != std::string::npos); warns(m, b.substr(0, i + 4), "not in the BoundAnims file"); }
    { auto u = c; for (auto i = u.find("Attack_"); i != std::string::npos; i = u.find("Attack_", i + 1)) u[i] = 'a'; files[q] = u; logs.clear(); run({LV}); files[q] = c; for (auto& s : logs) CHECK(s.find("WARNING") == std::string::npos); }
    // A good load, then a failed data load: no sets from the earlier one.
    { Loader l; l.open = fakeOpen; l.projects = {LV}; Stream* s = nullptr; CHECK(l.openSingle(false, FD.c_str(), &s, false, nullptr) == 0); CHECK(gameRead(s) != D);
      s = nullptr; CHECK(l.openSingle(false, "nope", &s, false, nullptr) == 1 && !s); CHECK(l.openSingle(true, FS.c_str(), &s, false, nullptr) == 0); CHECK(gameRead(s) == S); }
    // A log that throws changes nothing in the result.
    { Loader l; l.open = fakeOpen; l.projects = {LV, BS}; l.log = [](const std::string&) { throw 1; }; Stream* s = nullptr; CHECK(l.openSingle(false, FD.c_str(), &s, false, nullptr) == 0); CHECK(gameRead(s) == both.first); }
    // Sets before data: nothing is added.
    { Loader l; l.open = fakeOpen; l.projects = {LV}; Stream* s = nullptr; CHECK(l.openSingle(true, "Meshes/AnimationSetDataSingleFile.txt", &s, false, nullptr) == 0); CHECK(gameRead(s) == S); }
    { Loader l; l.open = fakeOpen; l.projects = {LV}; Stream* s = nullptr; CHECK(l.openSingle(false, "nope", &s, false, nullptr) == 1 && !s); }
    // Names and manifest.
    CHECK(!validName("..\\x") && !validName("a/b") && !validName("") && !validName("..") && validName("My-Creature_1 Project"));
    CHECK((parseManifest("\xEF\xBB\xBF# c\r\n A.txt # x\r\n\r\nB\r\n..\\C\r\n", [](auto&) {}) == std::vector<std::string>{"A", "B"}));
    // Stream: seek, clone, unsupported calls.
    { Stream* s = makeStream(std::make_shared<const std::string>("hello")); uint64_t n; char r[9];
      CHECK(s->vtbl->seek(s, -2, 2, &n) == 0 && n == 3); CHECK(s->vtbl->read(s, r, 9, &n) == 0 && n == 2 && r[0] == 'l' && r[1] == 'o');
      CHECK(s->vtbl->seek(s, -99, 1, &n) == 0 && n == 0); CHECK(s->vtbl->seek(s, 99, 0, &n) == 0 && n == 5);
      Stream* o = nullptr; s->vtbl->clone(s, &o); s->vtbl->clone(s, &o); CHECK(gameRead(o) == "hello"); CHECK(s->vtbl->write(s, r, 1, &n) == 8 && n == 0); release(s); }
    CHECK(liveStreams == 0);
    // Call patch on real machine code: two functions "sub rsp,40; call old; add rsp,40; ret".
    { auto* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
      const uint8_t f[] = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0, 0, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3}, one[] = {0xB8, 1, 0, 0, 0, 0xC3};
      std::memcpy(code + 64, one, sizeof one);
      for (int at : {0, 32}) { std::memcpy(code + at, f, sizeof f); int32_t d = 64 - at - 9; std::memcpy(code + at + 5, &d, 4); }
      using F = int (*)(const char*, Stream**, bool, void*);
      auto f1 = reinterpret_cast<F>(code), f2 = reinterpret_cast<F>(code + 32);
      CHECK(f1("", nullptr, false, nullptr) == 1 && f2("", nullptr, false, nullptr) == 1 && callTarget(code + 4) == code + 64 && !callTarget(code));
      uint8_t* st = allocNear(code); CHECK(st);
      writeStub(st, reinterpret_cast<void*>(+[](const char* p, Stream** o, bool w, void* l) { return p[0] == 'x' && !o && w && !l ? 42 : 0; }));
      writeStub(st + 16, reinterpret_cast<void*>(+[](const char*, Stream**, bool, void*) { return 43; }));
      DWORD old; VirtualProtect(st, 4096, PAGE_EXECUTE_READ, &old);
      CHECK(!patchBoth(code + 4, st, code + 36, st + (int64_t(1) << 40)) && f1("", nullptr, false, nullptr) == 1);  // out of reach: neither changes
      CHECK(!patchBoth(code + 4, st, code + 36, st + 16, [](uint8_t* p) { p[1] ^= 0x40; }));  // changed by someone else: ours is undone
      CHECK(callTarget(code + 4) == code + 64 && callTarget(code + 36) != st + 16); { int32_t d = 64 - 41; std::memcpy(code + 37, &d, 4); }
      CHECK(patchBoth(code + 4, st, code + 36, st + 16)); CHECK(f1("x", nullptr, true, nullptr) == 42 && f2("", nullptr, false, nullptr) == 43); }
    std::cout << "sample log:\n"; for (size_t i = 0; i < logs.size(); ++i) if (logs[i].find("ERROR") != std::string::npos) std::cout << "  " << logs[i] << "\n";
    std::cout << total - bad << "/" << total << " checks passed\n";
    return bad != 0;
}
