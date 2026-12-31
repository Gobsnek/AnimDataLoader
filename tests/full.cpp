// Tests for full single files from other mods: finding them (Mod Organizer 2, Vortex, archives) and merging them.
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include "../src/loader.h"
#include "../src/sources.h"
using namespace adl;
static int bad = 0, total = 0;
#define CHECK(x) do { ++total; if (!(x)) { ++bad; std::cout << "FAIL line " << __LINE__ << ": " #x "\n"; } } while (0)
using S = std::string;
static std::map<S, S> files;
static S low(S s) { for (auto& c : s) c = char(tolower((unsigned char)c)); return s; }
static int fakeOpen(const char* p, Stream** o, bool, void*) { auto i = files.find(low(p)); if (i == files.end()) return 1; *o = makeStream(std::make_shared<const S>(i->second)); return 0; }
static const S FD = "meshes/animationdatasinglefile.txt", FS = "meshes/animationsetdatasinglefile.txt";
static std::vector<S> logs;
static bool logged(const S& s) { for (auto& l : logs) if (l.find(s) != S::npos) return true; return false; }
static S text(Stream* s) { S t; char b[4096]; uint64_t n; s->vtbl->open(s); do { s->vtbl->read(s, b, sizeof b, &n); t.append(b, size_t(n)); } while (n); s->vtbl->close(s); release(s); return t; }
using Two = std::pair<S, S>;
static Two run(Copies c, std::vector<S> projects = {}) {
    Loader l; l.open = fakeOpen; l.projects = projects; l.findCopies = [&] { return c; }; l.log = [](const S& s) { logs.push_back(s); };
    logs.clear(); Two r;
    for (bool k : {false, true}) { Stream* s = nullptr; CHECK(l.openSingle(k, k ? "Meshes/AnimationSetDataSingleFile.txt" : "Meshes/AnimationDataSingleFile.txt", &s, false, nullptr) == 0 && s); (k ? r.second : r.first) = text(s); }
    return r;
}
static S rep(S s, const S& a, const S& b) { auto i = s.find(a); CHECK(i != S::npos); return i == S::npos ? s : s.replace(i, a.size(), b); }
// Small made-up single files. d: project -> clip, e: project -> attack event.
using M = std::vector<std::pair<S, S>>;
static S data(const M& d) { S h = std::to_string(d.size()) + "\r\n", b; for (auto& [p, c] : d) { h += p + ".txt\r\n"; b += "11\r\n1\r\n1\r\nBehaviors\\x.hkx\r\n1\r\n" + c + "\r\n0\r\n1\r\n0\r\n0\r\n0\r\n\r\n5\r\n0\r\n1.5\r\n0\r\n0\r\n\r\n"; } return h + b; }
static S sets(const M& e) { S h = std::to_string(e.size()) + "\r\n", b; for (auto& [p, v] : e) { h += p + "Data\\" + p + ".txt\r\n"; b += "1\r\nFull.txt\r\nV3\r\n0\r\n0\r\n1\r\n" + v + "\r\n0\r\n1\r\nBite\r\n1\r\n11\r\n22\r\n7891816\r\n"; } return h + b; }
static void put(const fs::path& p, const S& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
template <class T> static S raw(T v) { S s(sizeof v, 0); std::memcpy(s.data(), &v, sizeof v); return s; }
// LZ4 frame with one compressed block of literals and then a run that repeats the last byte.
static S packed(const S& t, size_t run) {
    const size_t lit = t.size() - run - 5; auto more = [](size_t n) { S o; if (n < 15) return o; n -= 15; while (n >= 255) { o += '\xff'; n -= 255; } return o + char(n); };
    S b; b += char((lit < 15 ? lit : 15) << 4 | (run - 4 < 15 ? run - 4 : 15)); b += more(lit) + t.substr(0, lit) + raw(uint16_t(1)) + more(run - 4); b += char(5 << 4); b += t.substr(t.size() - 5);
    return raw(0x184D2204u) + "\x60\x40\x82" + raw(uint32_t(b.size())) + b + raw(0u);
}
static S bsa(const std::vector<std::pair<S, S>>& f, bool pack, bool names) {
    S n, body, rec; const S dir = "meshes"; for (auto& x : f) n += x.first + '\0';
    const size_t at = 36 + 24 + 1 + dir.size() + 1 + f.size() * 16 + n.size();
    for (auto& x : f) { S t = names ? char(dir.size() + 1 + x.first.size()) + dir + "\\" + x.first : S(); if (pack) t += raw(uint32_t(x.second.size())) + packed(x.second, 40); else t += x.second; rec += raw(uint64_t(0)) + raw(uint32_t(t.size())) + raw(uint32_t(at + body.size())); body += t; }
    return S("BSA\0", 4) + raw(105u) + raw(36u) + raw(3u | (pack ? 4u : 0) | (names ? 0x100u : 0)) + raw(1u) + raw(uint32_t(f.size())) + raw(uint32_t(dir.size() + 1)) + raw(uint32_t(n.size())) + raw(1u)
         + raw(uint64_t(0)) + raw(uint32_t(f.size())) + raw(0u) + raw(uint64_t(0)) + char(dir.size() + 1) + dir + '\0' + rec + n + body;
}
int main(int, char** v) {
    const M base{{"Cow", "Moo"}, {"Fish", "Swim"}};
    const S D = data(base), E = sets(base);
    files = {{FD, D}, {FS, E}};
    auto with = [&](M x) { M m = base; m.insert(m.end(), x.begin(), x.end()); return m; };
    auto copy = [&](const S& l, M x) { return FullCopy{l, data(with(x)), sets(with(x))}; };
    const auto A = copy("mod A", {{"Bass", "Bite"}}), B = copy("mod B", {{"Whale", "Ram"}});
    // Two mods, each with its own full files: both creatures end up in both files.
    CHECK(run({}) == Two(D, E)); CHECK(run({{A}, {}}) == Two(*A.data, *A.sets)); CHECK(logged("added bass from mod A"));
    CHECK(run({{A, B}, {}}) == Two(data(with({{"Bass", "Bite"}, {"Whale", "Ram"}})), sets(with({{"Bass", "Bite"}, {"Whale", "Ram"}}))));
    // One of them already wins.
    files = {{FD, *B.data}, {FS, *B.sets}}; CHECK(run({{B, A}, {}}).first == data(with({{"Whale", "Ram"}, {"Bass", "Bite"}}))); files = {{FD, D}, {FS, E}};
    // The same creature twice: data and sets both come from the higher one.
    const auto A2 = copy("mod A2", {{"bass", "Nibble"}}); CHECK(run({{A, A2}, {}}) == Two(*A.data, *A.sets)); CHECK(logged("mod A2") == false); CHECK(run({{A2, A}, {}}) == Two(*A2.data, *A2.sets));
    { auto x = A; x.sets.reset(); CHECK(run({{x, A2}, {}}) == Two(*A.data, E)); }  // its own sets are missing: none from another version
    { auto x = A; x.data.reset(); CHECK(run({{x}, {}}) == Two(D, E)); CHECK(run({{x, A}, {}}) == Two(*A.data, *A.sets)); }
    // The data of a creature wins already, its sets do not.
    files[FD] = *A.data; CHECK(run({{A}, {}}) == Two(*A.data, *A.sets)); files[FD] = D;
    // Another version of an existing creature is not used, and reported unless it is the game's own.
    const M edit{{"Cow", "Kick"}, {"Fish", "Swim"}};
    { FullCopy x{"mod C", data(edit), sets(edit)}; CHECK(run({{x}, {}}) == Two(D, E)); CHECK(logged("mod C has other data for 1 existing project(s)") && logged(": cow"));
      Copies c{{x}, {"", data(edit), sets(edit)}}; CHECK(run(c) == Two(D, E)); CHECK(!logged("other data")); }
    // Damage: that copy adds nothing, the other one still does. Every shortened file and every changed line is safe to read.
    auto damaged = [&](const S& d, const S& s) { CHECK(run({{{"mod X", d, s}, B}, {}}) == Two(*B.data, *B.sets)); CHECK(logged("ERROR")); };
    damaged(A.data->substr(0, A.data->size() / 2), *A.sets); damaged(*A.data, A.sets->substr(0, A.sets->size() / 2)); damaged("", ""); damaged("x", "y"); damaged(*A.data + "7\r\n", *A.sets);
    damaged(rep(*A.data, "Bite\r\n0", "Bite\r\nzero"), *A.sets); damaged(rep(*A.data, "Bite\r\n", S(3000, 'q') + "\r\n"), *A.sets); damaged(*A.data, rep(*A.sets, "Bite\r\n0", S(3000, 'q') + "\r\n0"));
    for (size_t i = 0; i < A.data->size(); ++i) { auto r = run({{{"cut", A.data->substr(0, i), A.sets}}, {}}); CHECK(r.first == D ? r.second == E : r.second == *A.sets); }
    for (size_t i = 0; i < A.sets->size(); ++i) { auto r = run({{{"cut", A.data, A.sets->substr(0, i)}}, {}}); CHECK(r.first == D ? r.second == E : r.second == *A.sets || r.second.size() + 8 > A.sets->size()); }
    { auto u = *A.data; std::erase(u, '\r'); CHECK(run({{{"unix", "\xEF\xBB\xBF" + u, A.sets}}, {}}) == Two(*A.data, *A.sets)); }
    // The winning file itself is damaged: untouched.
    files[FD] = "5\r\nx\r\n"; CHECK(run({{A}, {}}) == Two("5\r\nx\r\n", E)); files[FD] = D; files[FS] = "junk"; CHECK(run({{A}, {}}) == Two(D, "junk")); files[FS] = E;
    { Loader l; l.open = fakeOpen; l.findCopies = []() -> Copies { throw 1; }; Stream* s = nullptr; CHECK(l.openSingle(false, FD.c_str(), &s, false, nullptr) == 0); CHECK(text(s) == D); }

    // Mod Organizer 2.
    const fs::path T = fs::path(v[2]) / "full-test"; fs::remove_all(T);
    const S odd = "Fi\xC3\xA6sk \xF0\x9F\x90\x9F";
    put(T / "mo/ModOrganizer.ini", "[General]\r\ngameName=Skyrim Special Edition\r\nselected_profile=@ByteArray(My \\xc3\\xa6 list)\r\n[Settings]\r\nbase_directory=\"" + T.generic_string() + "/ba\\xe6se\"\r\nmod_directory=%BASE_DIR%/mine\r\n[Other]\r\nmod_directory=wrong\r\n");
    const fs::path base2 = T / fromUtf8("ba\xC3\xA6se");
    put(base2 / "profiles" / fromUtf8("My \xC3\xA6 list") / "modlist.txt", "# comment\r\n+" + odd + "\r\n-Off\r\n+Two\r\n*DLC\r\n-Group_separator\r\n+..\r\n+Gone\r\n");
    auto ship = [](const fs::path& p, const FullCopy& c) { put(p / "meshes/animationdatasinglefile.txt", *c.data); put(p / "meshes/animationsetdatasinglefile.txt", *c.sets); };
    ship(base2 / "mine" / fromUtf8(odd), A); ship(base2 / "mine/Two", B); ship(base2 / "mine/Off", A2);
    { auto m = mo2Mods(T / "mo"); CHECK(m.problem.empty() && m.mods.size() == 4); CHECK(m.mods[0].first == "the overwrite folder" && m.mods[1].first == "mod " + odd && m.mods[2].first == "mod Two");
      auto c = findCopies(m, {}, [](const S&) {}); CHECK(c.list.size() == 2); CHECK(run(c).first == data(with({{"Bass", "Bite"}, {"Whale", "Ram"}}))); }
    CHECK(!mo2Mods(T / "none").problem.empty()); put(T / "mo2/ModOrganizer.ini", "[General]\nselected_profile=../x\n"); CHECK(!mo2Mods(T / "mo2").problem.empty());
    put(T / "mo3/ModOrganizer.ini", "[General]\nselected_profile=Default\n"); put(T / "mo3/profiles/Default/modlist.txt", "+One\n"); { auto m = mo2Mods(T / "mo3"); CHECK(m.mods.size() == 2 && m.mods[1].second == T / "mo3/mods/One"); }
    // Vortex.
    ship(T / "staging/Bass Mod-1-0", A); ship(T / "staging/Whale \xC3\xA6", B);
    put(T / "Data/vortex.deployment.json", "{\"instance\":\"x\",\"stagingPath\" : \"" + (T / "staging").generic_string() + "\",\n\"files\":[{\"relPath\":\"a\\\\b.txt\",\"source\":\"Bass Mod-1-0\",\"time\":1},{\"source\": \"Whale \\u00e6\"},{\"source\":\"Bass Mod-1-0\"},{\"source\":\"..\"},{\"source\":\"\"}]}");
    { auto m = vortexMods(T / "Data"); CHECK(m.problem.empty() && m.mods.size() == 2); auto c = findCopies(m, {}, [](const S&) {}); CHECK(c.list.size() == 2 && c.list[0].label == "mod Bass Mod-1-0"); }
    put(T / "Data2/vortex.deployment.json", "{\"files\":[{\"source\":\"a"); CHECK(!vortexMods(T / "Data2").problem.empty()); CHECK(!vortexMods(T / "none").problem.empty());
    // Archives: all four kinds, the game's own as reference only, damaged ones.
    int k = 0;
    for (bool pack : {false, true}) for (bool names : {false, true}) {
        const S long1 = *A.data + S(60, '\n'), long2 = *A.sets + S(60, '\n');
        const S a = bsa({{"AnimationDataSingleFile.txt", long1}, {"animationsetdatasinglefile.txt", long2}, {"other.txt", S(80, 'x')}}, pack, names); const fs::path p = T / ("a" + std::to_string(k++) + ".bsa"); put(p, a);
        CHECK(readArchived(p, "meshes\\animationdatasinglefile.txt") == long1); CHECK(readArchived(p, "meshes\\animationsetdatasinglefile.txt") == long2); CHECK(!readArchived(p, "meshes\\no.txt") && !readArchived(p, "x\\other.txt"));
        auto c = findCopies({}, {p}, [](const S&) {}); CHECK(c.list.size() == 1 && !c.vanilla.data); CHECK(run(c) == Two(*A.data, *A.sets));
        put(T / "Skyrim - Animations.bsa", a); c = findCopies({}, {T / "Skyrim - Animations.bsa"}, [](const S&) {}); CHECK(c.list.empty() && c.vanilla.data && c.vanilla.sets);
        for (size_t i = 0; i < a.size(); i += 3) { put(p, a.substr(0, i)); auto d = findCopies({}, {p}, [](const S&) {}); CHECK(run(d).first == D || run(d) == Two(*A.data, *A.sets) || run(d) == Two(*A.data, E)); }
        for (size_t i = 0; i < a.size(); ++i) { auto x = a; x[i] = char(x[i] ^ (i % 2 ? 0xff : 0x41)); put(p, x); findCopies({}, {p}, [](const S&) {}); CHECK(true); }
    }
    // The real files of the game, if a folder is given: a copy with a new creature in front of the real winning files.
    if (v[1]) {
        auto rd = readWhole(fs::path(v[1]) / "animationdatasinglefile.txt"), rs = readWhole(fs::path(v[1]) / "animationsetdatasinglefile.txt"); CHECK(rd && rs);
        files = {{FD, *rd}, {FS, *rs}}; CHECK(run({{{"same", rd, rs}}, {}}) == Two(*rd, *rs)); CHECK(!logged("other data") && !logged("ERROR") && !logged("added"));
        auto r = run({{A, B}, {}}); CHECK(r.first.size() > rd->size() && logged("added bass") && logged("added whale"));
        files = {{FD, D}, {FS, E}}; r = run({{{"game", rd, rs}}, {}}); int n = 0; for (auto& l : logs) { CHECK(l.find("ERROR") == S::npos); n += l.find("animation data: added") == 0; } CHECK(n == 419);  // every project of the game passes the strict check; 10 of the 429 names occur twice
    }
    CHECK(liveStreams == 0); fs::remove_all(T);
    std::cout << total - bad << "/" << total << " full file checks passed\n"; return bad != 0;
}
