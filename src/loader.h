// What happens when the game opens one of the two single files. Testable with a fake open function.
#pragma once
#include <mutex>
#include "merge.h"
#include "stream.h"

namespace adl {
using OpenFn = int (*)(const char* path, Stream** out, bool writable, void* location);  // 0 = success

inline std::optional<std::string> readAll(Stream* s) {
    struct Opened {  // closes and restores the flags, also after an exception
        Stream* s;
        explicit Opened(Stream* p) : s(p) { s->flags.fetch_or(8); }  // as the game's reader does for unbuffered use
        ~Opened() { s->flags.fetch_and(~0xEu); s->vtbl->close(s); }
    } guard(s);
    if (s->vtbl->open(s)) return {};
    std::string t;
    // The loose file reader may round a request up to 4096 bytes, so size and alignment matter.
    alignas(4096) char buf[65536];
    for (;;) {
        uint64_t n = 0;
        if (s->vtbl->read(s, buf, sizeof buf, &n) || n > sizeof buf || t.size() > (256u << 20)) return {};
        if (!n) break;
        t.append(buf, size_t(n));
    }
    if (t.size() != s->totalSize) return {};  // only known for certain once open
    return t;
}

class Loader {
public:
    OpenFn open = nullptr;
    std::vector<std::string> projects;
    Log log = [](const std::string&) {};

    // Replaces *out by the merged text. On any problem the game gets its own file, freshly opened.
    int openSingle(bool set, const char* path, Stream** out, bool writable, void* location) noexcept {
        if (!set) try { std::lock_guard lock(mutex); usable.clear(); } catch (...) {}  // nothing left over from an earlier load
        const int rc = open(path, out, writable, location);
        if (rc || !*out || writable) { say(set, "ERROR, the game could not open its single file"); return rc; }
        Stream* mine = nullptr;
        try {
            std::lock_guard lock(mutex);
            // Sets only for projects whose movement data is in, so no creature is half registered.
            const auto wanted = set ? usable : projects;
            if (!wanted.empty()) mine = merged(set, *out, wanted);
        } catch (...) { say(set, "ERROR, unexpected problem, nothing added"); }
        Stream* old = *out;
        *out = nullptr;
        release(old);
        if (mine) { *out = mine; return 0; }
        return open(path, out, writable, location);
    }

private:
    std::mutex mutex;
    std::vector<std::string> usable;

    void say(bool set, const char* text) noexcept {
        try { log(std::string(set ? "animation sets: " : "animation data: ") + text); } catch (...) {}
    }
    std::optional<std::string> readFile(const std::string& path) const {
        Ref r;
        if (open(path.c_str(), &r.s, false, nullptr) || !r.s) return {};
        return readAll(r.s);
    }
    Stream* merged(bool set, Stream* original, const std::vector<std::string>& wanted) {
        auto base = readAll(original);
        if (!base || base->empty()) { say(set, "ERROR, could not read the single file, nothing added"); return nullptr; }
        if (!set) {  // a set file the game cannot use would leave the creatures without attacks
            const auto sets = readFile("Meshes/AnimationSetDataSingleFile.txt");
            if (!sets) { say(true, "ERROR, could not read the single file, nothing added to either file"); return nullptr; }
            if (!checkSetBase(*sets, log)) return nullptr;
        }
        auto r = (set ? mergeSet : mergeData)(*base, wanted, [this](const std::string& p) { return readFile(p); }, log);
        if (!r.ok) return nullptr;
        std::vector<std::string> ok = r.present;
        ok.insert(ok.end(), r.added.begin(), r.added.end());
        Stream* s = r.added.empty() ? nullptr : makeStream(std::make_shared<const std::string>(std::move(r.text)));
        if (!set) usable.swap(ok);
        return s;
    }
};
}  // namespace adl
