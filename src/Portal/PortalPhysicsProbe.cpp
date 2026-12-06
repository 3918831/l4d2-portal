#include "PortalPhysicsProbe.h"
#include "PortalMovementProbe.h"
#include "PortalPhysicsProbePolicy.h"
#include "PortalPhysicsProbeFingerprint.h"
#include "PortalPhysicsProbeABI.h"
#include "PortalPhysicsProbeBindings.h"
#include "PortalPlayerTeleport.h"
#include "PortalBspCollisionCarver.h"
#include "../SDK/SDK.h"
#include "../SDK/L4D2/Entities/C_TerrorPlayer.h"
#include "../Hooks/ServerPlayer/ServerPlayerRunCommand.h"
#include "../Util/Logger/Logger.h"
#include <Windows.h>
#include <wincrypt.h>
#include <intrin.h>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cstring>
#pragma comment(lib, "advapi32.lib")

namespace PortalPhysicsProbe
{
namespace
{
    namespace P = PortalPhysicsProbePolicy;
    namespace F = PortalPhysicsProbeFingerprint;
    namespace B = PortalPhysicsProbeBindings;
    using Word = std::uint32_t;
    static_assert(sizeof(void*) == 4, "The researched ABI is x86 only");
    struct Event
    {
        Word epoch=0, kind=0, seq=0, thread=0, frame=0, command=0, parent=0;
        Word actor=0, caller=0, valid=0, result=0;
        LONGLONG begin=0, end=0;
        Word data[80]{};
    };
    Event g_events[P::kKinds * P::kPerKind];
    P::Capture g_capture;
    std::mutex g_mutex;
    std::atomic<Word> g_epoch{0}, g_local{0}, g_frame{0}, g_sequence{0}, g_contention{0};
    thread_local Word g_parent=0, g_parentEpoch=0;
    Word g_base[2]{}, g_started=0, g_capturePlayer=0, g_sampledAt=0;
    B::Snapshot g_lastBaseline;
    void* g_original[P::kHookKinds]{};
    bool g_installed=false, g_pending=false, g_installFailed=false;
    char g_path[MAX_PATH]{};
    const char* g_reason="none";
    LONGLONG g_frequency=0;

    Word Address(const void* value) { return reinterpret_cast<Word>(value); }
    // Only our observations are guarded; engine exceptions are never swallowed.
    bool Read(Word address, void* out, unsigned size)
    {
        if (!address || !out || address > UINT32_MAX-size) return false;
        __try { std::memcpy(out, reinterpret_cast<void*>(address), size); return true; }
        __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    Word Pointer(Word address) { Word value=0; Read(address,&value,4); return value; }
    void Copy(Event& event, unsigned index, const void* source, unsigned size, unsigned bit)
    {
        if (index*4+size <= sizeof(event.data) && Read(Address(source),event.data+index,size)) event.valid |= 1u<<bit;
    }
    Event Begin(unsigned kind, void* actor, void* caller, Word dataA=0, Word dataB=0)
    {
        Event e;
        const Word token=g_epoch.load(std::memory_order_acquire);
        if(!token) return e;
        {
            // Epoch and participant binding are one synchronized snapshot.
            // Callbacks never publish controller identities after the call.
            std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);
            if(!lock.owns_lock()) { ++g_contention; return e; }
            if(!g_capture.Relevant(token,kind,Address(actor),dataA,dataB)) return e;
            if(kind<=2 && Pointer(Address(actor))!=g_base[0]+0x6973b4) return e;
            e.epoch=token;
        }
        e.kind=kind; e.seq=++g_sequence; e.thread=GetCurrentThreadId(); e.frame=g_frame;
        const auto* command=Hooks::ServerPlayerRunCommand::GetActiveCommand();
        if (command) e.command=command->command_number;
        e.parent=g_parentEpoch==e.epoch ? g_parent : 0; e.actor=Address(actor); e.caller=Address(caller);
        LARGE_INTEGER now{}; QueryPerformanceCounter(&now); e.begin=now.QuadPart;
        return e;
    }
    void Emit(Event& e)
    {
        if (!e.epoch || e.epoch!=g_epoch.load(std::memory_order_acquire)) return;
        LARGE_INTEGER now{}; QueryPerformanceCounter(&now); e.end=now.QuadPart;
        std::unique_lock<std::mutex> lock(g_mutex,std::try_to_lock);
        if (!lock.owns_lock()) { ++g_contention; return; }
        if (g_capture.Accept(e.epoch,e.kind)) g_events[g_capture.total-1]=e;
    }
    struct Scope
    {
        Word old, epoch;
        explicit Scope(const Event& e):old(g_parent),epoch(g_parentEpoch) { if(e.epoch) { g_parent=e.seq; g_parentEpoch=e.epoch; } }
        ~Scope() { g_parent=old; g_parentEpoch=epoch; }
    };
    void Player(Event& e, void* player, unsigned index, unsigned bit)
    {
        if (!e.epoch || e.epoch!=g_epoch.load(std::memory_order_acquire)) return;
        const Word p=Address(player);
        Copy(e,index,reinterpret_cast<void*>(p+0x1dd8),12,bit); // controller / stand / crouch
        Copy(e,index+3,reinterpret_cast<void*>(p+0x224),4,bit+1); // current object
        Copy(e,index+4,reinterpret_cast<void*>(p+0x20d4),24,bit+2); // generated target position/velocity
        Copy(e,index+10,reinterpret_cast<void*>(p+0x13c),4,bit+3); // flags
        const unsigned values=index ? 44 : 32;
        const unsigned validity=index ? 16 : 12;
        Copy(e,values,reinterpret_cast<void*>(p+0x388),12,validity); // local origin
        Copy(e,values+3,reinterpret_cast<void*>(p+0x2d8),12,validity+1); // local velocity
        Copy(e,values+6,reinterpret_cast<void*>(p+0x2cc),12,validity+2); // cached abs origin
        Copy(e,values+9,reinterpret_cast<void*>(p+0x260),12,validity+3); // cached abs velocity
    }

