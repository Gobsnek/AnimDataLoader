#include "sources.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>

namespace adl {
namespace {
[[noreturn]] void fail(const char* m) { throw std::runtime_error(m); }
constexpr const char* kData = "meshes\\animationdatasinglefile.txt";
constexpr const char* kSets = "meshes\\animationsetdatasinglefile.txt";
constexpr uint64_t kMax = 256u << 20;

std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

void putUtf8(std::string& o, uint32_t c) {
    if (c < 0x80) o += char(c);
    else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
}
uint32_t hex(const std::string& s, size_t& i, size_t most) {
    uint32_t v = 0;
    for (size_t n = 0; n < most && i < s.size() && std::isxdigit((unsigned char)s[i]); ++n, ++i) v = v * 16 + uint32_t(s[i] <= '9' ? s[i] - '0' : (s[i] | 32) - 'a' + 10);
    return v;
}
// Joins the two halves of a UTF-16 pair; both Qt and JSON write characters above FFFF that way.
struct Units {
    std::string& o;
    uint32_t high = 0;
    void add(uint32_t c) {
        if (c >= 0xD800 && c < 0xDC00) { high = c; return; }
        if (c >= 0xDC00 && c < 0xE000) { if (high) putUtf8(o, 0x10000 + ((high - 0xD800) << 10) + (c - 0xDC00)); high = 0; return; }
        high = 0; putUtf8(o, c);
    }
};

// A value as Qt writes it to an INI file: optional quotes, \\ and \x escapes, @ByteArray(...) for UTF-8 bytes.
std::string qtValue(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.pop_back();
    if (s.size() > 1 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    const bool bytes = s.rfind("@ByteArray(", 0) == 0 && s.back() == ')';
    if (bytes) s = s.substr(11, s.size() - 12);
    std::string o;
    Units u{o};
    for (size_t i = 0; i < s.size();) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i++]; continue; }
        const char e = s[i + 1];
        i += 2;
        if (e == 'x') { const uint32_t c = hex(s, i, 8); if (bytes) o += char(c); else u.add(c); }
        else if (e == 'n') o += '\n';
        else if (e == 't') o += '\t';
        else if (e == 'r') o += '\r';
        else o += e;
    }
    return o;
}

std::string iniValue(const std::string& text, const std::string& section, const std::string& key) {
    std::string now;
    for (auto l : splitLines(text)) {
        if (!l.empty() && l[0] == '[') { now = l.substr(1, l.find(']') - 1); continue; }
        const auto k = l.find('=');
        if (now == section && k != std::string::npos && l.substr(0, k) == key) return qtValue(l.substr(k + 1));
    }
    return {};
}

// Reads the JSON string that starts at the quote s[i], and moves i behind it.
std::string jsonString(const std::string& s, size_t& i) {
    std::string o;
    Units u{o};
    for (++i; i < s.size() && s[i] != '"';) {
        if (s[i] != '\\') { o += s[i++]; continue; }
        if (++i >= s.size()) break;
        const char e = s[i++];
        if (e == 'u') u.add(hex(s, i, 4));
        else o += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
    }
    ++i;
    return o;
}

// A plain folder name, so that nothing outside the mods folder is read.
bool plainName(const std::string& n) { return !n.empty() && n != "." && n != ".." && n.find_first_of("/\\:") == std::string::npos; }

struct Bytes {
    const std::string& s;
    size_t i = 0;
    template <class T> T get() { if (s.size() - i < sizeof(T)) fail("archive ends too early"); T v; std::memcpy(&v, s.data() + i, sizeof v); i += sizeof v; return v; }
};
std::string part(std::ifstream& f, uint64_t at, uint64_t n) {
    if (n > kMax) fail("part of the archive is too large");
    std::string s(size_t(n), '\0');
    f.seekg(std::streamoff(at));
    if (!f.read(s.data(), std::streamsize(n))) fail("archive ends too early");
    return s;
}
}  // namespace

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string utf8(const fs::path& p) { auto u = p.u8string(); return {u.begin(), u.end()}; }

