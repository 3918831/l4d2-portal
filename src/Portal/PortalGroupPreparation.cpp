#include "PortalGroupPreparation.h"
#include <Windows.h>
#include <wincrypt.h>
#pragma comment(lib,"advapi32.lib")
namespace PortalGroupPreparation
{
bool HashFile(const char* path,char (&digest)[65])
{
    digest[0]=0;FILE* f=nullptr;if(fopen_s(&f,path,"rb") || !f)return false;
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)!=0;
    if(ok)ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)!=0;
    unsigned char block[32768],bytes[32];DWORD length=32;
    while(ok){const auto n=fread(block,1,sizeof(block),f);if(n)ok=CryptHashData(hash,block,static_cast<DWORD>(n),0)!=0;if(n<sizeof(block)){ok=ok && !ferror(f);break;}}
    if(ok)ok=CryptGetHashParam(hash,HP_HASHVAL,bytes,&length,0)!=0 && length==32;
    if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);
    const bool closed=fclose(f)==0;if(!ok || !closed)return false;
    for(unsigned i=0;i<32;++i)sprintf_s(digest+i*2,65-i*2,"%02x",bytes[i]);return true;
}
static bool Close(FILE* f)
{const bool written=fflush(f)==0 && !ferror(f),closed=fclose(f)==0;return written && closed;}
bool SaveInput(const char* path,const Input& in,const std::array<C::Model,G::Count>& models,char (&digest)[65])
{
    digest[0]=0;FILE* f=nullptr;if(fopen_s(&f,path,"wb") || !f)return false;
    fputs("{\"schema\":\"c02-group-preparation-1\",\"type\":\"input\",\"build\":",f);C::String(f,in.build);
    fputs(",\"map\":",f);C::String(f,in.map);
    fprintf(f,",\"attempt\":%u,\"generation\":%u,\"entrySide\":%u,\"thread\":%u,\"readonly\":true,\"captureStarted\":false,\"moduleSha\":[",in.attempt,in.generation,in.side,in.thread);
    for(unsigned i=0;i<4;++i){if(i)fputc(',',f);C::String(f,in.moduleSha[i]);}
    fputs("],\"renderFrames\":[",f);for(unsigned i=0;i<2;++i){if(i)fputc(',',f);C::Frame(f,in.render[i]);}
    fputs("],\"collisionFrames\":[",f);for(unsigned i=0;i<2;++i){if(i)fputc(',',f);C::Frame(f,in.collision[i]);}fputs("]}\n",f);
    for(unsigned i=0;i<G::Count;++i)
    {
        const auto& m=models[i];fprintf(f,"{\"type\":\"model\",\"group\":%u,\"sourceSide\":%u,\"empty\":%s,\"origin\":",i,i==G::Remote?1-in.side:in.side,m.pieces.empty()?"true":"false");
        C::Words(f,&m.origin,3);fputs(",\"angles\":",f);C::Words(f,&m.angles,3);fputs(",\"pieces\":",f);C::Pieces(f,m.pieces);fputs("}\n",f);
    }
    fputs("{\"complete\":true,\"models\":5}\n",f);
    return Close(f) && HashFile(path,digest);
}
static void Failure(FILE* f,const N::Failure& e)
{
    fputs("{\"stage\":",f);C::String(f,N::Name(e.stage));fputs(",\"reason\":",f);C::String(f,N::Name(e.reason));
    fprintf(f,",\"piece\":%u,\"convexesCreated\":%u,\"exceptionCode\":%u,\"result\":%u,\"expectedVtable\":%u,\"observedVtable\":%u,\"ownershipKnown\":%s}",
        e.piece,e.convexesCreated,e.exceptionCode,unsigned(e.result),unsigned(e.expectedVtable),unsigned(e.observedVtable),e.ownershipKnown?"true":"false");
}
bool SaveReceipt(const char* path,const char* inputPath,const char* digest,const Input& in,const Receipt& r,const std::array<C::Model,G::Count>& models)
{
    FILE* f=nullptr;if(fopen_s(&f,path,"wb") || !f)return false;
    fputs("{\"schema\":\"c02-group-preparation-1\",\"type\":\"receipt\",\"build\":",f);C::String(f,in.build);
    fprintf(f,",\"attempt\":%u,\"generation\":%u,\"inputFile\":",in.attempt,in.generation);
    const char* name=std::strrchr(inputPath,'\\');if(!name)name=std::strrchr(inputPath,'/');C::String(f,name?name+1:inputPath);
    fputs(",\"inputSha256\":",f);C::String(f,digest);fputs(",\"reason\":",f);C::String(f,r.reason);
    fprintf(f,",\"ready\":%s,\"captureStarted\":false,\"failedGroup\":%u,\"firstFailure\":",r.ready?"true":"false",r.failedGroup);Failure(f,r.firstFailure);
    fprintf(f,",\"created\":%u,\"destroyed\":%u,\"errors\":%u,\"restartRequired\":%s,\"ownershipKnown\":%s,\"models\":[",r.created,r.destroyed,r.errors,r.restartRequired?"true":"false",r.restartRequired?"false":"true");
    for(unsigned i=0;i<G::Count;++i)fprintf(f,"%s%u",i?",":"",unsigned(reinterpret_cast<std::uintptr_t>(models[i].native)));
    fputs("],\"cleanup\":[",f);
    for(unsigned i=0;i<r.cleanupCount;++i)
    {
        const auto& c=r.cleanup[i];fprintf(f,"%s{\"group\":%u,\"before\":%u,\"after\":%u,\"ok\":%s,\"failure\":",i?",":"",c.group,unsigned(c.before),unsigned(c.after),c.ok?"true":"false");Failure(f,c.failure);fputc('}',f);
    }
    fputs("],\"complete\":true}\n",f);return Close(f);
}
}
