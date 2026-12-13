#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Value-only research kernel. Source coordinates are forward/LEFT/up.
// This is not a bit-identical port of Valve's float ClipPolyhedron.
namespace PortalGroupGeometry
{
struct V { double x=0,y=0,z=0; double& operator[](unsigned i){return i==0?x:i==1?y:z;} double operator[](unsigned i)const{return i==0?x:i==1?y:z;} };
struct M { V row[3]{{1,0,0},{0,1,0},{0,0,1}}; };
V Add(V,V); V Scale(V,double); double Dot(V,V); V Cross(V,V); V Apply(const M&,V);
M Rotation(V angles);
struct Frame { V center,angles; V Point(V local)const; };
struct Pose { M rotation; V origin,angles; };
Pose Link(const Frame& entry,const Frame& exit);
Pose Compose(const Pose& outer,const Pose& inner); // outer(inner(point))
enum class Cut:int { Original,WorldFront,WallBack,HoleSides,Upper,Lower,Left,Right,Tube,Hole };
struct Source { int brush=-1,plane=-1,side=-1,boxFace=-1; Cut cut=Cut::Original; };
struct Plane { V normal; double distance=0; Source source; };
struct Vertex { float x,y,z; };
struct Line { std::uint16_t ends[2]; };
struct Ref { std::uint16_t line; std::uint8_t end,pad=0; };
struct Polygon { std::uint16_t first,count; Vertex normal; };
struct Piece
{
    int brush=-1; std::uint32_t contents=1;
    std::vector<Plane> planes;
    std::vector<V> points;
    std::vector<Vertex> vertices;
    std::vector<Line> lines;
    std::vector<Ref> refs;
    std::vector<Polygon> polygons;
};
enum class Result { Ok,Empty,Unavailable };
struct Groups { bool ready=false; std::string reason; std::array<std::vector<Piece>,4> values; };
enum Group:unsigned { World,Wall,Tube,Hole,Remote,Count };
Result Make(Piece&); // quantizes planes once to float32; refuses malformed/unbounded topology
Piece Box(V lo,V hi,int brush=-1,Cut cut=Cut::Original);
Result Transform(Piece&,const M&,V);
Result Clip(const Piece&,const std::vector<Plane>&,Piece&);
Groups BuildGroups(const std::vector<Piece>&,const Frame&,bool wall=true);
void Bounds(const Piece&,V& lo,V& hi);
void CandidateBounds(const Frame&,V& lo,V& hi);
void CollectionBounds(const Frame&,bool wall,V& lo,V& hi);
bool Contains(const Piece&,V);
const char* GroupName(unsigned);
}
