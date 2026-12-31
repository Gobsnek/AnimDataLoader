#include "merge.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace adl {
namespace {
using Lines = std::vector<std::string>;
// The game's line buffers are 260 (names), 512 (sets), 1024 (data), 64 (speed, crops, event count) and 128 bytes
// (motion). Three bytes go to \r, \n and the terminator. A longer line would be split and shift all that follows.
constexpr size_t kNameMax = 257, kSetMax = 509, kDataMax = 1021, kSmallMax = 61, kMotionMax = 125;
constexpr long kCountMax = 65535;  // the game keeps these counts in 16 bits

[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

long toInt(const std::string& s, long lo, long hi, const char* what) {
    char* e = nullptr;
    long long v = std::strtoll(s.c_str(), &e, 10);
    while (*e == ' ' || *e == '\t') ++e;
    if (s.empty() || *e || e == s.c_str() || v < lo || v > hi) fail(std::string("bad ") + what + ": '" + s.substr(0, 60) + "'");
    return long(v);
}

void checkFloats(const std::string& s, int n, const char* what) {
    // Exactly one space between numbers: the game searches for the spaces and crashes if one is missing.
    const char* p = s.c_str();
    for (int k = 0; k < n; ++k) {
        char* e = nullptr;
        if (!std::isdigit((unsigned char)*p) && *p != '-' && *p != '.') fail(std::string("bad ") + what + ": '" + s.substr(0, 60) + "'");
        const double v = std::strtod(p, &e);
        if (e == p || *e != (k + 1 < n ? ' ' : '\0')) fail(std::string("bad ") + what + ": '" + s.substr(0, 60) + "'");
        if (!std::isfinite(v) || std::fabs(v) > 3.4e38) fail(std::string("number out of range in ") + what);
        p = e + 1;
    }
}

struct Cursor {
    const Lines& l;
    size_t i = 0;
    const std::string& next(const char* what) {
        if (i >= l.size()) fail(std::string("file ends where ") + what + " was expected");
        return l[i++];
    }
    long count(const char* what, long hi = 10000000) { return toInt(next(what), 0, hi, what); }
    const std::string& text(const char* what) {
        const auto& s = next(what);
        if (s.empty()) fail(std::string("empty line where ") + what + " was expected");
        return s;
    }
};

void checkLengths(const Lines& l, size_t max) {
    for (auto& s : l) {
        if (s.size() > max) fail("line too long for the game: '" + s.substr(0, 60) + "...'");
        // A stray \r at the start makes the game skip the line.
        for (unsigned char c : s) if (c < 32) fail("control character in a line");
    }
}

void stripBlankEnd(Lines& l) { while (!l.empty() && l.back().empty()) l.pop_back(); }

// The game reads three lines per animation file from version 3 on and one before that.
void walkSetBlock(Cursor& c, bool isNew, Lines* attackClips = nullptr) {
    long version = 0;
    if (c.i < c.l.size() && !c.l[c.i].empty() && c.l[c.i][0] == 'V') version = toInt(c.next("version").substr(1), 0, 1000, "version");
    if (isNew && version != 3) fail("the first line must be V3");
    for (long n = c.count("trigger count"); n > 0; --n) c.next("trigger");
    for (long n = c.count("condition count"); n > 0; --n) {
        c.next("condition name");
        toInt(c.next("condition minimum"), -2147483647L, 2147483647L, "condition minimum");
        toInt(c.next("condition maximum"), -2147483647L, 2147483647L, "condition maximum");
    }
    for (long n = c.count("attack count"); n > 0; --n) {
        c.next("attack event");
        toInt(c.next("attack flag"), -2147483647L, 2147483647L, "attack flag");
        for (long k = c.count("attack clip count"); k > 0; --k) {
            const auto& s = c.next("attack clip");
            if (attackClips) attackClips->push_back(s);
        }
    }
    for (long n = c.count("animation file count"); n > 0; --n)
        for (int k = 0; k < (version >= 3 ? 3 : 1); ++k) {
            if (version < 3) { c.next("animation file"); continue; }
            const auto& s = c.next("animation file hash");
            if (s.empty() || s.size() > 10 || (s.size() > 1 && s[0] == '0') || s.find_first_not_of("0123456789") != std::string::npos ||
                std::strtoull(s.c_str(), nullptr, 10) > 0xffffffffull) fail("bad animation file hash: '" + s.substr(0, 60) + "'");
            if (k == 2 && s != "7891816") fail("animation file type is not hkx (7891816): '" + s + "'");
        }
}

struct Base {
    Lines lines, names;
    size_t body = 0;
    std::set<std::string> known;
};

Base readHead(const std::string& text) {
    Base b;
    b.lines = splitLines(text);
    Cursor c{b.lines};
    for (long n = c.count("project count", kCountMax); n > 0; --n) {
        b.names.push_back(c.text("project name"));
        b.known.insert(lower(b.names.back()));
    }
    b.body = c.i;
    return b;
}

void walkSets(const Base& b) {
    Cursor c{b.lines, b.body};
    for (auto& name : b.names) {
        try {
            long n = c.count("set count", kCountMax);
            for (long k = 0; k < n; ++k) c.text("set name");
            for (long k = 0; k < n; ++k) walkSetBlock(c, false);
        } catch (const std::exception& e) { fail(name + ": " + e.what()); }
    }
    if (c.i != b.lines.size()) fail("unexpected text after the last project");
}

std::string build(const Base& b, const Lines& names, const Lines& extra) {
    std::string o;
    size_t size = 64;
    for (auto& s : b.lines) size += s.size() + 2;
    for (auto& s : extra) size += s.size() + 2;
    o.reserve(size + names.size() * 128);
    // Always \r\n: the game skips a blank line that holds \r but takes a truly empty one as the end of a project.
    auto put = [&](const std::string& s) { o += s; o += "\r\n"; };
    put(std::to_string(b.names.size() + names.size()));
    for (auto& s : b.names) put(s);
    for (auto& s : names) put(s);
    for (size_t i = b.body; i < b.lines.size(); ++i) put(b.lines[i]);
    for (auto& s : extra) put(s);
    return o;
}

void append(Lines& a, const Lines& b) { a.insert(a.end(), b.begin(), b.end()); }

// One project at a time: an error in one creature must never affect another.
template <class Make>
Result mergeWith(Base& b, const Lines& projects, const Log& log, const char* file, Make make) {
    Result r;
    Lines names, extra;
    for (auto& p : projects) {
        try {
            Lines block;
            std::string entry = make(p, block);
            if (entry.empty()) { log(std::string(file) + ": " + p + " has no set files, so it gets no attacks"); continue; }
            if (entry.size() > kNameMax) fail("project name too long");
            if (b.known.count(lower(entry))) {
                r.present.push_back(p);
                log(std::string(file) + ": " + p + " is already in the single file, left as it is");
                continue;
            }
            if (b.names.size() + names.size() + 1 > size_t(kCountMax)) fail("too many projects");
            // Everything that can throw comes first, so a project is added whole or not at all.
            r.added.reserve(r.added.size() + 1);
            names.reserve(names.size() + 1);
            extra.reserve(extra.size() + block.size());
            std::string copy = p;
            const std::string message = std::string(file) + ": added " + p + " (" + std::to_string(block.size()) + " lines)";
            b.known.insert(lower(entry));
            names.push_back(std::move(entry));
            for (auto& s : block) extra.push_back(std::move(s));
            r.added.push_back(std::move(copy));
            try { log(message); } catch (...) {}
        } catch (const std::exception& e) {
            r.failed.push_back(p);
            log(std::string(file) + ": ERROR, skipped " + p + ": " + e.what());
        }
    }
    r.text = build(b, names, extra);
    r.ok = true;
    return r;
}

Lines load(const ReadFile& read, const std::string& path) {
    auto t = read(path);
    if (!t) fail("missing file " + path);
    if (t->find('\0') != std::string::npos) fail("not a text file: " + path);
    if (t->size() >= 3 && t->compare(0, 3, "\xEF\xBB\xBF") == 0) t->erase(0, 3);
    auto l = splitLines(*t);
    stripBlankEnd(l);
    if (l.empty()) fail("empty file " + path);
    return l;
}

// The set files of one project. False if it has none, which is normal for things that do not attack.
bool loadSets(const std::string& p, const ReadFile& read, Lines& out) {
    const std::string dir = "Meshes/AnimationSetData/" + p + "Data/";
    if (!read(dir + p + ".txt")) return false;
    Lines idx = load(read, dir + p + ".txt");
    checkLengths(idx, kNameMax);
    if (idx.size() > size_t(kCountMax)) fail("too many sets");
    out.push_back(std::to_string(idx.size()));
    append(out, idx);
    for (auto& f : idx) {
        if (f.size() < 5 || lower(f.substr(f.size() - 4)) != ".txt" || !validName(f)) fail("bad set name '" + f.substr(0, 60) + "'");
        Lines s = load(read, dir + f);
        checkLengths(s, kSetMax);
        Cursor k{s};
        try {
            walkSetBlock(k, true);
            if (k.i != s.size()) fail("unexpected text at the end");
        } catch (const std::exception& e) { fail(f + ": " + e.what()); }
        append(out, s);
    }
    return true;
}
}  // namespace

Lines splitLines(const std::string& t) {
    Lines l;
    for (size_t i = 0; i < t.size();) {
        size_t e = t.find('\n', i), n = e == std::string::npos ? t.size() : e;
        size_t k = n > i && t[n - 1] == '\r' ? n - 1 : n;
        l.push_back(t.substr(i, k - i));
        i = n + 1;
    }
    return l;
}

bool validName(const std::string& s) {
    if (s.empty() || s.size() > 100 || s.front() == ' ' || s.back() == ' ' || s.front() == '.' || s.back() == '.') return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c < 128 && (std::isalnum(c) || c == '_' || c == '-' || c == ' ' || c == '.'); });
}

