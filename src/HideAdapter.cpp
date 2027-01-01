#include "HideAdapter.h"
#include "Hide.h"
#include "Interop.h"
#include "PoseRender.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/deps/vanilla_components/AABBShapeComponent.h"
#include "mc/entity/components/RenderPositionComponent.h"
#include "mc/entity/systems/MoveTowardsClosestSpaceSystemImpl.h"
#include "mc/entity/systems/VanillaOffsetSystem.h"
#include "mc/entity/components/MobHurtTimeComponent.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/actor/ActorSoundIdentifier.h"
#include "mc/world/actor/ActorType.h"
#include "mc/world/actor/ai/goal/target/NearestAttackableTargetGoal.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/HitResult.h"
#include <atomic>
#include <mutex>
#include <vector>

namespace parcool::cover {
namespace {
// Only the local host player is eligible. Do not grant flight, edit terrain,
// disable collision globally or make the player immune to combat.
State action;
Area area{};
Block const *a{},*b{};
int previousView=-1;
std::optional<Exit> returnHost;
ExitWatch watch;
std::atomic<Player*> protectedActor{};
std::atomic_bool occupied{};
struct Pivot { Actor const* owner{}; Cell low{},high{}; std::uint64_t solids{}; };
std::atomic<Pivot> pivot{};
LL_STATIC_HOOK(CoverView,ll::memory::HookPriority::Normal,&VanillaOffsetSystem::getCameraPosition,
    ::Vec3, ::Actor const& actor,float alpha) {
    auto eye=origin(actor,alpha);
    if(!occupied.load(std::memory_order_relaxed) || !(alpha>=0.f && alpha<=1.f))return eye;
    auto const view=pivot.load();
    if(view.owner!=&actor)return eye;
    auto const dir=actor.getViewVector(alpha);
    double const gap=cameraShift(view.low,view.high,{eye.x,eye.y,eye.z},{dir.x,dir.y,dir.z});
    if(gap>0.){
        auto const end=eye-dir*float(gap);
        if(clearPivot(view.low,view.high,{eye.x,eye.y,eye.z},{end.x,end.y,end.z},view.solids))return end;
    }
    return eye;
}
thread_local TargetGoal const* scanning{};
struct ScanScope {
    TargetGoal const* outer=scanning;
    explicit ScanScope(TargetGoal const* goal){scanning=goal;}
    ~ScanScope(){scanning=outer;}
};

bool matchesHead(ActorType type,ItemStack const& helmet){
    if(helmet.isNull())return false;
    auto const& name=helmet.getTypeName();
    switch(type){
        case ActorType::Skeleton:return name=="minecraft:skeleton_skull";
        case ActorType::Zombie:return name=="minecraft:zombie_head";
        case ActorType::Creeper:return name=="minecraft:creeper_head";
        case ActorType::Piglin:case ActorType::PiglinBrute:return name=="minecraft:piglin_head";
        default:return false;
    }
}
bool withinSight(Mob const& observer,Player const& hidden,double range){
    using Slot=::SharedTypes::Legacy::ArmorSlot;
    auto const& head=hidden.getArmor(Slot::Head);
    bool const invisible=hidden.isInvisible();
    int armor=0;
    if(invisible){
        armor=!head.isNull();
        for(auto slot:{Slot::Torso,Slot::Legs,Slot::Feet})armor+=!hidden.getArmor(slot).isNull();
    }
    // The Java hide action cancels sneaking locally, even if Sneak is held.
    double const radius=detectionRange(range,false,invisible,armor,matchesHead(observer.getEntityTypeId(),head));
    auto const a=observer.getFeetPos(), b=hidden.getFeetPos();
    double const x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z<=radius*radius;
}

// Scope the range adjustment to new nearest-target scans. Leave revenge
// goals, existing targets, line of sight, damage and other players alone.
LL_TYPE_INSTANCE_HOOK(Scan,ll::memory::HookPriority::Normal,NearestAttackableTargetGoal,
    &NearestAttackableTargetGoal::_selectTarget,bool){
    if(!occupied.load(std::memory_order_relaxed))return origin();
    ScanScope scope(this);
    return origin();
}
LL_TYPE_INSTANCE_HOOK(Candidate,ll::memory::HookPriority::Normal,TargetGoal,
    &TargetGoal::_matchesTargetTypes,bool,::Mob* observer,::Actor* target,bool see,::MobDescriptor const** out){
    if(scanning!=this || !observer || !target || !occupied.load(std::memory_order_relaxed))
        return origin(observer,target,see,out);
    auto* hidden=protectedActor.load();
    if(!hidden || target!=hidden)return origin(observer,target,see,out);
    ::MobDescriptor const* match=nullptr;
    if(!origin(observer,target,see,&match))return false;
    float range=match?float(match->mMaxDistance):0.f;
    if(range<=0.f)range=float(mWithinDefault);
    if(range>0 && std::isfinite(range) && !withinSight(*observer,*hidden,range))return false;
    if(out)*out=match;
    return true;
}
struct Anchor {
    std::atomic<AABBShapeComponent const*> address{};
    std::mutex lock;
    Binding binding;
    void clear() {
        std::lock_guard guard(lock);
        address=nullptr;
        binding={};
    }
    void bind(Player& p,Point target) {
        auto const* box=&*p.mBuiltInComponents->mAABBShapeComponent;
        std::lock_guard guard(lock);
        binding={box,&*p.mBuiltInComponents->mStateVectorComponent,target};
        address=box;
    }
    bool owns(AABBShapeComponent const& shape,StateVectorComponent const& motion) noexcept {
        if(address.load(std::memory_order_relaxed)!=&shape)return false;
        std::lock_guard guard(lock);
        return binding.matches(&shape,&motion,{motion.mPos->x,shape.mAABB->min.y,motion.mPos->z});
    }
};
Anchor localAnchor,hostAnchor;
// Bedrock performs a separate nearest-space push after travel. Ignore only
// the movement correction at an active cover point. No persistent actor flags.
LL_STATIC_HOOK(CoverPush,ll::memory::HookPriority::Normal,&::MoveTowardsClosestSpaceSystemImpl::doTick,void,
    ::StrictEntityContext const& entity,::ActorDataFlagComponent const& flags,
    ::AABBShapeComponent const& shape,::DepenetrationComponent const& depenetration,
    ::Optional<::MovementInterpolatorComponent const> interpolation,::StateVectorComponent& motion,
    bool client,::GetCollisionShapeViews const& views,::IConstBlockSource const& region) {
    if((client?localAnchor:hostAnchor).owns(shape,motion))return;
    origin(entity,flags,shape,depenetration,interpolation,motion,client,views,region);
}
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
void place(Player& p,Point dest,Phase step=Phase::Returning){
    auto const old=p.getFeetPos();
    auto& state=*p.mBuiltInComponents->mStateVectorComponent;
    auto const offset=state.mPos->y-old.y;
    p._setPos({float(dest.x),float(dest.y)+offset,float(dest.z)});
    auto& box=*p.mBuiltInComponents->mAABBShapeComponent->mAABB;
    auto const shift=boxShift({box.min.x,box.min.y,box.min.z},{box.max.x,box.max.y,box.max.z},dest);
    Vec3 const delta{float(shift.x),float(shift.y),float(shift.z)};
    box.min+=delta;
    box.max+=delta;
    *state.mPosDelta=Vec3{};
    // Preserve the three eased entry samples. Once stationary or returning,
    // do not interpolate from the collision-resolved position outside cover.
    if(step!=Phase::Entering && p.isLocalPlayer()){
        *state.mPosPrev=*state.mPos;
        if(auto render=p.getEntityContext().tryGetComponent<::RenderPositionComponent>())
            *render->mValue=*state.mPos;
    }
    p.setFallDistance(0.f);
}
std::optional<Exit> leave(Player& p,Exit preferred){
    if(!p.isAlive() || p.isSpectator() || p.getVehicle() || !nearby(p))return {};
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
    auto chosen=chooseExit(area,preferred,free);
    if(chosen)place(p,destination(area,*chosen));
    return chosen;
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
bool start(){return CoverPush::hook()>=0;}
bool stop(){return CoverPush::unhook();}
bool startView(){return CoverView::hook()>=0;}
bool stopView(){return CoverView::unhook();}
bool startScan(){return Scan::hook()>=0;}
bool stopScan(){return Scan::unhook();}
bool startCandidate(){return Candidate::hook()>=0;}
bool stopCandidate(){return Candidate::unhook();}
bool anchored(AABBShapeComponent const& shape,StateVectorComponent const& motion) noexcept {
    return localAnchor.owns(shape,motion) || hostAnchor.owns(shape,motion);
}
void reset(){
    localAnchor.clear();
    hostAnchor.clear();
    restore();
    action={};
    watch={};
    occupied=false;
    pivot.store({});
    returnHost.reset();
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
    if(!was && watch.remaining){
        auto& region=p.getDimensionBlockSource();
        if(watch.stale(feet(p),area,!damaged && block(region,area.low)==a && block(region,area.high)==b))
            leave(p,watch.preferred);
    }
    if(action.tick(allowed && !returnHost,land,sneak,held,damaged,changed,[&]{return select(p,land);})){
        auto& options=p.mClient.getOptions();
        if(!was){
            watch={};
            previousView=options.getPlayerViewPerspective();
            effects(p);
        }
        if(options.getPlayerViewPerspective()!=1)options.setPlayerViewPerspective(1);
        auto& region=p.getDimensionBlockSource();
        auto const mask=coverNeighbors(area.low,area.high,[&](Cell c){
            auto tile=block(region,c);
            return !tile || !tile->isAir();
        });
        pivot.store({&p,area.low,area.high,mask});
        auto const target=area.position(action.age);
        place(p,target,phase(action.age));
        localAnchor.bind(p,target);
        pose.hiding=true;
        pose.hideStanding=area.upright;
        pose.hideYaw=area.yaw;
        occupied=true;
    }else if(was){
        localAnchor.clear();
        occupied=false;
        pivot.store({});
        effects(p);
        restore();
        returnHost=leave(p,Exit::Entry);
        watch.arm(returnHost);
    }
}
void host(ServerPlayer& p){
    if(action.doing && p.isAlive() && !p.isSpectator() && !p.getVehicle() && nearby(p)){
        protectedActor=&p;
        auto const target=area.position(action.age);
        place(p,target,phase(action.age));
        hostAnchor.bind(p,target);
    }else{
        if(hostAnchor.address.load())hostAnchor.clear();
        if(returnHost){
            auto const confirmed=leave(p,*returnHost);
            if(confirmed)watch.preferred=*confirmed;
            else watch={};
        }
        protectedActor=nullptr;
        returnHost.reset();
    }
}
void hurt(ll::event::ActorHurtEvent& e){
    if(e.source().mCause==SharedTypes::Legacy::ActorDamageCause::Suffocation &&
       &e.self()==protectedActor.load())e.damage()=0;
}
} // namespace parcool::cover