    void __fastcall PostThink(void* self, void*)
    {
        auto e=Begin(0,self,_ReturnAddress()); Player(e,self,0,0); Scope scope(e);
        reinterpret_cast<void(__thiscall*)(void*)>(g_original[0])(self);
        Player(e,self,12,4); Emit(e);
    }
    void __fastcall UpdatePosition(void* self, void*, const void* position, const void* velocity, float time)
    {
        auto e=Begin(1,self,_ReturnAddress()); Player(e,self,0,0); Scope scope(e);
        if(e.epoch) { Copy(e,24,position,12,8); Copy(e,27,velocity,12,9); std::memcpy(e.data+30,&time,4); }
        reinterpret_cast<void(__thiscall*)(void*,const void*,const void*,float)>(g_original[1])(self,position,velocity,time);
        Player(e,self,12,4); Emit(e);
    }
    void __fastcall ShadowUpdate(void* self, void*, void* object)
    {
        auto e=Begin(2,self,_ReturnAddress()); Player(e,self,0,0); Scope scope(e); e.data[24]=Address(object);
        reinterpret_cast<void(__thiscall*)(void*,void*)>(g_original[2])(self,object);
        Player(e,self,12,4); Emit(e);
    }
    int __fastcall ShouldCollide(void* self, void*, void* a, void* b, void* da, void* db, Word extraA, Word extraB)
    {
        auto e=Begin(3,self,_ReturnAddress(),Address(da),Address(db));
        e.data[0]=Address(a); e.data[1]=Address(b); e.data[2]=Address(da); e.data[3]=Address(db); e.data[4]=extraA; e.data[5]=extraB;
        const int result=PortalPhysicsProbeABI::ForwardSolver(reinterpret_cast<PortalPhysicsProbeABI::Solver>(g_original[3]),self,a,b,da,db,extraA,extraB);
        e.result=result; Emit(e); return result;
    }
    void __fastcall ControllerUpdate(void* self, void*, const void* p, const void* v, float time, bool ground, void* groundObject)
    {
        auto e=Begin(4,self,_ReturnAddress());
        if(e.epoch) { Copy(e,0,p,12,0); Copy(e,3,v,12,1); std::memcpy(e.data+6,&time,4); e.data[7]=ground; e.data[8]=Address(groundObject); }
        reinterpret_cast<void(__thiscall*)(void*,const void*,const void*,float,bool,void*)>(g_original[4])(self,p,v,time,ground,groundObject);
        Emit(e);
    }
    int __fastcall ShadowPosition(void* self, void*, void* p, void* angles)
    {
        auto e=Begin(5,self,_ReturnAddress());
        const int result=reinterpret_cast<int(__thiscall*)(void*,void*,void*)>(g_original[5])(self,p,angles);
        if(e.epoch) { Copy(e,0,p,12,0); Copy(e,3,angles,12,1); e.data[6]=Address(p); e.data[7]=Address(angles); }
        e.result=result; Emit(e); return result;
    }
    void __fastcall ShadowVelocity(void* self, void*, void* v)
    {
        auto e=Begin(6,self,_ReturnAddress());
        reinterpret_cast<void(__thiscall*)(void*,void*)>(g_original[6])(self,v);
        if(e.epoch) Copy(e,0,v,12,0); Emit(e);
    }
    void __fastcall TraceBox(void* self, void*, const void* ray, Word mask, void* info, void* model, const void* origin, const void* angles, void* trace)
    {
        PortalMovementProbe::Scope scope(PortalMovementProbe::Domain::None,PortalMovementProbe::Kind::NativeRay,self,_ReturnAddress());
        scope.Ray(ray,mask,info); scope.Value(22,Address(model));
        scope.Read(23,origin,12,1); scope.Read(26,angles,12,2);
        auto e=Begin(7,self,_ReturnAddress());
        if(e.epoch)
        {
            Copy(e,0,ray,80,0); e.data[20]=mask; e.data[21]=Address(info); e.data[22]=Address(model);
            Copy(e,23,origin,12,1); Copy(e,26,angles,12,2);
            if(e.data[16]) Copy(e,52,reinterpret_cast<void*>(e.data[16]),48,4);
        }
        reinterpret_cast<void(__thiscall*)(void*,const void*,Word,void*,void*,const void*,const void*,void*)>(g_original[7])(self,ray,mask,info,model,origin,angles,trace);
        scope.Trace(trace,ray);
        if(e.epoch)
        {
            Copy(e,29,trace,84,3); Word after[20]{};
            e.data[50]=Read(Address(ray),after,80) && !std::memcmp(after,e.data,80);
        }
        Emit(e);
    }
    void __fastcall DestroyCollide(void* self, void*, void* model)
    {
        auto e=Begin(8,self,_ReturnAddress()); e.data[0]=Address(model);
        reinterpret_cast<void(__thiscall*)(void*,void*)>(g_original[8])(self,model);
        Emit(e); // model is borrowed; never dereference it, including here
    }