Lines parseManifest(const std::string& text, const Log& log) {
    Lines out;
    std::string t = text;
    if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) t.erase(0, 3);
    for (auto s : splitLines(t)) {
        s = s.substr(0, s.find('#'));
        while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
        size_t i = 0;
        while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
        s.erase(0, i);
        if (s.empty()) continue;
        if (s.size() > 4 && lower(s.substr(s.size() - 4)) == ".txt") s.resize(s.size() - 4);
        if (validName(s)) out.push_back(s);
        else log("manifest: ignored invalid project name '" + s.substr(0, 60) + "'");
    }
    return out;
}

void checkDataBlock(const Lines& b, bool& motion) {
    checkLengths(b, kDataMax);
    Cursor c{b};
    toInt(c.next("project flag"), 1, 1, "project flag");
    for (long n = c.count("file count"); n > 0; --n) c.text("behavior file");
    motion = toInt(c.next("motion flag"), 0, 1, "motion flag") == 1;
    if (!motion && c.i < b.size()) fail("clips after a motion flag of 0, which the game would not read");
    auto small = [&](const char* what) -> const std::string& {
        const auto& s = c.next(what);
        if (s.size() > kSmallMax) fail(std::string("line too long for the game: ") + what);
        return s;
    };
    while (c.i < b.size()) {
        const std::string name = c.text("clip name");
        if (name[0] == '#') fail("clip name starts with #, which the game takes as a comment");
        try {
            toInt(c.next("motion number"), 0, kCountMax, "motion number");
            checkFloats(small("playback speed"), 1, "playback speed");
            checkFloats(small("crop start"), 1, "crop start");
            checkFloats(small("crop end"), 1, "crop end");
            for (long n = toInt(small("event count"), 0, 10000000, "event count"); n > 0; --n) {
                const auto& e = c.text("clip event");
                auto k = e.find(':');  // like the game; a second colon then fails the number check
                if (k == std::string::npos || k == 0) fail("bad clip event: '" + e.substr(0, 60) + "'");
                checkFloats(e.substr(k + 1), 1, "event time");
            }
            if (!c.next("blank line after a clip").empty()) fail("no blank line after the clip");
        } catch (const std::exception& e) { fail("clip " + name + ": " + e.what()); }
    }
}

