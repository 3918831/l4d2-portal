#pragma once
#include "PortalGroupNative.h"
#include "PortalGroupCapture.h"
namespace PortalGroupPreparation
{
namespace N=PortalGroupNative;namespace G=PortalGroupGeometry;namespace C=PortalGroupCapture;
struct Input
{
    const char* build="";const char* map="";const char* moduleSha[4]{};
    unsigned attempt=0,generation=0,side=0,thread=0;
    G::Frame render[2]{},collision[2]{};
};
struct Cleanup
{
    unsigned group=0;std::uintptr_t before=0,after=0;bool ok=false;N::Failure failure{};
};
struct Receipt
{
    bool ready=false,restartRequired=false;const char* reason="unknown";
    unsigned failedGroup=UINT32_MAX,created=0,destroyed=0,errors=0,cleanupCount=0;
    N::Failure firstFailure{};std::array<Cleanup,G::Count> cleanup{};
};
bool HashFile(const char* path,char (&digest)[65]);
bool SaveInput(const char* path,const Input&,const std::array<C::Model,G::Count>&,char (&digest)[65]);
bool SaveReceipt(const char* path,const char* inputPath,const char* digest,const Input&,const Receipt&,const std::array<C::Model,G::Count>&);
template<class Save>
bool BuildAfterSnapshot(N::Adapter& native,std::array<C::Model,G::Count>& models,unsigned& created,unsigned& failedGroup,N::Failure& first,Save save)
{
    if(!save())return false;
    for(unsigned i=0;i<G::Count;++i)
    {
        if(!native.Build(models[i].pieces,models[i].native)){failedGroup=i;first=native.LastFailure();return false;}
        if(models[i].native)++created;
    }
    return true;
}
}
