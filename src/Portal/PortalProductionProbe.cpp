#include "PortalProductionProbe.h"
#include "PortalProductionSource.h"
#include <cstring>
namespace PortalProductionProbe
{
    void Command(const char* action)
    {
        using A=PortalProductionSource::Action;
        const auto request=!std::strcmp(action,"start")?A::ObserveOnce:
            !std::strcmp(action,"stop")?A::Stop:!std::strcmp(action,"calibrate")?A::Calibrate:
            !std::strcmp(action,"watch")?A::Watch:A::Status;
        PortalProductionSource::Request(request);
    }
}
