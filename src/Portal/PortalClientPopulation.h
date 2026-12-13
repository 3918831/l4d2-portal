#pragma once
#include "PortalClientDelivery.h"
#include "PortalMemoryReader.h"

namespace PortalClientPopulation
{
    using Word=PortalClientInventory::Word;
    struct Borrow
    {
        PortalClientDelivery::Key key;
        Word player=UINT32_MAX;
        std::uintptr_t client=0,list=0,frame=0;
    };
    struct Links {Word unknown=0,clientClass=0;};
    using Boundary=PortalClientDelivery::Boundary;
    // Only actual network registrations. Exclude client-only list slots
    // at the source. Removing carries the old handle argument, even though
    // the entity's own handle has already been cleared.
    struct Event
    {
        PortalClientDelivery::Key key;
        Boundary boundary=Boundary::Unknown;
        std::uintptr_t client=0,list=0;
        Word entity=0,handle=UINT32_MAX;
    };
    struct Witness
    {
        virtual ~Witness()=default;
        // Host must establish the real Release entry, OnAddEntity return or
        // OnRemoveEntity entry, module identity and protected borrow. The
        // packet's final frame does not exist at this point.
        virtual bool Current(const Event&)const=0;
        virtual bool Describe(Word networkable,Links&)const=0; // adds only
    };
    bool Register(PortalClientDelivery::Receiver&,const PortalBsp::IMemoryReader&,Event,const Witness&);
    // Independent pre-destruction check. Removing still carries the live
    // old handle here. Never ask an object being removed for its class.
    bool BeforeRelease(const PortalBsp::IMemoryReader&,Event,const Witness&,
        const PortalClientDelivery::Receiver::Current&);

    // The host owns a synchronous *protected* interval for the entire call.
    // Verify the frozen binaries, linked class table, local player and the
    // actual accepted client frame for this delivery before granting it.
    // Current must be side-effect free. Loss of coverage must also invalidate
    // Receiver. Repeated reads alone cannot exclude a writer or ABA reuse.
    struct Access
    {
        virtual ~Access()=default;
        virtual bool Current(const Borrow&)const=0;
        // Independently observed networkable slot 0/1 results under the same
        // protection. Never infer either from the send set or birth events.
        virtual bool Describe(Word networkable,Links&)const=0;
    };

    // Once per successful ordinary packet, after NetworkEnd returns. No
    // borrowed pointer leaves the call. A failure requires a new full frame.
    PortalClientInventory::Frame Capture(PortalClientDelivery::Receiver&,
        const PortalBsp::IMemoryReader&,Borrow,const Access&);
}