void checkMotionBlock(const Lines& b) {
    checkLengths(b, kMotionMax);
    Cursor c{b};
    while (c.i < b.size()) {
        const std::string id = c.text("motion number");
        try {
            toInt(id, 0, kCountMax, "motion number");
            checkFloats(c.next("duration"), 1, "duration");
            for (long n = c.count("translation count"); n > 0; --n) checkFloats(c.next("translation"), 4, "translation");
            for (long n = c.count("rotation count"); n > 0; --n) checkFloats(c.next("rotation"), 5, "rotation");
            if (!c.next("blank line after a motion").empty()) fail("no blank line after the motion");
        } catch (const std::exception& e) { fail("motion " + id + ": " + e.what()); }
    }
}

Result mergeData(const std::string& base, const Lines& projects, const ReadFile& read, const Log& log) {
    try {
        Base b = readHead(base);
        Cursor c{b.lines, b.body};
        for (auto& name : b.names) {
            size_t n = size_t(c.count("block length", kCountMax)), s = c.i;
            if (n < 3 || s + n > b.lines.size()) fail("bad block length for " + name);
            long files = toInt(b.lines[s + 1], 0, long(n) - 3, "file count");
            c.i = s + n;
            if (toInt(b.lines[s + 2 + size_t(files)], 0, 1, "motion flag") == 1) {
                size_t m = size_t(c.count("motion block length", kCountMax));
                if (c.i + m > b.lines.size()) fail("bad motion block length for " + name);
                c.i += m;
            }
        }
        if (c.i != b.lines.size()) fail("unexpected text after the last project");
        return mergeWith(b, projects, log, "animation data", [&](const std::string& p, Lines& out) {
            Lines m, d = load(read, "Meshes/AnimationData/" + p + ".txt");
            // Every clip and motion ends with a blank line; editors often drop the last one.
            if (d.size() > 1 && d.size() > 3 + size_t(toInt(d[1], 0, kCountMax, "file count"))) d.push_back("");
            bool motion = false;
            checkDataBlock(d, motion);
            if (d.size() > size_t(kCountMax)) fail("more than 65535 lines");
            out.push_back(std::to_string(d.size()));
            append(out, d);
            if (motion) {
                m = load(read, "Meshes/AnimationData/BoundAnims/Anims_" + p + ".txt");
                m.push_back("");
                checkMotionBlock(m);
                if (m.size() > size_t(kCountMax)) fail("more than 65535 motion lines");
                out.push_back(std::to_string(m.size()));
                append(out, m);
            }
            // Check the set files now: a creature is added to both files or to neither.
            Lines sets;
            try { loadSets(p, read, sets); } catch (const std::exception& e) { fail(std::string("set files: ") + e.what()); }
            for (auto& w : crossCheck(d, m, sets)) try { log("animation data: WARNING, " + p + ": " + w); } catch (...) {}
            return p + ".txt";
        });
    } catch (const std::exception& e) {
        log(std::string("animation data: ERROR, the installed single file is not valid, nothing added: ") + e.what());
        return {};
    }
}

