#include "LedgeAdapter.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/AABB.h"
#include <limits>
#include <vector>

namespace parcool::ledge {
namespace {
using obstacle::Vector;
using obstacle::Box;
Box bounds(AABB const& box) {
    return {{box.min.x,box.min.y,box.min.z},{box.max.x,box.max.y,box.max.z}};
}
Vector read(Vec3 const& v){return {v.x,v.y,v.z};}

struct Collisions {
    BlockSource& world;
    std::vector<AABB> native{};
    std::vector<Box> shapes{};

    std::span<Box const> query(Box const& box) {
        auto point=[](Vector const& p,float toward){
            return Vec3{std::nextafter(float(p[0]),toward),std::nextafter(float(p[1]),toward),
                        std::nextafter(float(p[2]),toward)};
        };
        constexpr float inf=std::numeric_limits<float>::infinity();
        AABB const search{point(box.min,-inf),point(box.max,inf)};
        native.clear();
        shapes.clear();
        world.fetchAABBs(native,search,false);
        shapes.reserve(native.size());
        for(auto const& hit:native)shapes.push_back(bounds(hit));
        return shapes;
    }
    bool clear(Box const& room) {
        if(!room.valid())return false;
        for(auto const& hit:query(room)){
            bool overlaps=true;
            for(int i=0;i<3;++i){
                if(hit.max[i]<=room.min[i]+1.e-7 || hit.min[i]>=room.max[i]-1.e-7){overlaps=false;break;}
            }
            if(overlaps)return false;
        }
        return true;
    }
    std::optional<float> friction(Vector const& sample){
        BlockPos cell{int(std::floor(sample[0])),int(std::floor(sample[1])),int(std::floor(sample[2]))};
        if(!world.hasChunksAt(cell,0,false))return {};
        return float(world.getBlock(cell).getBlockType().mFriction);
    }
};
}

Ledge::Result update(LocalPlayer& p,Ledge& state,Input const& input,Motion& motion,Ledge::Keys const& k){
    auto const body=bounds(p.getAABB());
    auto const feet=read(p.getFeetPos());
    Collisions collisions{p.getDimensionBlockSource()};
    auto scan=[&]()->std::optional<Ledge::Grip> {
        auto const dir=Wall::sample(p,false,true).direction;
        if(!dir)return {};
        auto standing=body;
        standing.max[1]=standing.min[1]+double(1.8f);
        auto query=[&](Box const& b){return collisions.query(b);};
        auto friction=[&](Vector const& v){return collisions.friction(v);};
        auto grip=LedgeScan::scan(standing,dir,query,friction);
        if (!grip && state.hanging && state.contact && !input.onGround &&
            p.getPosDelta().y >= -.16f && p.getPosDelta().y <= 0.f)
            grip=LedgeScan::follow(standing,dir,*state.contact,query,friction);
        return grip;
    };
    return state.step(input,motion,k,feet,body,read(p.getPosDelta()),scan,
                      [&](Box const& b){return collisions.clear(b);});
}

// The integrated server can process several movement requests in one tick.
// Follow a bounded absolute point on each side, clipping against that side's
// own world. A missed tick must not propel the actor through a wall.
bool move(Player& p,Vector const& target,bool zipline){
    auto const body=bounds(p.getAABB());
    if(!body.valid() || p.isGliding() || p.isFlying() || (!zipline && p.isInWater()) || p.getVehicle() ||
       !p.isAlive() || p.isSpectator() || p.isSleeping())return false;
    Vector delta{};
    auto const feet=read(p.getFeetPos());
    for(int i=0;i<3;++i){
        delta[i]=target[i]-feet[i];
        if(!std::isfinite(delta[i]) || std::abs(delta[i])>(zipline?10.:(i==1?1.5:.8)))return false;
    }
    Collisions collisions{p.getDimensionBlockSource()};
    auto const step=obstacle::sweep(body,delta,collisions.query(body.sweptBounds(delta)));
    // Bedrock calculates prediction corrections from the movement step.
    // Writing a post-tick position here leaves the predicted body behind,
    // accumulating an opposite displacement while traversing the wall.
    *p.mBuiltInComponents->mStateVectorComponent->mPosDelta=Vec3{
        float(step[0]),float(step[1]),float(step[2])};
    p.setFallDistance(0);
    if(zipline)for(int i=0;i<3;++i)if(std::abs(step[i]-delta[i])>.001)return false;
    return true;
}
} // namespace parcool::ledge
