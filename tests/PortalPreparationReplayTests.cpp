#define NOMINMAX
#include <Windows.h>
#include <cassert>
#include <cstdio>
#include <cwchar>
#include "../src/Portal/PortalLocalEnvironment.h"
namespace E=PortalLocalEnvironment;namespace G=PortalGroupGeometry;
namespace N=PortalGroupNative;namespace Q=PortalQueryComparisonPolicy;
template<class T,std::size_t Count> void CopyWords(std::vector<T>& out,const unsigned (&words)[Count])
{static_assert(sizeof(words)%sizeof(T)==0,"whole native elements");out.resize(sizeof(words)/sizeof(T));std::memcpy(out.data(),words,sizeof(words));}
#include "preparation_fixture.h"
static bool Loaded(HMODULE m,const wchar_t* bin,const wchar_t* name)
{wchar_t expected[2048],actual[2048];swprintf_s(expected,L"%s\\%s",bin,name);return m && GetModuleFileNameW(m,actual,2048) && !_wcsicmp(expected,actual);}
int wmain(int argc,wchar_t** argv)
{
    if(argc!=3)return 1;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);SetDllDirectoryW(argv[1]);
    wchar_t path[2048];swprintf_s(path,L"%s\\vphysics.dll",argv[1]);
    auto module=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!Loaded(module,argv[1],L"vphysics.dll") || !Loaded(GetModuleHandleW(L"tier0.dll"),argv[1],L"tier0.dll")
        || !Loaded(GetModuleHandleW(L"vstdlib.dll"),argv[1],L"vstdlib.dll"))return 2;
    if(GetModuleHandleW(L"engine.dll") || GetModuleHandleW(L"client.dll") || GetModuleHandleW(L"server.dll"))return 3;
    auto factory=reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(module,"CreateInterface"));
    N::Adapter native;
    if(!factory || !native.Bind(factory("VPhysicsCollision007",nullptr),reinterpret_cast<std::uintptr_t>(module)))return 4;
    FILE* log=nullptr;if(_wfopen_s(&log,argv[2],L"wb"))return 5;
    fprintf(log,"{\"schema\":\"portal-preparation-replay-1\",\"inputSha\":\"%s\",\"rounds\":3,\"comparedWords\":20,\"excluded\":\"surface-name-process-pointer\",\"gameProcess\":false}\n",kInputSha);
    const auto input=LoadCapture();unsigned created=0,destroyed=0,queries=0,mismatches=0;
    for(unsigned round=0;round<3;++round)
    {
        // These exact words already have a durable validated fixture. Exercise
        // the new owner's real Build/Retire without certifying old calibration.
        E::Environment owner(native);bool persisted=false;
        if(owner.Prepare(input,[&](const E::Snapshot& copy){persisted=copy.version.map==input.version.map;return persisted;})!=E::Status::Ok)return 6;
        assert(persisted && owner.CurrentPhase()==E::Phase::Prepared);
        assert(owner.Publish(input.version)==E::Status::Uncalibrated);
        created+=owner.LastReport().created;
        if(owner.Retire()!=E::Status::Ok)return 7;
        destroyed+=owner.LastReport().destroyed;
        for(auto retained:owner.LastReport().retained)assert(!retained);

        std::array<void*,G::Count> models{};
        for(unsigned i=0;i<G::Count;++i){if(!native.Build(input.models[i].pieces,models[i]))return 8;if(models[i])++created;}
        for(unsigned qi=0;qi<sizeof(kQueries)/sizeof(kQueries[0]);++qi)
        {
            const auto& expected=kQueries[qi];Q::Ray ray;std::memcpy(&ray,expected.ray,80);
            for(unsigned group=0;group<G::Count;++group)
            {
                assert((models[group]!=nullptr)==expected.present[group]);
                if(!models[group])continue;
                Q::Trace trace;const auto& m=input.models[group];
                if(!native.Query(ray,models[group],m.origin,m.angles,trace))return 9;
                unsigned words[21];std::memcpy(words,&trace,84);++queries;
                for(unsigned word=0;word<21;++word)
                {
                    if(word==15)continue; // process pointer, never relocated by guessing
                    if(words[word]!=expected.traces[group][word])
                    {
                        ++mismatches;
                        fprintf(log,"{\"round\":%u,\"query\":%u,\"group\":%u,\"word\":%u,\"expected\":%u,\"actual\":%u}\n",round,qi,group,word,expected.traces[group][word],words[word]);
                    }
                }
            }
        }
        for(auto& model:models)if(model){if(!native.Release(model))return 10;++destroyed;}
    }
    fprintf(log,"{\"complete\":true,\"created\":%u,\"destroyed\":%u,\"queries\":%u,\"mismatchedWords\":%u,\"movementPublished\":false}\n",created,destroyed,queries,mismatches);
    const bool closed=fclose(log)==0;
    std::printf("Preparation replay: created=%u destroyed=%u queries=%u mismatchedWords=%u; movement publication refused.\n",created,destroyed,queries,mismatches);
    return !closed?11:mismatches?12:created!=destroyed?13:0;
}
