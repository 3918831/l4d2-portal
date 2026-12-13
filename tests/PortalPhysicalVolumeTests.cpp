#include "../src/Portal/PortalPhysicalVolume.h"
#include <cstdio>
#include <xmmintrin.h>
namespace Q=PortalQueryComparisonPolicy;namespace V=PortalPhysicalVolume;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(false)
int main()
{
    Q::Ray ray;unsigned groups=0;ray.isRay=1;CHECK(!V::NeedsValues(ray));++groups;
    ray.extents[0]=-0.f;CHECK(!V::NeedsValues(ray));++groups;
    ray.extents[0]=.0002f;CHECK(V::NeedsValues(ray));++groups;
    ray.isRay=0;CHECK(V::NeedsValues(ray));++groups;
    ray.extents[0]=1;CHECK(!V::NeedsValues(ray));++groups;
    ray.isRay=1;CHECK(V::NeedsValues(ray));++groups;
    for(unsigned flag:{0u,1u}){const std::uint32_t bits=1;std::memcpy(&ray.extents[0],&bits,sizeof(bits));ray.isRay=static_cast<unsigned char>(flag);
        const auto before=ray;const auto control=_mm_getcsr();_mm_setcsr(control|0x8040u);const bool needs=V::NeedsValues(ray);const auto after=_mm_getcsr();_mm_setcsr(control);
        CHECK(needs&&!std::memcmp(&before,&ray,sizeof(ray))&&(after&0xffc0u)==((control|0x8040u)&0xffc0u));++groups;}
    std::printf("PortalPhysicalVolume: %u groups passed.\n",groups);
}
