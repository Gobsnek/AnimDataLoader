// Redirects one 5-byte call instruction to our function.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace adl {
inline uint8_t* callTarget(const uint8_t* site) {
    if (*site != 0xE8) return nullptr;
    int32_t d;
    std::memcpy(&d, site + 1, 4);
    return const_cast<uint8_t*>(site) + 5 + d;
}
// Memory within reach of a 32-bit relative call.
inline uint8_t* allocNear(const uint8_t* site) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const intptr_t g = si.dwAllocationGranularity, at = reinterpret_cast<intptr_t>(site) & ~(g - 1);
    for (intptr_t d = g; d < 0x70000000; d += g)
        for (intptr_t p : {at - d, at + d})
            if (p > 0x10000)
                if (void* m = VirtualAlloc(reinterpret_cast<void*>(p), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<uint8_t*>(m);
    return nullptr;
}
// Writes "jmp [target]" at stub.
inline void writeStub(uint8_t* stub, const void* target) {
    const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(stub, j, 6);
    std::memcpy(stub + 6, &target, 8);
}
// Redirects both calls or neither. The steps that can fail come before the first change, and both are undone if the
// result is not as expected. "tamper" lets a test interfere before that check.
inline bool patchBoth(uint8_t* a, const uint8_t* stubA, uint8_t* b, const uint8_t* stubB, void (*tamper)(uint8_t*) = nullptr) noexcept {
    const int64_t da = stubA - (a + 5), db = stubB - (b + 5);
    if (da != int32_t(da) || db != int32_t(db)) return false;
    DWORD oldA, oldB, t;
    if (!VirtualProtect(a, 5, PAGE_EXECUTE_READWRITE, &oldA)) return false;
    if (!VirtualProtect(b, 5, PAGE_EXECUTE_READWRITE, &oldB)) { VirtualProtect(a, 5, oldA, &t); return false; }
    const int32_t va = int32_t(da), vb = int32_t(db);
    int32_t wasA, wasB;
    std::memcpy(&wasA, a + 1, 4);
    std::memcpy(&wasB, b + 1, 4);
    std::memcpy(a + 1, &va, 4);
    std::memcpy(b + 1, &vb, 4);
    if (tamper) tamper(b);
    const bool ok = callTarget(a) == stubA && callTarget(b) == stubB;
    if (!ok) {  // leave a call alone that someone else has changed meanwhile
        if (callTarget(a) == stubA) std::memcpy(a + 1, &wasA, 4);
        if (callTarget(b) == stubB) std::memcpy(b + 1, &wasB, 4);
    }
    VirtualProtect(b, 5, oldB, &t);
    VirtualProtect(a, 5, oldA, &t);
    FlushInstructionCache(GetCurrentProcess(), a, 5);
    FlushInstructionCache(GetCurrentProcess(), b, 5);
    return ok;
}
}  // namespace adl
