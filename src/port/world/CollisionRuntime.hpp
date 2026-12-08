#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace PaperBoat::World::Collision {
struct Handle { std::uint32_t index=0, generation=0; friend bool operator==(const Handle&,const Handle&)=default; };
struct Vec3 { float x=0,y=0,z=0; friend bool operator==(const Vec3&,const Vec3&)=default; };
struct Transform {
    std::array<float,16> m{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    friend bool operator==(const Transform&,const Transform&)=default;
};
struct Triangle { std::uint32_t a=0,b=0,c=0; bool oneSided=false; friend bool operator==(const Triangle&,const Triangle&)=default; };
struct Collider {
    Handle handle;
    std::uint64_t ownerId=0;
    std::uint32_t flags=0, layerMask=0xFFFFFFFFu, queryMask=0xFFFFFFFFu;
    bool enabled=true;
    Transform previousTransform, currentTransform;
    std::vector<Vec3> vertices;
    std::vector<Triangle> triangles;
};
struct Ray {
    Vec3 origin, direction;
    float maxDistance=0;
    std::uint32_t queryMask=0xFFFFFFFFu;
    std::uint32_t channelMask=0xFFFFFFFFu;
};
struct RayHit { Handle collider; std::uint64_t ownerId=0; float distance=0; Vec3 position,normal; };

class Registry {
public:
    struct SlotSnapshot { std::uint32_t generation=1; bool retired=false; std::optional<Collider> collider; };
    std::optional<Handle> Register(Collider collider);
    bool Remove(Handle handle);
    bool SetEnabled(Handle handle,bool enabled);
    bool ReplaceGeometry(Handle handle,std::vector<Vec3> vertices,std::vector<Triangle> triangles);
    const Collider* Find(Handle handle) const;
    std::size_t ActiveCount() const;
    void Clear();
    bool Raycast(const Ray& ray,RayHit& hit) const;
    std::vector<SlotSnapshot> CaptureSlots() const;
    bool RestoreSlots(std::vector<SlotSnapshot> slots);
private:
    struct Slot { std::uint32_t generation=1; bool retired=false; std::optional<Collider> collider; };
    std::vector<Slot> mSlots;
};

constexpr std::uint32_t SnapshotVersion=1, MaxColliderSlots=4096, MaxVerticesPerCollider=65536, MaxTrianglesPerCollider=131072;
constexpr std::size_t MaxSnapshotBytes=16*1024*1024;
bool Serialize(const Registry& registry,std::vector<std::uint8_t>& bytes);
bool Deserialize(const std::vector<std::uint8_t>& bytes,Registry& registry);
} // namespace PaperBoat::World::Collision
