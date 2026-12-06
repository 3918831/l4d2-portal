// Research-only process. Frozen VPhysicsCollision007 ABI; never attach to a game.
#define NOMINMAX
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cstdint>
#include <cstddef>
#include <float.h>
#include <xmmintrin.h>
#include "../../../../src/Portal/PortalQueryComparisonPolicy.h"
#include "replay_inputs.h"
namespace Q = PortalQueryComparisonPolicy;
using Factory = void* (__cdecl*)(const char*, int*);
using Planes = void* (__thiscall*)(void*, float*, int, float);
using Compile = void* (__thiscall*)(void*, void**, int);
using Destroy = void (__thiscall*)(void*, void*);
struct ContentsInfo {
    unsigned contents;
    virtual unsigned GetContents(int) { return contents; }
};
using TraceMasked = void (__thiscall*)(void*, const Q::Ray&, unsigned, ContentsInfo*, void*, const Q::Vec&, const Q::Vec&, void*);
struct alignas(16) Guarded {
    unsigned char before[16]; Q::Trace trace; unsigned char after[16];
    void Reset() { std::memset(this, 0xa5, sizeof(*this)); trace = {}; }
    bool Good() const {
        const auto p = reinterpret_cast<const unsigned char*>(this);
        for (unsigned i = 0; i < sizeof(*this); ++i) if ((i < 16 || i >= 100) && p[i] != 0xa5) return false;
        return true;
    }
};
static_assert(offsetof(Guarded, after) == 100, "trace84 guard");
static const char* stage = "startup";
static FILE* sink = nullptr;
static bool LoadedFrom(HMODULE module, const wchar_t* bin, const wchar_t* name) {
    wchar_t expected[2048], actual[2048];
    if (!module || !GetModuleFileNameW(module, actual, 2048)) return false;
    swprintf_s(expected, L"%s\\%s", bin, name);
    return _wcsicmp(expected, actual) == 0;
}
static int Run(const wchar_t* bin) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetDllDirectoryW(bin);
    wchar_t path[2048]; swprintf_s(path, L"%s\\vphysics.dll", bin);
    stage = "load";
    HMODULE module = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!LoadedFrom(module, bin, L"vphysics.dll") ||
        !LoadedFrom(GetModuleHandleW(L"tier0.dll"), bin, L"tier0.dll") ||
        !LoadedFrom(GetModuleHandleW(L"vstdlib.dll"), bin, L"vstdlib.dll")) return 2;
    if (GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll")) return 3;
    auto factory = reinterpret_cast<Factory>(GetProcAddress(module, "CreateInterface"));
    void* api = factory ? factory("VPhysicsCollision007", nullptr) : nullptr;
    if (!api) return 4;
    auto table = *reinterpret_cast<void***>(api);
    auto base = reinterpret_cast<std::uintptr_t>(module);
    const int slots[] = {2,14,16,36};
    const std::uintptr_t expected[] = {0x81af0,0x82780,0x83df0,0x81430};
    for (unsigned i = 0; i < 4; ++i) if (reinterpret_cast<std::uintptr_t>(table[slots[i]]) - base != expected[i]) return 5;
    unsigned fp = 0; _controlfp_s(&fp, 0, 0);
    std::fprintf(sink, "{\"type\":\"header\",\"schema\":\"c02-native-replay-1\",\"bundleSha\":\"%s\",\"rayBytes\":80,\"traceBytes\":84,\"fpControl\":%u,\"mxcsr\":%u}\n", kBundleSha, fp, _mm_getcsr());
    unsigned created = 0, destroyed = 0, queries = 0;
    for (unsigned ci = 0; ci < sizeof(kCaptures)/sizeof(kCaptures[0]); ++ci) {
        const auto& capture = kCaptures[ci];
        void* models[256]{};
        if (capture.modelCount > 256) return 6;
        Q::Vec origin{}, angles{};
        std::memcpy(&origin, capture.center, 12);
        for (unsigned mi = 0; mi < capture.modelCount; ++mi) {
            const auto& m = capture.models[mi];
            float planes[1024];
            if (m.count < 4 || m.count > 256) return 6;
            std::memcpy(planes, m.planes, m.count * 16);
            stage = "ConvexFromPlanes";
            void* convex = reinterpret_cast<Planes>(table[2])(api, planes, m.count, .01f);
            if (!convex) return 7;
            stage = "ConvertConvexToCollide";
            models[mi] = reinterpret_cast<Compile>(table[14])(api, &convex, 1);
            if (!models[mi] || *reinterpret_cast<std::uintptr_t*>(models[mi]) != base + 0x15eee0) return 8;
            ++created;
        }
        for (unsigned qi = 0; qi < capture.queryCount; ++qi) {
            const auto& input = capture.queries[qi];
            for (unsigned mi = 0; mi < capture.modelCount; ++mi) {
                const auto& m = capture.models[mi];
                if (!(m.contents & input.mask)) continue;
                Q::Ray ray{}; std::memcpy(&ray, input.ray, 80);
                if (ray.axis) return 6;
                Guarded output; output.Reset(); ContentsInfo info; info.contents = m.contents;
                stage = "TraceBox36";
                reinterpret_cast<TraceMasked>(table[36])(api, ray, input.mask, &info, models[mi], origin, angles, &output.trace);
                const bool guard = output.Good(), unchanged = std::memcmp(&ray, input.ray, 80) == 0;
                unsigned raw[21]; std::memcpy(raw, &output.trace, 84);
                std::fprintf(sink, "{\"type\":\"trace\",\"capture\":%u,\"seq\":%u,\"brush\":%u,\"guards\":%s,\"rayUnchanged\":%s,\"trace\":[", ci, input.seq, m.brush, guard ? "true" : "false", unchanged ? "true" : "false");
                for (unsigned i = 0; i < 21; ++i) std::fprintf(sink, "%s%u", i ? "," : "", raw[i]);
                std::fputs("]}\n", sink); ++queries;
                if (!guard || !unchanged) return 9;
            }
        }
        for (unsigned mi = 0; mi < capture.modelCount; ++mi) {
            stage = "DestroyCollide"; reinterpret_cast<Destroy>(table[16])(api, models[mi]); ++destroyed;
        }
    }
    std::fprintf(sink, "{\"type\":\"footer\",\"complete\":true,\"created\":%u,\"destroyed\":%u,\"queries\":%u}\n", created, destroyed, queries);
    return 0; // OS tears down the isolated process; do not unload dependencies out of order.
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 3 || _wfopen_s(&sink, argv[2], L"wb") != 0) return 1;
    int result = 0;
    __try { result = Run(argv[1]); }
    __except(EXCEPTION_EXECUTE_HANDLER) {
        std::fprintf(stderr, "native-exception stage=%s code=%08lx\n", stage, GetExceptionCode()); result = 10;
    }
    if (std::fclose(sink) != 0) return 11;
    return result;
}
