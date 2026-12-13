#include "PortalMountedAssets.h"
#include "PortalGroupNative.h"
#include <Windows.h>
#include <wincrypt.h>
#include <vector>
#pragma comment(lib,"advapi32.lib")
namespace PortalMountedAssets
{
    bool Reader::Bind(void* value,std::uintptr_t base)
    {
        if(poisoned||retained||!value||!base)return false;
        std::uintptr_t table=0;if(!PortalGroupNative::Copy(value,&table,4)||table!=base+0x47dfc)return false;
        const unsigned slots[]={0,2,3,7},rvas[]={0x1a30,0x1a00,0x2ae0,0x2de0};void* functions[4]{};
        for(unsigned i=0;i<4;++i)if(!PortalGroupNative::Copy(reinterpret_cast<void*>(table+slots[i]*4),functions+i,4)
            ||reinterpret_cast<std::uintptr_t>(functions[i])!=base+rvas[i])return false;
        api=value;read=functions[0];open=functions[1];close=functions[2];size=functions[3];return true;
    }
    static bool Open(Reader& r,const char* path,unsigned& length)
    {
        __try
        {
            using O=void*(__thiscall*)(void*,const char*,const char*,const char*);
            using Z=unsigned(__thiscall*)(void*,void*);
            r.retained=reinterpret_cast<O>(r.open)(r.api,path,"rb","GAME");
            if(r.retained)length=reinterpret_cast<Z>(r.size)(r.api,r.retained);
            return true;
        }
        __except(EXCEPTION_EXECUTE_HANDLER){r.poisoned=true;return false;}
    }
    static bool Close(Reader& r)
    {
        if(!r.retained)return true;if(r.poisoned)return false;
        __try{using C=void(__thiscall*)(void*,void*);reinterpret_cast<C>(r.close)(r.api,r.retained);r.retained=nullptr;return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){r.poisoned=true;return false;}
    }
    static bool Read(Reader& r,void* data,unsigned length)
    {
        __try{using R=int(__thiscall*)(void*,void*,int,void*);return reinterpret_cast<R>(r.read)(r.api,data,int(length),r.retained)==int(length);}
        __except(EXCEPTION_EXECUTE_HANDLER){r.poisoned=true;return false;}
    }
    bool Reader::Hash(const char* path,std::string& digest)
    {
        if(poisoned||retained||!api||!read||!open||!close||!size||!path)return false;
        if(std::strcmp(path,"models/blackops/portal.mdl")&&std::strcmp(path,"models/blackops/portal_og.mdl")
            &&std::strcmp(path,"models/blackops/portal.vvd")&&std::strcmp(path,"models/blackops/portal_og.vvd"))return false;
        unsigned length=0;if(!Open(*this,path,length)||!retained)return false;
        if(!length||length>4*1024*1024){Close(*this);return false;}
        std::vector<unsigned char> bytes;
        try{bytes.resize(length);}catch(...){Close(*this);return false;}
        const bool copied=Read(*this,bytes.data(),length),closed=Close(*this);
        if(!copied||!closed)return false;
        HCRYPTPROV provider=0;HCRYPTHASH hash=0;unsigned char result[32]{};DWORD count=32;
        bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)!=0;
        if(ok)ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)!=0;
        if(ok)ok=CryptHashData(hash,bytes.data(),length,0)!=0;
        if(ok)ok=CryptGetHashParam(hash,HP_HASHVAL,result,&count,0)!=0&&count==32;
        if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);if(!ok)return false;
        char text[65]{};for(unsigned i=0;i<32;++i)sprintf_s(text+i*2,65-i*2,"%02x",result[i]);digest=text;return true;
    }
}
