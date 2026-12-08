#include "CollisionRuntime.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
using namespace PaperBoat::World::Collision;
static bool Check(bool v,const char* m){if(!v)std::cerr<<"FAIL: "<<m<<'\n';return v;}
static Collider Mesh(){
    Collider c;c.ownerId=0x1122334455667788ULL;c.flags=0x24;c.layerMask=2;c.queryMask=4;
    c.vertices={{-2,-2,0},{2,-2,0},{0,2,0}};c.triangles={{0,1,2,true}};return c;
}
static Ray TestRay(){return {{0,0,3},{0,0,-2},10,2,4};}
static bool Same(const RayHit&a,const RayHit&b){
    return a.collider==b.collider&&a.ownerId==b.ownerId&&a.distance==b.distance&&a.position==b.position&&a.normal==b.normal;
}
int main(){
    bool ok=true;Registry source;auto h=source.Register(Mesh());ok&=Check(h.has_value(),"valid dynamic mesh registers");
    RayHit before{};ok&=Check(source.Raycast(TestRay(),before),"ray hits registered mesh");
    ok&=Check(std::fabs(before.distance-3.0f)<1e-5f,"ray direction normalization preserves distance");
    std::vector<std::uint8_t> bytes;ok&=Check(Serialize(source,bytes),"registry serializes");
    Registry restored;ok&=Check(Deserialize(bytes,restored),"registry deserializes");
    RayHit after{};ok&=Check(restored.Raycast(TestRay(),after)&&Same(before,after),"query result is identical before and after restore");

    auto stale=*h;ok&=Check(source.Remove(stale),"collider removes");
    auto replacement=source.Register(Mesh());
    ok&=Check(replacement&&replacement->index==stale.index&&replacement->generation!=stale.generation,"reused slot gets a new generation");
    ok&=Check(source.Find(stale)==nullptr&&!source.Remove(stale),"stale handle cannot access reused slot");
    auto moved=Mesh();for(auto& v:moved.vertices)v.z=1;
    ok&=Check(source.ReplaceGeometry(*replacement,moved.vertices,moved.triangles),"dynamic mesh geometry updates");
    RayHit movedHit{};ok&=Check(source.Raycast(TestRay(),movedHit)&&std::fabs(movedHit.distance-2.0f)<1e-5f,"query observes updated geometry");
    ok&=Check(source.SetEnabled(*replacement,false)&&!source.Raycast(TestRay(),movedHit),"disabled collider is not queried");
    ok&=Check(source.SetEnabled(*replacement,true),"collider re-enables");
    auto translated=Mesh();translated.currentTransform.m[11]=1;
    auto extra=source.Register(translated);ok&=Check(extra.has_value(),"transformed collider registers");
    RayHit nearest{};ok&=Check(source.Raycast(TestRay(),nearest)&&nearest.collider==*replacement,"nearest collider wins deterministically");
    ok&=Check(source.Remove(*extra),"temporary collider removes");

    std::vector<std::uint8_t> updated;ok&=Check(Serialize(source,updated),"updated geometry serializes");
    Registry restoredMoved;ok&=Check(Deserialize(updated,restoredMoved),"updated geometry restores");
    RayHit movedAfter{};ok&=Check(restoredMoved.Raycast(TestRay(),movedAfter)&&Same(movedHit,movedAfter),"restored dynamic geometry yields identical query");

    Registry unchanged;auto keep=unchanged.Register(Mesh());auto bad=bytes;bad[0]=0;
    ok&=Check(!Deserialize(bad,unchanged)&&unchanged.Find(*keep),"bad magic rejected atomically");
    bad=bytes;bad.push_back(0);ok&=Check(!Deserialize(bad,unchanged),"trailing bytes rejected");
    bad=bytes;if(bad.size()>211)bad[211]=0xFF;
    Registry malformed;auto marker=malformed.Register(Mesh());
    ok&=Check(!Deserialize(bad,malformed)&&malformed.Find(*marker),"invalid triangle index rejected atomically");

    Registry retired;Registry::SlotSnapshot dead;dead.generation=UINT32_MAX;dead.retired=true;
    ok&=Check(retired.RestoreSlots({dead}),"retired slot restores");
    auto appended=retired.Register(Mesh());ok&=Check(appended&&appended->index==1,"exhausted generation slot is never recycled");
    Registry cleared;auto beforeClear=cleared.Register(Mesh());cleared.Clear();
    auto afterClear=cleared.Register(Mesh());
    ok&=Check(beforeClear&&afterClear&&beforeClear->index==afterClear->index&&
              beforeClear->generation!=afterClear->generation&&cleared.Find(*beforeClear)==nullptr,
              "clear invalidates prior handles before slot reuse");
    Ray invalid=TestRay();invalid.direction={0,0,0};ok&=Check(!source.Raycast(invalid,movedHit),"zero direction ray rejected");
    return ok?0:1;
}