std::optional<std::string> readWhole(const fs::path& p) {
    std::error_code e;
    const auto n = fs::file_size(p, e);
    if (e || n > kMax) return {};
    std::ifstream f(p, std::ios::binary);
    std::string s(size_t(n), '\0');
    if (!f || (n && !f.read(s.data(), std::streamsize(n)))) return {};
    return s;
}

ModFolders mo2Mods(const fs::path& instance) {
    ModFolders r;
    const auto ini = readWhole(instance / "ModOrganizer.ini");
    if (!ini) { r.problem = "no ModOrganizer.ini in " + utf8(instance); return r; }
    std::string base = iniValue(*ini, "Settings", "base_directory");
    if (base.empty()) base = utf8(instance);
    auto dir = [&](const char* key, const char* standard) {
        std::string v = iniValue(*ini, "Settings", key);
        if (v.empty()) v = std::string("%BASE_DIR%/") + standard;
        if (auto i = v.find("%BASE_DIR%"); i != std::string::npos) v.replace(i, 10, base);
        return fromUtf8(v);
    };
    const auto mods = dir("mod_directory", "mods");
    std::string profile = iniValue(*ini, "General", "selected_profile");
    if (!plainName(profile)) { r.problem = "no selected profile in ModOrganizer.ini"; return r; }
    const auto list = readWhole(dir("profiles_directory", "profiles") / fromUtf8(profile) / "modlist.txt");
    if (!list) { r.problem = "no modlist.txt for the profile " + profile; return r; }
    r.mods.emplace_back("the overwrite folder", dir("overwrite_directory", "overwrite"));
    for (auto l : splitLines(*list)) {
        if (l.empty() || l[0] != '+') continue;
        l.erase(0, 1);
        while (!l.empty() && l.back() == ' ') l.pop_back();
        if (plainName(l)) r.mods.emplace_back("mod " + l, mods / fromUtf8(l));
    }
    return r;
}

ModFolders vortexMods(const fs::path& data) {
    ModFolders r;
    const auto json = readWhole(data / "vortex.deployment.json");
    if (!json) { r.problem = "no vortex.deployment.json"; return r; }
    std::string staging;
    std::set<std::string> names;
    // Only two kinds of string values matter, so the text is scanned for "key": "value" without building a tree.
    for (size_t i = 0; i < json->size();) {
        if ((*json)[i] != '"') { ++i; continue; }
        const std::string key = jsonString(*json, i);
        while (i < json->size() && std::isspace((unsigned char)(*json)[i])) ++i;
        if (i >= json->size() || (*json)[i] != ':') continue;
        ++i;
        while (i < json->size() && std::isspace((unsigned char)(*json)[i])) ++i;
        if (i >= json->size() || (*json)[i] != '"') continue;
        std::string value = jsonString(*json, i);
        if (key == "stagingPath") staging = std::move(value);
        else if (key == "source" && plainName(value)) names.insert(std::move(value));
    }
    if (staging.empty()) { r.problem = "vortex.deployment.json names no staging folder"; return r; }
    for (auto& n : names) r.mods.emplace_back("mod " + n, fromUtf8(staging) / fromUtf8(n));
    return r;
}

std::string lz4Frame(const std::string& in, size_t size) {
    auto at = [&](size_t i) -> uint32_t { if (i >= in.size()) fail("compressed data ends too early"); return uint8_t(in[i]); };
    auto u32 = [&](size_t i) { return at(i) | at(i + 1) << 8 | at(i + 2) << 16 | at(i + 3) << 24; };
    if (size > kMax || u32(0) != 0x184D2204) fail("not an LZ4 frame");
    const uint32_t flags = at(4);
    size_t i = 7 + (flags & 8 ? 8 : 0) + (flags & 1 ? 4 : 0);
    std::string o;
    o.reserve(size);
    for (;;) {
        const uint32_t head = u32(i), n = head & 0x7fffffff;
        i += 4;
        if (!head) break;
        const size_t end = i + n;
        if (end > in.size()) fail("compressed data ends too early");
        if (head >> 31) { o.append(in, i, n); i = end; }
        while (i < end) {
            const uint32_t token = at(i++);
            size_t lit = token >> 4, len = token & 15;
            if (lit == 15) for (uint32_t c = 255; c == 255;) lit += c = at(i++);
            if (lit > end - std::min(i, end) || o.size() + lit > size) fail("damaged compressed data");
            o.append(in, i, lit);
            i += lit;
            if (i >= end) break;
            const size_t back = at(i) | at(i + 1) << 8;
            i += 2;
            if (len == 15) for (uint32_t c = 255; c == 255;) len += c = at(i++);
            len += 4;
            if (!back || back > o.size() || o.size() + len > size) fail("damaged compressed data");
            for (size_t k = 0; k < len; ++k) o += o[o.size() - back];
        }
        if (o.size() > size) fail("damaged compressed data");
        if (flags & 16) i += 4;
    }
    if (o.size() != size) fail("damaged compressed data");
    return o;
}