// All three have passed the checks above, so the walks cannot run off the end.
Lines crossCheck(const Lines& data, const Lines& motion, const Lines& sets) {
    Lines out;
    std::set<std::string> clips, warned;
    std::set<long> motions;
    auto warn = [&](const std::string& s) { if (warned.insert(s).second) out.push_back(s); };
    Cursor m{motion};
    while (m.i < motion.size()) {
        const std::string id = m.next("motion number");
        if (!motions.insert(toInt(id, 0, kCountMax, "motion number")).second) warn("motion number " + id + " is there twice");
        m.next("duration");
        for (int k = 0; k < 2; ++k) for (long n = m.count("key count"); n > 0; --n) m.next("key");
        m.next("blank line");
    }
    Cursor c{data};
    c.next("project flag");
    for (long n = c.count("file count"); n > 0; --n) c.next("file");
    const bool hasMotion = c.next("motion flag") == "1";
    while (c.i < data.size()) {
        const std::string name = c.next("clip name"), id = c.next("motion number");
        if (!clips.insert(lower(name)).second) warn("clip " + name + " is there twice");
        if (hasMotion && !motions.count(toInt(id, 0, kCountMax, "motion number"))) warn("clip " + name + " uses motion number " + id + ", which is not in the BoundAnims file");
        for (int k = 0; k < 3; ++k) c.next("speed and crops");
        for (long n = c.count("event count"); n > 0; --n) c.next("event");
        c.next("blank line");
    }
    if (sets.empty()) return out;
    Cursor s{sets};
    Lines attacks;
    const long n = s.count("set count");
    for (long k = 0; k < n; ++k) s.next("set name");
    for (long k = 0; k < n; ++k) walkSetBlock(s, true, &attacks);
    // The game ignores case here: the slaughterfish and others differ in case only.
    for (auto& a : attacks)
        if (!clips.count(lower(a))) {
            const bool other = clips.count(lower(a) + ".hkx") || (a.size() > 4 && clips.count(lower(a.substr(0, a.size() - 4))));
            warn("attack clip " + a + " is not a clip name in the AnimationData file" + (other ? ", only with a different ending: write both the same, with or without .hkx" : ""));
        }
    return out;
}

bool checkSetBase(const std::string& base, const Log& log) {
    try { walkSets(readHead(base)); return true; } catch (const std::exception& e) {
        log(std::string("animation sets: ERROR, the installed single file is not valid, nothing added to either file: ") + e.what());
        return false;
    }
}

Result mergeSet(const std::string& base, const Lines& projects, const ReadFile& read, const Log& log) {
    try {
        Base b = readHead(base);
        walkSets(b);
        return mergeWith(b, projects, log, "animation sets", [&](const std::string& p, Lines& out) {
            if (!loadSets(p, read, out)) return std::string();
            return p + "Data\\" + p + ".txt";
        });
    } catch (const std::exception& e) {
        log(std::string("animation sets: ERROR, the installed single file is not valid, nothing added: ") + e.what());
        return {};
    }
}
}  // namespace adl
