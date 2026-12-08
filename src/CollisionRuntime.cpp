#include "CollisionRuntime.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <utility>

namespace PaperBoat::World::Collision {
namespace {
bool Finite(float v){return std::isfinite(v);}
bool Finite(Vec3 v){return Finite(v.x)&&Finite(v.y)&&Finite(v.z);}
bool ValidTransform(const Transform& t){
    for(float v:t.m) if(!Finite(v)) return false;
    return t.m[12]==0&&t.m[13]==0&&t.m[14]==0&&t.m[15]==1;
}
bool ValidGeometry(const Collider& c){
    if(c.vertices.empty()||c.triangles.empty()||c.vertices.size()>MaxVerticesPerCollider||
       c.triangles.size()>MaxTrianglesPerCollider||!ValidTransform(c.previousTransform)||!ValidTransform(c.currentTransform)) return false;
    for(auto v:c.vertices) if(!Finite(v)) return false;
    for(auto t:c.triangles) if(t.a>=c.vertices.size()||t.b>=c.vertices.size()||t.c>=c.vertices.size()||
       t.a==t.b||t.b==t.c||t.a==t.c) return false;
    return true;
}
Vec3 Sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 Cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
float Dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vec3 Point(const Transform& t,Vec3 p){
    return {t.m[0]*p.x+t.m[1]*p.y+t.m[2]*p.z+t.m[3],
            t.m[4]*p.x+t.m[5]*p.y+t.m[6]*p.z+t.m[7],
            t.m[8]*p.x+t.m[9]*p.y+t.m[10]*p.z+t.m[11]};
}
class Writer {
public:
    void U8(std::uint8_t v){b.push_back(v);}
    void U32(std::uint32_t v){for(int s=24;s>=0;s-=8)U8(static_cast<std::uint8_t>(v>>s));}
    void U64(std::uint64_t v){for(int s=56;s>=0;s-=8)U8(static_cast<std::uint8_t>(v>>s));}
    void F(float v){U32(std::bit_cast<std::uint32_t>(v));}
    std::vector<std::uint8_t> b;
};
class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t>& v):b(v){}
    bool U8(std::uint8_t& v){if(p>=b.size())return false;v=b[p++];return true;}
    bool U32(std::uint32_t& v){v=0;for(int i=0;i<4;i++){std::uint8_t x;if(!U8(x))return false;v=(v<<8)|x;}return true;}
    bool U64(std::uint64_t& v){v=0;for(int i=0;i<8;i++){std::uint8_t x;if(!U8(x))return false;v=(v<<8)|x;}return true;}
    bool F(float& v){std::uint32_t x;if(!U32(x))return false;v=std::bit_cast<float>(x);return Finite(v);}
    std::size_t Remaining()const{return b.size()-p;}
    bool Done()const{return p==b.size();}
private: const std::vector<std::uint8_t>& b;std::size_t p=0;
};
bool HitTriangle(const Ray& ray,Vec3 a,Vec3 b,Vec3 c,bool oneSided,float& distance,Vec3& normal){
    Vec3 e1=Sub(b,a),e2=Sub(c,a),p=Cross(ray.direction,e2);float det=Dot(e1,p);
    constexpr float eps=1e-7f;
    if(oneSided?det<=eps:std::fabs(det)<=eps)return false;
    float inv=1.0f/det;Vec3 s=Sub(ray.origin,a);float u=Dot(s,p)*inv;
    if(u<0||u>1)return false;
    Vec3 q=Cross(s,e1);float v=Dot(ray.direction,q)*inv;
    if(v<0||u+v>1)return false;
    float t=Dot(e2,q)*inv;if(t<0||t>ray.maxDistance||!Finite(t))return false;
    Vec3 n=Cross(e1,e2);float n2=Dot(n,n);if(n2<=eps*eps||!Finite(n2))return false;
    float scale=1.0f/std::sqrt(n2);n={n.x*scale,n.y*scale,n.z*scale};
    if(!oneSided&&Dot(n,ray.direction)>0)n={-n.x,-n.y,-n.z};
    distance=t;normal=n;return true;
}
}
std::optional<Handle> Registry::Register(Collider c){
    if(!ValidGeometry(c))return std::nullopt;
    for(std::uint32_t i=0;i<mSlots.size();++i){auto& s=mSlots[i];if(!s.collider&&!s.retired){
        c.handle={i,s.generation};s.collider=std::move(c);return s.collider->handle;}}
    if(mSlots.size()>=MaxColliderSlots)return std::nullopt;
    Slot s;c.handle={static_cast<std::uint32_t>(mSlots.size()),s.generation};s.collider=std::move(c);
    mSlots.push_back(std::move(s));return mSlots.back().collider->handle;
}
bool Registry::Remove(Handle h){
    if(h.index>=mSlots.size())return false;auto& s=mSlots[h.index];
    if(!s.collider||s.generation!=h.generation)return false;s.collider.reset();
    if(s.generation==std::numeric_limits<std::uint32_t>::max())s.retired=true;else ++s.generation;return true;
}
bool Registry::SetEnabled(Handle h,bool enabled){
    if(h.index>=mSlots.size())return false;auto& s=mSlots[h.index];
    if(!s.collider||s.generation!=h.generation)return false;s.collider->enabled=enabled;return true;
}
bool Registry::ReplaceGeometry(Handle h,std::vector<Vec3> v,std::vector<Triangle> t){
    if(h.index>=mSlots.size())return false;auto& s=mSlots[h.index];
    if(!s.collider||s.generation!=h.generation)return false;Collider c=*s.collider;
    c.vertices=std::move(v);c.triangles=std::move(t);if(!ValidGeometry(c))return false;s.collider=std::move(c);return true;
}
const Collider* Registry::Find(Handle h)const{
    if(h.index>=mSlots.size())return nullptr;const auto& s=mSlots[h.index];
    return s.generation==h.generation&&s.collider?&*s.collider:nullptr;
}
std::size_t Registry::ActiveCount()const{
    return static_cast<std::size_t>(std::count_if(mSlots.begin(),mSlots.end(),[](const Slot& s){return s.collider.has_value();}));
}
void Registry::Clear(){
    for(auto& slot:mSlots){
        if(!slot.collider) continue;
        slot.collider.reset();
        if(slot.generation==std::numeric_limits<std::uint32_t>::max()) slot.retired=true;
        else ++slot.generation;
    }
}
std::vector<Registry::SlotSnapshot> Registry::CaptureSlots()const{
    std::vector<SlotSnapshot> out;out.reserve(mSlots.size());
    for(const auto& s:mSlots)out.push_back({s.generation,s.retired,s.collider});return out;
}
bool Registry::RestoreSlots(std::vector<SlotSnapshot> slots){
    if(slots.size()>MaxColliderSlots)return false;std::vector<Slot> candidate(slots.size());
    for(std::size_t i=0;i<slots.size();++i){
        auto& in=slots[i];if(!in.generation||(in.retired&&(in.collider||in.generation!=UINT32_MAX)))return false;
        candidate[i].generation=in.generation;candidate[i].retired=in.retired;
        if(in.collider){in.collider->handle={static_cast<std::uint32_t>(i),in.generation};
            if(!ValidGeometry(*in.collider))return false;candidate[i].collider=std::move(in.collider);}
    }
    mSlots=std::move(candidate);return true;
}
bool Registry::Raycast(const Ray& ray,RayHit& hit)const{
    if(!Finite(ray.origin)||!Finite(ray.direction)||!Finite(ray.maxDistance)||ray.maxDistance<=0)return false;
    float d2=Dot(ray.direction,ray.direction);if(!Finite(d2)||d2<1e-12f)return false;
    float inv=1.0f/std::sqrt(d2);Ray r=ray;r.direction={ray.direction.x*inv,ray.direction.y*inv,ray.direction.z*inv};
    bool found=false;float best=ray.maxDistance;RayHit result{};
    for(const auto& s:mSlots){if(!s.collider)continue;const auto& c=*s.collider;
        if(!c.enabled||(c.layerMask&r.queryMask)==0||(c.queryMask&r.channelMask)==0)continue;
        for(auto t:c.triangles){Vec3 a=Point(c.currentTransform,c.vertices[t.a]),b=Point(c.currentTransform,c.vertices[t.b]),d=Point(c.currentTransform,c.vertices[t.c]);
            Ray limited=r;limited.maxDistance=best;float distance;Vec3 normal;
            if(!HitTriangle(limited,a,b,d,t.oneSided,distance,normal))continue;
            if(found&&distance==best&&c.handle.index>result.collider.index)continue;
            found=true;best=distance;result.collider=c.handle;result.ownerId=c.ownerId;result.distance=distance;
            result.position={r.origin.x+r.direction.x*distance,r.origin.y+r.direction.y*distance,r.origin.z+r.direction.z*distance};
            result.normal=normal;
        }}
    if(found)hit=result;return found;
}
bool Serialize(const Registry& registry,std::vector<std::uint8_t>& bytes){
    auto slots=registry.CaptureSlots();if(slots.size()>MaxColliderSlots)return false;Writer w;
    w.U32(0x50424352u);w.U32(SnapshotVersion);w.U32(static_cast<std::uint32_t>(slots.size()));
    for(const auto& s:slots){if(!s.generation)return false;w.U32(s.generation);w.U8(s.retired?1:0);w.U8(s.collider?1:0);
        if(!s.collider)continue;const auto& c=*s.collider;if(!ValidGeometry(c))return false;
        std::uint64_t size=157ULL+c.vertices.size()*12ULL+c.triangles.size()*13ULL;
        if(size>MaxSnapshotBytes||w.b.size()>MaxSnapshotBytes-size)return false;
        w.U64(c.ownerId);w.U32(c.flags);w.U32(c.layerMask);w.U32(c.queryMask);w.U8(c.enabled?1:0);
        for(float v:c.previousTransform.m)w.F(v);for(float v:c.currentTransform.m)w.F(v);
        w.U32(static_cast<std::uint32_t>(c.vertices.size()));w.U32(static_cast<std::uint32_t>(c.triangles.size()));
        for(auto v:c.vertices){w.F(v.x);w.F(v.y);w.F(v.z);}
        for(auto t:c.triangles){w.U32(t.a);w.U32(t.b);w.U32(t.c);w.U8(t.oneSided?1:0);}
    }
    if(w.b.size()>MaxSnapshotBytes)return false;bytes=std::move(w.b);return true;
}
bool Deserialize(const std::vector<std::uint8_t>& bytes,Registry& registry){
    if(bytes.size()<12||bytes.size()>MaxSnapshotBytes)return false;Reader r(bytes);
    std::uint32_t magic,version,count;if(!r.U32(magic)||!r.U32(version)||!r.U32(count)||
       magic!=0x50424352u||version!=SnapshotVersion||count>MaxColliderSlots)return false;
    std::vector<Registry::SlotSnapshot> slots(count);
    for(std::uint32_t i=0;i<count;++i){auto& s=slots[i];std::uint8_t retired,occupied;
        if(!r.U32(s.generation)||!s.generation||!r.U8(retired)||retired>1||!r.U8(occupied)||occupied>1||
           (retired&&(occupied||s.generation!=UINT32_MAX)))return false;s.retired=retired!=0;if(!occupied)continue;
        Collider c;c.handle={i,s.generation};std::uint8_t enabled;
        if(!r.U64(c.ownerId)||!r.U32(c.flags)||!r.U32(c.layerMask)||!r.U32(c.queryMask)||!r.U8(enabled)||enabled>1)return false;c.enabled=enabled!=0;
        for(float& v:c.previousTransform.m)if(!r.F(v))return false;for(float& v:c.currentTransform.m)if(!r.F(v))return false;
        std::uint32_t nv,nt;if(!r.U32(nv)||!r.U32(nt)||!nv||!nt||nv>MaxVerticesPerCollider||nt>MaxTrianglesPerCollider)return false;
        if(static_cast<std::uint64_t>(nv)*12ULL+static_cast<std::uint64_t>(nt)*13ULL>r.Remaining())return false;
        c.vertices.resize(nv);c.triangles.resize(nt);
        for(auto& v:c.vertices)if(!r.F(v.x)||!r.F(v.y)||!r.F(v.z))return false;
        for(auto& t:c.triangles){std::uint8_t one;if(!r.U32(t.a)||!r.U32(t.b)||!r.U32(t.c)||!r.U8(one)||one>1)return false;t.oneSided=one!=0;}
        if(!ValidGeometry(c))return false;s.collider=std::move(c);
    }
    if(!r.Done())return false;return registry.RestoreSlots(std::move(slots));
}
} // namespace PaperBoat::World::Collision
