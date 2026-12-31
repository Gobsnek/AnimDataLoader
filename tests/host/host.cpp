// Stand-in for the game: real plugin DLL, calls at the game's addresses, files from Data. host.exe PLUGIN.dll OUTPREFIX
#include "../../src/patch.h"
#include "../../src/stream.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace adl;
static uint8_t space[24 << 20];
static int fakeOpen(const char* p, Stream** o, bool, void*) {
    std::ifstream f(std::string("Data/") + p, std::ios::binary); if (!f) return 1;
    *o = makeStream(std::make_shared<const std::string>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>())); return 0;
}
int main(int, char** v) {
    auto* b = (uint8_t*)GetModuleHandleW(nullptr); uint8_t *a = b + 0x53ecbe, *s = b + 0x542db4, *o = b + 0xeceac0; DWORD old;
    if (a - 4 < space || o + 32 > space + sizeof space) return puts("layout"), 2;
    VirtualProtect(space, sizeof space, PAGE_EXECUTE_READWRITE, &old); writeStub(o, (void*)fakeOpen);
    for (auto* c : {a, s}) { const uint8_t f[] = {0x48,0x83,0xEC,0x28,0xE8,0,0,0,0,0x48,0x83,0xC4,0x28,0xC3}; memcpy(c - 4, f, sizeof f); int32_t d = int32_t(o - (c + 5)); memcpy(c + 1, &d, 4); }
    if (auto* first = getenv("PRELOAD")) printf("preload %d\n", LoadLibraryA(first) != nullptr);  // e.g. an empty usvfs_x64.dll in a Mod Organizer folder
    HMODULE m = LoadLibraryA(v[1]); if (!m) return printf("load failed %lu\n", GetLastError()), 3;
    auto* ver = (uint32_t*)GetProcAddress(m, "SKSEPlugin_Version"); printf("version data %u, plugin %u, name %s, runtime %08x\n", ver[0], ver[1], (char*)(ver + 2), *(uint32_t*)((char*)ver + 8 + 256 + 256 + 252 + 8));
    struct { uint32_t a, r, e, i; } bad{0x02030010, 0x01070103 << 0, 0, 0}, ok{0x02030010, 1u << 24 | 7u << 16 | 104u << 4, 0, 0};
    auto load = (bool (*)(void*))GetProcAddress(m, "SKSEPlugin_Load");
    if (v[3]) { printf("other game version: load says %d, calls untouched %d\n", load(&bad), callTarget(a) == o && callTarget(s) == o); return 0; }
    printf("load says %d\n", load(&ok));
    using F = int (*)(const char*, Stream**, bool, void*);
    for (int k = 0; k < 2; ++k) { Stream* t = nullptr; int rc = ((F)((k ? s : a) - 4))(k ? "Meshes/AnimationSetDataSingleFile.txt" : "Meshes/AnimationDataSingleFile.txt", &t, false, nullptr);
        std::string x; char q[1024]; uint64_t n = 0; t->vtbl->open(t); do { t->vtbl->read(t, q, sizeof q, &n); x.append(q, size_t(n)); } while (n); t->vtbl->close(t); printf("rc %d, %zu bytes\n", rc, x.size()); release(t);
        std::ofstream(std::string(v[2]) + char('0' + k), std::ios::binary) << x; }
}
