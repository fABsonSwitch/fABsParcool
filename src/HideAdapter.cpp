#include "HideAdapter.h"
#include "Hide.h"
#include "Interop.h"
#include "PoseRender.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/entity/components/MobHurtTimeComponent.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/ActorSoundIdentifier.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/HitResult.h"
#include <atomic>
#include <vector>

namespace parcool::cover {
namespace {
// Only the local host player is eligible. Do not grant flight, edit terrain,
// disable collision globally or make the player immune to combat.
State action;
Area area{};
Block const *a{},*b{};
int previousView=-1;
bool returnHost{};
std::atomic<Player*> protectedActor{};
std::atomic_bool occupied{};
Point feet(Player& p){
    auto const v=p.getFeetPos();
    return {v.x,v.y,v.z};
}
Block const* block(BlockSource& w,Cell pos){
    BlockPos cell{pos.x,pos.y,pos.z};
    return w.hasChunksAt(cell,0,false)?&w.getBlock(cell):nullptr;
}
bool select(LocalPlayer& p,bool landed){
    Point pos=feet(p);
    Cell cell;
    if(landed)cell={int(std::floor(pos.x)),int(std::floor(pos.y-.5)),int(std::floor(pos.z))};
    else{
        auto const& hit=p.getLevel().getHitResult();
        if(hit.mType!=HitResultType::Tile)return false;
        cell={hit.mBlock.x,hit.mBlock.y,hit.mBlock.z};
    }
    auto& w=p.getDimensionBlockSource();
    auto const& box=p.getAABB();
    auto const dir=p.getViewVector(1.f);
    auto found=find(cell,pos,{dir.x,dir.y,dir.z},box.max.x-box.min.x,box.max.y-box.min.y,
                    [&](Cell c)->std::string_view{
                        auto tile=block(w,c);
                        if(!tile)return {};
                        if(tile->isAir())return "minecraft:air";
                        return tile->getTypeName();
                    });
    if(!found)return false;
    area=*found;
    a=block(w,area.low);
    b=block(w,area.high);
    return a && b;
}
bool nearby(Player& p){
    Point pos=feet(p);
    return inReach(pos,area.center) || inReach(pos,area.start);
}
void effects(LocalPlayer& p) noexcept {
    // Visual failures must not interrupt placement or restoration.
    try {
        IClientInstance& client=p.mClient;
        if(client.isLeavingGame() || client.getLocalPlayer()!=&p || !p.mLevel ||
           !p.getLevel().isClientSide() || !nearby(p) || interop::replaying())return;
        auto& level=p.getLevel();
        auto& w=p.getDimensionBlockSource();
        // Java chooses one material at the hiding point, including for a
        // horizontal pair where the center lies on a cell boundary.
        Cell sound{int(std::floor(area.center.x)),int(std::floor(area.center.y+.2)),int(std::floor(area.center.z))};
        if(auto tile=block(w,sound);tile && !tile->isAir())
            level.playSound(SharedTypes::Legacy::LevelSoundEvent::BreakBlock,p.getFeetPos(),
                            int(tile->mNetworkId),ActorSoundIdentifier(p),false);
        auto* renderer=client.getLevelRenderer();
        if(!renderer)return;
        auto view=renderer->mLevelRendererPlayer.get();
        if(!view || &view->mLevel!=&level)return;
        // Bypass destruction events and the level terrain publisher. Physics
        // Pro monitors both. Only this viewer receives the two visual bursts.
        for(auto cell:{area.low,area.high}){
            auto tile=block(w,cell);
            if(!tile || tile->isAir())continue;
            BlockPos pos{cell.x,cell.y,cell.z};
            Vec3 center{float(cell.x)+.5f,float(cell.y)+.5f,float(cell.z)+.5f};
            view->addTerrainParticleEffect(pos,*tile,center,64.f,.25f,.5f);
            if(area.low==area.high)break;
        }
    }catch(...){}
}
void place(Player& p,Point dest){
    auto const old=p.getFeetPos();
    auto const offset=p.mBuiltInComponents->mStateVectorComponent->mPos->y-old.y;
    p._setPos({float(dest.x),float(dest.y)+offset,float(dest.z)});
    *p.mBuiltInComponents->mStateVectorComponent->mPosDelta=Vec3{};
    p.setFallDistance(0.f);
}
void leave(Player& p){
    if(!p.isAlive() || p.getVehicle() || !nearby(p))return;
    // A block may have appeared at the entry since hiding began.
    auto free=[&](Point target){
        auto const origin=p.getFeetPos();
        auto box=p.getAABB();
        Vec3 const d{float(target.x)-origin.x,float(target.y)-origin.y,float(target.z)-origin.z};
        box.min+=d;
        box.max+=d;
        box.min.y+=.001f;
        box.max.y=box.min.y+1.798f;
        auto& w=p.getDimensionBlockSource();
        if(!w.hasChunksAt(box,false))return false;
        std::vector<AABB> shapes;
        w.fetchAABBs(shapes,box,true);
        for(auto const& shape:shapes)if(shape.intersects(box))return false;
        return true;
    };
    if(free(area.start))place(p,area.start);
    else{
        Point roof=area.center;
        roof.y=area.high.y+1.;
        if(free(roof))place(p,roof);
    }
}
void restore(){
    if(previousView<0)return;
    if(auto c=ll::service::getClientInstance()){
        auto& options=c->getOptions();
        if(options.getPlayerViewPerspective()==1)options.setPlayerViewPerspective(previousView);
    }
    previousView=-1;
}
}
void reset(){
    restore();
    action={};
    occupied=false;
    returnHost=false;
    protectedActor=nullptr;
}
bool pending(){return action.doing || returnHost || previousView>=0;}
bool active(){return occupied.load();}
void local(LocalPlayer& p,bool allowed,bool land,bool sneak,bool held,render::Jumps& pose){
    bool const was=action.doing;
    bool changed=false;
    if(was){
        auto& w=p.getDimensionBlockSource();
        changed=block(w,area.low)!=a || block(w,area.high)!=b || !nearby(p);
    }
    bool const damaged=p.mBuiltInMobComponents->mMobHurtTimeComponent->mValue>0;
    if(action.tick(allowed && !returnHost,land,sneak,held,damaged,changed,[&]{return select(p,land);})){
        auto& options=p.mClient.getOptions();
        if(!was){
            previousView=options.getPlayerViewPerspective();
            effects(p);
        }
        if(options.getPlayerViewPerspective()!=1)options.setPlayerViewPerspective(1);
        place(p,area.position(action.age));
        pose.hiding=true;
        pose.hideStanding=area.upright;
        pose.hideYaw=area.yaw;
        occupied=true;
    }else if(was){
        occupied=false;
        returnHost=true;
        effects(p);
        restore();
        leave(p);
    }
}
void host(ServerPlayer& p){
    if(action.doing && p.isAlive() && !p.getVehicle() && nearby(p)){
        protectedActor=&p;
        place(p,area.position(action.age));
    }else{
        if(returnHost)leave(p);
        protectedActor=nullptr;
        returnHost=false;
    }
}
void hurt(ll::event::ActorHurtEvent& e){
    if(e.source().mCause==SharedTypes::Legacy::ActorDamageCause::Suffocation &&
       &e.self()==protectedActor.load())e.damage()=0;
}
} // namespace parcool::cover
