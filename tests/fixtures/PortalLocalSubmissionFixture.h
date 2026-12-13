#pragma once
#include "../../src/Portal/PortalLocalSubmission.h"

namespace TestSubmission
{
    namespace X=PortalLocalSubmission;
    using W=PortalLocalDelivery::Word;

    // Generated local value fixtures. No host storage is borrowed.
    inline X::Section Span(W header,bool delta,W count=5,W maximum=0)
    {
        X::Section a;
        a.header=header;a.body=header+(delta?83:51);a.end=a.body+5;
        a.delta=delta;a.from=delta?301:-1;a.maximum=maximum;a.updated=delta?0:count;
        a.baseline=1;a.updateBaseline=true;a.bits=5;
        unsigned v=0xffe0u|0x15u;
        v=(v<<(a.body%8))|((1u<<(a.body%8))-1);
        a.bytes.push_back(static_cast<unsigned char>(v));
        if(a.body%8>3)a.bytes.push_back(static_cast<unsigned char>(v>>8));
        return a;
    }
    inline X::Sent Write(bool delta=false,W tick=301,W count=5,W maximum=0)
    {
        X::Sent s;
        s.tick=tick;s.written=Span(22,delta,count,maximum);
        s.used=s.written.end+16;s.before=23;s.remaining=s.used+(delta?1u:0u);
        s.after=s.before+s.used;
        s.placed=Span(s.before+22,delta,count,maximum);
        s.copied=true;
        if(delta)s.result=7;
        else s.queued=s.transmitted=true;
        return s;
    }
    inline X::Receipt Read(bool delta=false,W count=5,W maximum=0)
    {
        X::Receipt r;
        r.entity=Span(32,delta,count,maximum);r.decoded=true;
        r.saved=r.entity.body;r.cursor=r.entity.end;r.available=r.cursor+32;
        return r;
    }
}