std::optional<std::string> readArchived(const fs::path& bsa, const std::string& path) {
    std::ifstream f(bsa, std::ios::binary);
    if (!f) return {};
    const std::string h = part(f, 0, 36);
    Bytes b{h};
    if (b.get<uint32_t>() != 0x00415342 || b.get<uint32_t>() != 105) return {};  // not a Skyrim SE archive
    const uint32_t start = b.get<uint32_t>(), flags = b.get<uint32_t>(), folders = b.get<uint32_t>(), files = b.get<uint32_t>(),
                   folderNames = b.get<uint32_t>(), fileNames = b.get<uint32_t>();
    if ((flags & 3) != 3) return {};  // no names to look for
    const uint64_t blocks = uint64_t(folders) * 25 + folderNames + uint64_t(files) * 16;
    const std::string index = part(f, start, blocks + fileNames);
    const auto cut = path.find_last_of('\\');
    const std::string folder = path.substr(0, cut), file = path.substr(cut + 1);
    Bytes d{index}, r{index, size_t(folders) * 24}, n{index, size_t(blocks)};
    auto name = [&] { const auto e = index.find('\0', n.i); if (e == std::string::npos) fail("archive ends too early"); auto s = index.substr(n.i, e - n.i); n.i = e + 1; return s; };
    for (uint32_t k = 0; k < folders; ++k) {
        d.get<uint64_t>();
        const uint32_t count = d.get<uint32_t>();
        d.i += 12;
        const uint8_t len = r.get<uint8_t>();
        if (!len || index.size() - r.i < len) fail("damaged folder name");
        const bool here = lower(index.substr(r.i, len - 1u)) == folder;
        r.i += len;
        for (uint32_t j = 0; j < count; ++j) {
            r.get<uint64_t>();
            uint32_t size = r.get<uint32_t>();
            const uint32_t at = r.get<uint32_t>();
            if (lower(name()) != file || !here) continue;
            const bool packed = bool(flags & 4) != bool(size >> 30 & 1);
            size &= 0x3fffffff;
            std::string s = part(f, at, size);
            if (flags & 0x100) { if (s.empty() || s.size() < 1u + uint8_t(s[0])) fail("damaged file"); s.erase(0, 1u + uint8_t(s[0])); }
            if (!packed) return s;
            Bytes p{s};
            const uint32_t full = p.get<uint32_t>();
            return lz4Frame(s.substr(4), full);
        }
    }
    return {};
}

Copies findCopies(const ModFolders& mods, const std::vector<fs::path>& archives, const Log& log) {
    Copies r;
    auto add = [&](FullCopy c) {
        if (!c.data && !c.sets) return;
        for (auto& o : r.list) if (o.data == c.data && o.sets == c.sets) return;
        log("full files: found in " + c.label);
        r.list.push_back(std::move(c));
    };
    for (auto& [label, dir] : mods.mods) add({label, readWhole(dir / "meshes" / "animationdatasinglefile.txt"), readWhole(dir / "meshes" / "animationsetdatasinglefile.txt")});
    for (auto& a : archives) {
        const std::string name = utf8(a.filename());
        try {
            FullCopy c{"archive " + name, readArchived(a, kData), readArchived(a, kSets)};
            if (lower(name).rfind("skyrim - ", 0) == 0) { if (c.data) r.vanilla.data = std::move(c.data); if (c.sets) r.vanilla.sets = std::move(c.sets); }
            else add(std::move(c));
        } catch (const std::exception& e) { log("full files: could not read archive " + name + ": " + e.what()); }
    }
    return r;
}
}  // namespace adl
