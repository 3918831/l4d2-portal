#include "../src/Portal/PortalTerrainOracle.h"
#include <cassert>
#include <cstdio>
#include <limits>
namespace T=PortalTerrainOracle;namespace G=PortalStaticGeometry;
static G::Triangle Triangle()
{G::Triangle t;t.source=3;t.primitive=6;t.contents=1;t.surface=t.surfaceBack=11;t.triangleFlags=1513;
 t.points={G::G::V{800,3496,-968},{700,3496,-976},{800,3616,-968}};return t;}
int main()
{
    const G::Box bounds{{637,3423,-1169},{1149,3935,-657}};auto t=Triangle();
    auto cases=T::Plan({t},bounds,1);assert(cases.size()==6);
    for(unsigned i=0;i<6;++i){const auto& c=cases[i];assert(c.source==3&&c.primitive==6&&c.kind==i&&c.ray.axis==0);
        assert(c.ray.isRay==(i==0||i>=4)&&c.ray.swept==(i<2));
        for(unsigned axis=0;axis<3;++axis){const auto radius=c.ray.extents[axis]+.125f;
            assert(c.ray.start[axis]-radius>=bounds.mins[axis]&&c.ray.start[axis]+radius<=bounds.maxs[axis]);
            assert(c.ray.start[axis]+c.ray.delta[axis]-radius>=bounds.mins[axis]&&c.ray.start[axis]+c.ray.delta[axis]+radius<=bounds.maxs[axis]);}}
    assert(cases[2].ray.start[2]>cases[3].ray.start[2]&&cases[3].ray.delta[2]==0);
    auto small=bounds;small.mins.x=780;assert(T::Plan({t},small,1).empty());
    auto other=t;other.primitive++;assert(T::Plan({t,other},bounds,1).size()==6);
    other.source=4;auto third=other;third.source=5;assert(T::Plan({t,other,third},bounds,1).size()==12);
    for(unsigned flag:{4u,8u}){auto disabled=t;disabled.flags=flag;assert(T::Plan({disabled},bounds,1).empty());}
    other=t;other.flags=2;assert(T::Plan({other},bounds,1).size()==6);assert(T::Plan({t},bounds,2).empty());
    other=t;other.points[0].x=std::numeric_limits<double>::quiet_NaN();assert(T::Plan({other},bounds,1).empty());
    other=t;other.points[1]=other.points[0];assert(T::Plan({other},bounds,1).empty());
    puts("Terrain oracle planner: 5 bounded request groups passed");
}
