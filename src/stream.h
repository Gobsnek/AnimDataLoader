// A read-only in-memory file with the binary layout of the game's BSResource::Stream (SkyrimSE 1.7.104).
// The function table is built by hand because g++ lays out virtual destructors differently from MSVC.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>

namespace adl {
struct Stream;
struct StreamVtbl {
    void* (*destroy)(Stream*, uint32_t flags);
    int (*open)(Stream*);
    void (*close)(Stream*);
    uint64_t (*key)(const Stream*);
    int (*info)(Stream*, void*);
    void (*clone)(const Stream*, Stream** out);
    int (*read)(const Stream*, void* buf, uint64_t n, uint64_t* done);
    int (*write)(const Stream*, const void* buf, uint64_t n, uint64_t* done);
    int (*seek)(const Stream*, int64_t offset, int mode, uint64_t* pos);
    int (*setEnd)(const Stream*);
    bool (*name)(const Stream*, void* out);
    int (*createAsync)(const Stream*, void* out);
};
struct Stream {
    const StreamVtbl* vtbl;
    uint32_t totalSize;
    uint32_t pad0;
    std::atomic<uint32_t> flags;  // low 12 bits flags, the rest is the reference count
    uint32_t pad1;
};
static_assert(sizeof(Stream) == 0x18 && offsetof(Stream, totalSize) == 8 && offsetof(Stream, flags) == 0x10);
constexpr uint32_t kRef = 0x1000;
constexpr int kUnsupported = 8;

inline void release(Stream* s) {
    if (s && ((s->flags.fetch_sub(kRef) - kRef) & ~(kRef - 1)) == 0) s->vtbl->destroy(s, 1);
}

struct Ref {  // owns one reference
    Stream* s = nullptr;
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() { release(s); }
};

struct MemoryStream : Stream {
    std::shared_ptr<const std::string> text;
    mutable uint64_t pos = 0;
};
inline std::atomic<int> liveStreams{0};
const StreamVtbl* memoryVtbl();

inline Stream* makeStream(std::shared_ptr<const std::string> text) {
    auto* s = new MemoryStream;
    s->vtbl = memoryVtbl();
    s->totalSize = uint32_t(text->size());
    s->pad0 = s->pad1 = 0;
    s->flags = kRef;
    s->text = std::move(text);
    ++liveStreams;
    return s;
}
inline const StreamVtbl* memoryVtbl() {
    using M = MemoryStream;
    // table[0] stands where MSVC keeps the type information pointer.
    static const struct { const void* rtti; StreamVtbl v; } t{nullptr, {
        [](Stream* s, uint32_t f) -> void* { if (f & 1) { delete static_cast<M*>(s); --liveStreams; } return s; },
        [](Stream* s) { static_cast<M*>(s)->pos = 0; return 0; },
        [](Stream*) {},
        [](const Stream*) -> uint64_t { return 0; },
        [](Stream*, void*) { return kUnsupported; },
        [](const Stream* s, Stream** out) {
            Stream* n = nullptr;
            try { n = makeStream(static_cast<const M*>(s)->text); } catch (...) {}
            Stream* old = *out;
            *out = n;
            release(old);
        },
        [](const Stream* s, void* buf, uint64_t n, uint64_t* done) {
            auto* m = static_cast<const M*>(s);
            uint64_t left = m->text->size() - m->pos;
            if (n > left) n = left;
            std::memcpy(buf, m->text->data() + m->pos, size_t(n));
            m->pos += n;
            *done = n;
            return 0;
        },
        [](const Stream*, const void*, uint64_t, uint64_t* done) { *done = 0; return kUnsupported; },
        [](const Stream* s, int64_t off, int mode, uint64_t* pos) {
            auto* m = static_cast<const M*>(s);
            int64_t size = int64_t(m->text->size()), p = mode == 0 ? off : mode == 1 ? int64_t(m->pos) + off : mode == 2 ? size + off : int64_t(m->pos);
            m->pos = uint64_t(p < 0 ? 0 : p > size ? size : p);
            *pos = m->pos;
            return 0;
        },
        [](const Stream*) { return kUnsupported; },
        [](const Stream*, void*) { return false; },
        [](const Stream*, void*) { return kUnsupported; },
    }};
    return &t.v;
}
}  // namespace adl
