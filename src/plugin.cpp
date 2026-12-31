// Adds creature projects to the two animation data single files while the game loads them.
#include "patch.h"
#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "loader.h"
#include "release.h"
#include "sources.h"

namespace {
constexpr uint32_t runtime(uint32_t a, uint32_t b, uint32_t c) { return a << 24 | b << 16 | c << 4; }
constexpr uint32_t kRuntime = runtime(1, 7, 104);

// SkyrimSE.exe 1.7.104. Address Library IDs: loaders 32571 and 32624, open 69839.
constexpr uint32_t kDataSite = 0x53ecbe, kSetSite = 0x542db4, kOpen = 0xeceac0;

struct VersionData {
    uint32_t dataVersion, pluginVersion;
    char name[256], author[256], email[252];
    uint32_t independenceEx, independence, compatible[16], seVersion;
};
static_assert(sizeof(VersionData) == 0x350);
struct SkseInterface { uint32_t skseVersion, runtimeVersion, editorVersion, isEditor; };

adl::Loader g;
FILE* logFile = nullptr;

void logText(const char* s) noexcept {  // never allocates or throws
    if (logFile) { std::fputs(s, logFile); std::fputc('\n', logFile); std::fflush(logFile); }
}
void logLine(const std::string& s) { logText(s.c_str()); }
void openLog() {
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
        std::wstring p = std::wstring(docs) + L"\\My Games\\Skyrim Special Edition\\SKSE\\" ADL_NAME ".log";
        logFile = _wfopen(p.c_str(), L"w");
    }
    CoTaskMemFree(docs);
}
std::wstring dataDir() {
    std::wstring p(32768, L'\0');
    p.resize(GetModuleFileNameW(nullptr, p.data(), DWORD(p.size())));
    return p.substr(0, p.find_last_of(L'\\') + 1) + L"Data\\";
}
void readManifests() {
    const std::wstring dir = dataDir() + L"SKSE\\Plugins\\" ADL_NAME "\\";
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.txt").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(fd.cFileName); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(files.begin(), files.end());
    for (auto& f : files) {
        FILE* in = _wfopen((dir + f).c_str(), L"rb");
        if (!in) { logLine("manifest: could not read a file"); continue; }
        std::string t(1 << 20, '\0');
        t.resize(std::fread(t.data(), 1, t.size(), in));
        std::fclose(in);
        for (auto& p : adl::parseManifest(t, logLine)) {
            auto same = [&](const std::string& q) { return _stricmp(p.c_str(), q.c_str()) == 0; };
            if (std::none_of(g.projects.begin(), g.projects.end(), same)) { g.projects.push_back(p); logLine("manifest: " + p); }
        }
    }
    logLine(std::to_string(files.size()) + " manifest(s), " + std::to_string(g.projects.size()) + " project(s)");
}
std::wstring modulePath(HMODULE m) {
    std::wstring p(32768, L'\0');
    p.resize(GetModuleFileNameW(m, p.data(), DWORD(p.size())));
    return p;
}
// The instance that Mod Organizer has open: a named one from the registry, else the portable one in its own folder.
adl::ModFolders mo2(const std::filesystem::path& program) {
    std::vector<std::filesystem::path> places;
    wchar_t name[512];
    DWORD size = sizeof name;
    PWSTR local = nullptr;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Mod Organizer Team\\Mod Organizer", L"CurrentInstance", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS && *name &&
        SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)))
        places.push_back(std::filesystem::path(local) / L"ModOrganizer" / name);
    CoTaskMemFree(local);
    places.push_back(program);
    // Shortcuts can open another instance than the registry names, so accept only one that has this plugin among its enabled mods.
    std::string problem;
    for (auto& p : places) {
        auto m = adl::mo2Mods(p);
        for (auto& mod : m.mods) {
            std::error_code e;
            if (std::filesystem::exists(mod.second / L"SKSE\\Plugins\\" ADL_NAME ".dll", e)) return m;
        }
        problem += (problem.empty() ? "" : "; ") + (m.problem.empty() ? "this plugin is not among the enabled mods of " + adl::utf8(p) : m.problem);
    }
    return {{}, problem};
}
adl::Copies findCopies() {
    const std::filesystem::path data = dataDir();
    adl::ModFolders mods;
    std::error_code e;
    const char* manager = "no mod manager";
    if (HMODULE m = GetModuleHandleW(L"usvfs_x64.dll")) { manager = "Mod Organizer 2"; mods = mo2(std::filesystem::path(modulePath(m)).parent_path()); }
    else if (std::filesystem::exists(data / L"vortex.deployment.json", e)) { manager = "Vortex"; mods = adl::vortexMods(data); }
    logLine(std::string("full files: ") + manager + ", " + std::to_string(mods.mods.size()) + " mod folder(s)" + (mods.problem.empty() ? "" : ", ERROR: " + mods.problem));
    std::vector<std::filesystem::path> archives;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((data / L"*.bsa").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do archives.push_back(data / fd.cFileName); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(archives.begin(), archives.end());
    return adl::findCopies(mods, archives, logLine);
}
int openData(const char* p, adl::Stream** o, bool w, void* l) noexcept { return g.openSingle(false, p, o, w, l); }
int openSet(const char* p, adl::Stream** o, bool w, void* l) noexcept { return g.openSingle(true, p, o, w, l); }

bool load(const SkseInterface* skse) {
    openLog();
    logLine(ADL_NAME " " ADL_VERSION);
    if (skse->isEditor || skse->runtimeVersion != kRuntime) { logLine("ERROR, made for game version 1.7.104 only"); return false; }
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    uint8_t *a = base + kDataSite, *b = base + kSetSite, *open = base + kOpen;
    if (adl::callTarget(a) != open || adl::callTarget(b) != open) { logLine("ERROR, the game code is not as expected or another plugin changed it, nothing hooked"); return false; }
    g.open = reinterpret_cast<adl::OpenFn>(open);
    g.log = logLine;
    g.findCopies = findCopies;
    readManifests();
    uint8_t* stubs = adl::allocNear(a);
    if (!stubs) { logLine("ERROR, no memory near the game code"); return false; }
    adl::writeStub(stubs, reinterpret_cast<void*>(openData));
    adl::writeStub(stubs + 16, reinterpret_cast<void*>(openSet));
    DWORD old;
    if (!VirtualProtect(stubs, 4096, PAGE_EXECUTE_READ, &old)) { logLine("ERROR, could not make the hook executable"); return false; }
    FlushInstructionCache(GetCurrentProcess(), stubs, 32);
    // Never unload from here on, so no call can ever lead into freed memory, whatever else changes the same code.
    HMODULE self;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&openData), &self)) {
        logText("ERROR, could not lock the plugin in memory, nothing hooked");
        return false;
    }
    if (!adl::patchBoth(a, stubs, b, stubs + 16)) { logText("ERROR, could not install both hooks, so neither is active"); return false; }
    logText("both files hooked");
    return true;
}
}  // namespace

extern "C" {
__declspec(dllexport) constinit VersionData SKSEPlugin_Version = {1, ADL_VERSION_NUMBER, ADL_NAME, ADL_AUTHOR, "", 0, 0, {kRuntime}, 0};

__declspec(dllexport) bool SKSEPlugin_Load(const SkseInterface* skse) {
    try { return load(skse); } catch (...) { return false; }  // the hooks are the last step, nothing after them throws
}
}