    bool FileHash(HMODULE module, const char* expected)
    {
        wchar_t path[MAX_PATH]{}; if(!GetModuleFileNameW(module,path,MAX_PATH)) return false;
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) return false;
        HCRYPTPROV provider=0; HCRYPTHASH hash=0;
        bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)!=0;
        if(ok) ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)!=0;
        BYTE block[65536]; DWORD count=0;
        while(ok)
        {
            if(!ReadFile(file,block,sizeof(block),&count,nullptr)) { ok=false; break; }
            if(!count) break;
            ok=CryptHashData(hash,block,count,0)!=0;
        }
        BYTE digest[32]{}; DWORD length=32; char hex[65]{};
        if(ok) ok=CryptGetHashParam(hash,HP_HASHVAL,digest,&length,0)!=0 && length==32;
        if(ok) { for(unsigned i=0;i<32;++i) sprintf_s(hex+i*2,3,"%02x",digest[i]); ok=std::strcmp(hex,expected)==0; }
        if(hash) CryptDestroyHash(hash); if(provider) CryptReleaseContext(provider,0); CloseHandle(file); return ok;
    }
    bool Verify()
    {
        for(unsigned i=0;i<2;++i)
        {
            auto module=GetModuleHandleA(F::modules[i].name); g_base[i]=Address(module);
            IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS32 nt{};
            if(!module || !FileHash(module,F::modules[i].sha) || !Read(g_base[i],&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE
                || dos.e_lfanew<0 || dos.e_lfanew>4096 || !Read(g_base[i]+dos.e_lfanew,&nt,sizeof(nt))
                || nt.Signature!=IMAGE_NT_SIGNATURE || nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386
                || nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC
                || nt.FileHeader.TimeDateStamp!=F::modules[i].timestamp || nt.OptionalHeader.SizeOfImage!=F::modules[i].size) return false;
        }
        for(const auto& t:F::targets)
        {
            unsigned char code[16]{};
            if(!Read(g_base[t.module]+t.rva,code,16)) return false;
            if(!P::MatchesEntry(code,t.bytes,t.mask)) return false;
        }
        return true;
    }
    bool Install()
    {
        if(g_installed) return true;
        if(g_installFailed) { U::LogError("[PortalPhysicsProbe] prior installation failed; restart game before retry.\n"); return false; }
        if(!Verify()) { U::LogError("[PortalPhysicsProbe] refused: module hash/PE/entry fingerprint mismatch.\n"); return false; }
        // Trampolines/detours are process-lifetime diagnostics. Pin our code so
        // a FreeLibrary cannot leave callbacks pointing into an unmapped DLL.
        HMODULE owner=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&Command),&owner))
        { U::LogError("[PortalPhysicsProbe] refused: unable to pin diagnostic module.\n"); return false; }
        void* detours[]={PostThink,UpdatePosition,ShadowUpdate,ShouldCollide,ControllerUpdate,ShadowPosition,ShadowVelocity,TraceBox,DestroyCollide};
        static_assert(sizeof(F::targets)/sizeof(F::targets[0])==P::kHookKinds,"hook fingerprints must match detours");
        static_assert(sizeof(detours)/sizeof(detours[0])==P::kHookKinds,"baseline events are not hooks");
        unsigned made=0;
        for(;made<P::kHookKinds;++made)
        {
            const auto& t=F::targets[made]; auto* target=reinterpret_cast<void*>(g_base[t.module]+t.rva);
            if(MH_CreateHook(target,detours[made],&g_original[made])!=MH_OK) break;
        }
        bool ok=made==P::kHookKinds;
        if(!ok)
        {
            for(unsigned i=0;i<made;++i)
            {
                const auto& t=F::targets[i]; MH_RemoveHook(reinterpret_cast<void*>(g_base[t.module]+t.rva));
            }
            U::LogError("[PortalPhysicsProbe] refused: creation failed; only own disabled hooks removed.\n"); return false;
        }
        for(unsigned i=0;i<made;++i)
        {
            const auto& t=F::targets[i];
            if(MH_QueueEnableHook(reinterpret_cast<void*>(g_base[t.module]+t.rva))!=MH_OK) { ok=false; break; }
        }
        if(ok) ok=MH_ApplyQueued()==MH_OK;
        if(!ok)
        {
            // A callback may already be in flight after an activation failure.
            // Disable only our targets; keep its trampoline alive until exit.
            for(unsigned i=0;i<made;++i)
            {
                const auto& t=F::targets[i]; auto* target=reinterpret_cast<void*>(g_base[t.module]+t.rva);
                MH_QueueDisableHook(target); MH_DisableHook(target);
            }
            g_installFailed=true;
            U::LogError("[PortalPhysicsProbe] refused: activation failed; own targets disabled, trampolines retained. Restart game.\n"); return false;
        }
        g_installed=true; return true;
    }
    Word Resolve()
    {
        if(!I::EngineClient || !I::ClientEntityList || !I::EngineClient->IsInGame()) return 0;
        auto* client=I::ClientEntityList->GetClientEntity(I::EngineClient->GetLocalPlayer());
        return Address(PortalPlayerTeleport::ResolveServerLocalPlayer(reinterpret_cast<C_TerrorPlayer*>(client)));
    }
    B::Snapshot ObserveBindings(Word player)
    {
        return B::Observe(player,g_base[0],[](Word at,Word& value) { return Read(at,&value,sizeof(value)); });
    }
    void PrintBindings(const char* phase, Word player, const B::Snapshot& s)
    {
        char turbo[24]="unknown",shadow[24]="unknown";
        if(s.Has(B::TurboValue)) sprintf_s(turbo,"%d",static_cast<int>(s.words[B::TurboValue]));
        if(s.Has(B::ShadowValue)) sprintf_s(shadow,"%d",static_cast<int>(s.words[B::ShadowValue]));
        U::LogInfo("[PortalPhysicsProbe] %s player=%08X controller=%08X controllerState=%s readMask=%04X bindingValid=%u sv_turbophysics=%s sv_turbophysics_shadow=%s.\n",
            phase,player,s.words[B::Controller],B::StateName(s.State(g_base[1])),s.valid,s.Admissible(g_base[0],g_base[1]),turbo,shadow);
        if(!s.Admissible(g_base[0],g_base[1]))
            U::LogWarning("[PortalPhysicsProbe] binding-detail server=%08X physics=%08X playerTable=%08X controllerTable=%08X env=%08X envTable=%08X helper=%08X solver=%08X solverTable=%08X solverFunction=%08X.\n",
                g_base[0],g_base[1],s.words[B::PlayerTable],s.words[B::ControllerTable],s.words[B::Environment],s.words[B::EnvironmentTable],
                s.words[B::Helper],s.words[B::Solver],s.words[B::SolverTable],s.words[B::SolverFunction]);
    }
    void Baseline(Word player, const B::Snapshot& s, Word source)
    {
        auto e=Begin(P::kBaselineKind,reinterpret_cast<void*>(player),nullptr);
        e.valid=s.valid; e.result=static_cast<Word>(s.State(g_base[1]));
        std::memcpy(e.data,s.words,sizeof(s.words));
        e.data[16]=s.Admissible(g_base[0],g_base[1]); e.data[17]=source; // 0 start, 1 ordinary frame
        Emit(e);
        g_lastBaseline=s; g_sampledAt=GetTickCount();
    }
    void Save()
    {
        if(!g_pending) return;
        FILE* f=nullptr;
        if(fopen_s(&f,g_path,"wb") || !f) { U::LogError("[PortalPhysicsProbe] write failed; buffer retained, retry stop.\n"); return; }
        fprintf(f,"{\"schema\":2,\"epoch\":%u,\"server\":%u,\"vphysics\":%u,\"player\":%u,\"frequency\":%lld,\"reason\":\"%s\",\"serverSha\":\"%s\",\"physicsSha\":\"%s\",\"build\":\"%s\"}\n",
            g_capture.epoch,g_base[0],g_base[1],g_capturePlayer,g_frequency,g_reason,F::modules[0].sha,F::modules[1].sha,U::PortalFileLog::GetBuildId());
        for(unsigned i=0;i<g_capture.total;++i)
        {
            const auto& e=g_events[i];
            fprintf(f,"{\"k\":%u,\"seq\":%u,\"thread\":%u,\"frame\":%u,\"cmd\":%u,\"parent\":%u,\"actor\":%u,\"caller\":%u,\"valid\":%u,\"result\":%u,\"begin\":%lld,\"end\":%lld,\"d\":[",
                e.kind,e.seq,e.thread,e.frame,e.command,e.parent,e.actor,e.caller,e.valid,e.result,e.begin,e.end);
            for(unsigned j=0;j<80;++j) fprintf(f,"%s%u",j?",":"",e.data[j]);
            fputs("]}\n",f);
        }
        fprintf(f,"{\"complete\":true,\"events\":%u,\"contention\":%u,\"kept\":[",g_capture.total,g_contention.load());
        for(unsigned i=0;i<P::kKinds;++i) fprintf(f,"%s%u",i?",":"",g_capture.kept[i]);
        fputs("],\"dropped\":[",f);
        for(unsigned i=0;i<P::kKinds;++i) fprintf(f,"%s%u",i?",":"",g_capture.dropped[i]);
        fputs("]}\n",f);
        const bool written=fflush(f)==0 && !ferror(f); const bool closed=fclose(f)==0;
        if(written && closed) { g_pending=false; U::LogInfo("[PortalPhysicsProbe] saved=%s events=%u reason=%s.\n",g_path,g_capture.total,g_reason); }
        else U::LogError("[PortalPhysicsProbe] incomplete file; buffer retained, retry stop.\n");
    }
    void Stop(const char* reason)
    {
        g_epoch.store(0,std::memory_order_release);
        std::lock_guard<std::mutex> lock(g_mutex);
        if(!g_capture.active && !g_pending)
        {
            if(!std::strcmp(reason,"console")) U::LogInfo("[PortalPhysicsProbe] idle: no active capture or pending data.\n");
            return;
        }
        if(g_capture.active) { g_capture.Stop(); g_reason=reason; g_pending=true; }
        Save();
    }
}
bool Busy() { return g_epoch.load()!=0 || g_pending; }
bool PrepareReadOnlyHooks() { return Install(); }
bool ValidateModule(const char* name,const char* sha,unsigned timestamp,unsigned size)
{
    const auto module=GetModuleHandleA(name); const Word base=Address(module);
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS32 nt{};
    return module && FileHash(module,sha) && Read(base,&dos,sizeof(dos)) && dos.e_magic==IMAGE_DOS_SIGNATURE
        && dos.e_lfanew>=0 && dos.e_lfanew<=4096 && Read(base+dos.e_lfanew,&nt,sizeof(nt))
        && nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_I386
        && nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC
        && nt.FileHeader.TimeDateStamp==timestamp && nt.OptionalHeader.SizeOfImage==size;
}
void Command(const char* action)
{
    if(!std::strcmp(action,"stop")) { Stop("console"); return; }
    if(std::strcmp(action,"start"))
    {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            U::LogInfo("[PortalPhysicsProbe] active=%u installed=%u pending=%u events=%u baselineSamples=%u usage=portal_physics_probe <start|stop|status>.\n",
                g_epoch.load()!=0,g_installed,g_pending,g_capture.total,g_capture.kept[P::kBaselineKind]);
        }
        if(g_installed) { const Word player=Resolve(); PrintBindings("status",player,ObserveBindings(player)); }
        return;
    }
    if(Busy() || PortalMovementProbe::Busy()) { U::LogWarning("[PortalPhysicsProbe] stop/save the current C03 or C04 capture before starting another.\n"); return; }
    if(G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive())
    { U::LogWarning("[PortalPhysicsProbe] refused: run portal_bsp_phase1 0 before baseline capture.\n"); return; }
    U::LogInfo("[PortalPhysicsProbe] starting: validating readonly probe bindings.\n");
    if(!Install()) return;
    const Word player=Resolve();
    const auto bindings=ObserveBindings(player);
    PrintBindings("start",player,bindings);
    if(!bindings.Admissible(g_base[0],g_base[1]))
    {
        U::LogWarning("[PortalPhysicsProbe] refused: binding read/identity failed. A valid absent controller is allowed; run portal_log_flush and provide the log.\n");
        return;
    }
    const char* module=U::PortalFileLog::GetLoadedModulePath();
    const char* slash=std::strrchr(module,'\\');
    if(!slash || slash-module>MAX_PATH-90) { U::LogError("[PortalPhysicsProbe] refused: output directory unavailable.\n"); return; }
    unsigned epoch=0;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        epoch=g_capture.Start(player,bindings.words[B::Controller]); SYSTEMTIME time{}; GetSystemTime(&time);
        sprintf_s(g_path,"%.*s\\portal_physics_probe_%04u%02u%02u_%02u%02u%02u_%u_%u.jsonl",int(slash-module),module,
            time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId(),epoch);
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency); g_frequency=frequency.QuadPart;
        g_local=player; g_capturePlayer=player; g_contention=0; g_sequence=0; g_started=GetTickCount();
        g_epoch.store(epoch,std::memory_order_release);
    }
    Baseline(player,bindings,0);
    U::LogInfo("[PortalPhysicsProbe] started epoch=%u duration=15s readonly=true path=%s.\n",epoch,g_path);
}
void Frame()
{
    ++g_frame;
    const Word token=g_epoch.load(std::memory_order_acquire);
    if(!token) return;
    const Word player=Resolve();
    if(player!=g_local) { Stop("local-player-changed"); g_local=0; return; }
    const auto bindings=ObserveBindings(player);
    if(GetTickCount()-g_sampledAt>=250 || bindings.valid!=g_lastBaseline.valid
        || std::memcmp(bindings.words,g_lastBaseline.words,sizeof(bindings.words))) Baseline(player,bindings,1);
    if(!bindings.Admissible(g_base[0],g_base[1]))
    { PrintBindings("binding-changed",player,bindings); Stop("binding-changed"); return; }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_capture.BindController(token,player,bindings.words[B::Controller]);
    }
    if(G::PortalBspCollisionCarver.IsPhase1Enabled() || G::PortalBspCollisionCarver.IsCarvingActive()) { Stop("bsp-state-changed"); return; }
    if(GetTickCount()-g_started>=15000) Stop("timeout");
}
void LevelShutdown()
{
    Stop("level-shutdown"); g_local=0;
}
}
