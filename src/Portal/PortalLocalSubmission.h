#pragma once
#include "PortalLocalRoute.h"
#include <variant>

// Bounded observations for one protected local primary delivery. No channel
// access or traffic capture. The caller owns the synchronous observation
// interval, including notification of cancellation before source mutation.
namespace PortalLocalSubmission
{
    namespace R=PortalLocalRoute;
    namespace L=PortalLocalDelivery;
    using W=L::Word;
    using Current=R::Current;
    // Absolute bit cursors around one finalized entity section. Supply only
    // the minimal byte span enclosing the body, never unrelated messages.
    struct Section
    {
        W header=0,body=0,end=0;
        bool delta=false;
        int from=0;
        W maximum=0,updated=0,baseline=0;
        bool updateBaseline=false;
        W bits=0;
        std::vector<unsigned char> bytes;
    };
    struct Skip
    {
        bool repeated=false;
        int waiting=0;
        bool transmitted=false;
    };
    struct Sent
    {
        W tick=0,used=0; // whole writer, including any later sections
        Section written,placed; // on writer return and immediately after real copy
        W before=0,remaining=0,after=0; // destination bit counts around that copy
        bool copied=false,reset=false,overflow=false;
        bool queued=false,transmitted=false; // full only
        int result=0; // delta only
    };
    struct Observation
    {
        bool realLocal=false;
        std::variant<std::monostate,Skip,Sent> content;
    };
    struct Receipt
    {
        Section entity;
        bool decoded=false,overflow=false;
        W saved=0,cursor=0,available=0; // saved body reader, advanced reader, valid bits
    };
    // Frozen local value adapter. The host witnesses the exact section
    // start and successful decoder return while both readers are in scope.
    struct Decoded
    {
        std::uintptr_t message=0,outer=0;
        W header=0;
        bool decoded=false;
    };
    bool ReadDecoded(const R::Memory&,R::Delivery,Decoded,const Current&,Receipt&);

    enum class Result {Lost,Unchanged,Pending};

    class Observer final
    {
    public:
        using Issue=std::function<bool(Observation&,const Current&)>;
        using Read=std::function<bool(Receipt&,const Current&)>;
        // The server worker may observe one send per Link. Pending still
        // requires an independently observed and accepted client frame.
        static Result Send(std::shared_ptr<R::Link>,const R::Memory&,PortalServerSnapshot::Borrow,
            const Current&,const Issue&);
        // Before preprocessing. The client tick comes from the primary state.
        static L::D::Key Receive(std::shared_ptr<R::Link>,R::Packet,const R::Memory&,R::Delivery,
            const Current&,const Read&);
    };
}
