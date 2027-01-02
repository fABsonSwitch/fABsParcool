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
#include "mc/entity/components_json_legacy/BreathableComponent.h"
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
#include <utility>
#include <vector>

namespace parcool::cover {
namespace {
// Only the local host player is eligible. Do not grant flight, edit terrain,
// disable collision globally or make the player immune to combat.
State action;
Area area{};
Block const *a{},*b{};
int previousView=-1;
std::optional<Exit> returnHost; // Local choice, waiting for the host.
std::optional<Exit> returnLocal; // Host chose the other exit instead.
ExitWatch watch;
Stride priorX,priorZ;
std::atomic<AABBShapeComponent const*> exiting{};
std::atomic<Point> intended{};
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
    std::optional<Point> target() {
        std::lock_guard guard(lock);
        if(!binding.shape)return {};
        return binding.target;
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
CoverAir air;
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
// Translate the position and collision box only. Callers own the velocity.
void shift(Player& p,Point dest){
    auto const old=p.getFeetPos();
    auto& state=*p.mBuiltInComponents->mStateVectorComponent;
    auto const offset=state.mPos->y-old.y;
    p._setPos({float(dest.x),float(dest.y)+offset,float(dest.z)});
    auto& box=*p.mBuiltInComponents->mAABBShapeComponent->mAABB;
    auto const move=boxShift({box.min.x,box.min.y,box.min.z},{box.max.x,box.max.y,box.max.z},dest);
    Vec3 const delta{float(move.x),float(move.y),float(move.z)};
    box.min+=delta;
    box.max+=delta;
}
void place(Player& p,Point dest,Phase step=Phase::Returning){
    shift(p,dest);
    auto& state=*p.mBuiltInComponents->mStateVectorComponent;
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
bool canLeave(Player& p){
    return p.isAlive() && !p.isSpectator() && !p.getVehicle() && nearby(p);
}
// A block may have appeared at the entry since hiding began.
bool standingRoom(Player& p,Point target){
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
}
// Undo only the replayed axes. Live axes keep their interpolation and the
// player keeps the velocity of this tick.
bool recover(Player& p,Point target){
    Point const now=feet(p);
    if(!standingRoom(p,target))return false;
    shift(p,target);
    auto& state=*p.mBuiltInComponents->mStateVectorComponent;
    auto settle=[&](Vec3& out){
        if(target.x!=now.x)out.x=state.mPos->x;
        if(target.y!=now.y)out.y=state.mPos->y;
        if(target.z!=now.z)out.z=state.mPos->z;
    };
    settle(*state.mPosPrev);
    if(auto render=p.getEntityContext().tryGetComponent<::RenderPositionComponent>())settle(*render->mValue);
    if(target.y!=now.y)p.setFallDistance(0.f);
    return true;
}
// Run before a new action can replace the area.
void afterExit(LocalPlayer& p,int hurtTime){
    auto const other=std::exchange(returnLocal,{});
    if(!canLeave(p)){ watch.cancel(); return; }
    Point const now=feet(p);
    if(other && watch.live && hurtTime<=watch.hurt){
        // The host found this exit blocked. Follow it only if the player has
        // not walked away in the meantime.
        Point const mine=destination(area,watch.preferred),dest=destination(area,*other);
        if(std::abs(now.x-mine.x)<.125 && std::abs(now.y-mine.y)<.125 && std::abs(now.z-mine.z)<.125 &&
           standingRoom(p,dest)){
            place(p,dest);
            watch.arm(*other,feet(p),hurtTime);
            return;
        }
    }
    auto& v=*p.mBuiltInComponents->mStateVectorComponent->mPosDelta;
    auto const last=watch.last;
    auto const replay=watch.observe(area,now,{v.x,v.y,v.z},hurtTime);
    if(!replay){
        priorX={now.x-last.x,v.x};
        priorZ={now.z-last.z,v.z};
        return;
    }
    if(ejectionSpeed({v.x,v.y,v.z}) && std::abs(now.y-replay->previous.y)<.005){
        auto const travel=intended.load();
        auto const prior=replay->previous;
        auto dest=replay->target;
        auto const x=priorX.resume(dest.x-prior.x,travel.x);
        auto const z=priorZ.resume(dest.z-prior.z,travel.z);
        if(x)dest.x=prior.x+x->distance;
        if(z)dest.z=prior.z+z->distance;
        if((x || z) && recover(p,dest)){
            v.x=x?float(x->speed):0.f;
            v.z=z?float(z->speed):0.f;
            watch.placed(feet(p));
            return;
        }
    }
    if(recover(p,replay->target) || recover(p,replay->previous)){
        if(idleEjection(replay->previous,feet(p),{v.x,v.y,v.z}))v.x=v.z=0.f;
        watch.placed(feet(p));
    }
    else watch.cancel();
}
std::optional<Exit> leave(Player& p,Exit preferred){
    if(!canLeave(p))return {};
    auto chosen=chooseExit(area,preferred,[&](Point target){return standingRoom(p,target);});
    if(chosen)place(p,destination(area,*chosen));
    return chosen;
}
// Keep a first step the host has already spent. Ground drag is the block's
// friction times .91. In the air or without room, stay on the exit point.
void follow(Player& p,Point dest,Point travel){
    auto const pos=feet(p);
    auto tile=block(p.getDimensionBlockSource(),
                    {int(std::floor(pos.x)),int(std::floor(pos.y-.5)),int(std::floor(pos.z))});
    if(!tile || tile->isAir() || !standingRoom(p,dest))return;
    shift(p,dest);
    float const drag=float(tile->getBlockType().mFriction)*.91f;
    auto& v=*p.mBuiltInComponents->mStateVectorComponent->mPosDelta;
    v.x=float(travel.x)*drag;
    v.z=float(travel.z)*drag;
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
    if(exiting.load(std::memory_order_relaxed)==&shape){
        auto const& v=*motion.mPosDelta;
        intended.store({v.x,v.y,v.z});
    }
    return localAnchor.owns(shape,motion) || hostAnchor.owns(shape,motion);
}
void reset(){
    exiting=nullptr;
    localAnchor.clear();
    hostAnchor.clear();
    restore();
    action={};
    watch={};
    occupied=false;
    pivot.store({});
    returnHost.reset();
    returnLocal.reset();
    protectedActor=nullptr;
}
bool pending(){return action.doing || returnHost || previousView>=0 || air.changed;}
void forgetAir(){air={};}
void settle(ServerPlayer& p){
    if(!air.changed)return;
    if(auto c=p.getEntityContext().tryGetComponent<BreathableComponent>())
        c->mBreathesSolids=air.update(c->mBreathesSolids,false);
    else air={};
}
bool active(){return occupied.load();}
void local(LocalPlayer& p,bool allowed,bool land,bool sneak,bool held,render::Jumps& pose){
    bool const was=action.doing;
    bool changed=false;
    if(was){
        auto& w=p.getDimensionBlockSource();
        changed=block(w,area.low)!=a || block(w,area.high)!=b || !nearby(p);
    }
    int const hurtTime=p.mBuiltInMobComponents->mMobHurtTimeComponent->mValue;
    bool const damaged=hurtTime>0;
    if(!was && (watch.live || returnLocal)){
        afterExit(p,hurtTime);
        if(!returnHost && !watch.remaining)watch.cancel();
    }
    if(action.tick(allowed && !returnHost,land,sneak,held,damaged,changed,[&]{return select(p,land);})){
        auto& options=p.mClient.getOptions();
        if(!was){
            watch={};
            returnLocal.reset();
            previousView=options.getPlayerViewPerspective();
            effects(p);
        }
        // A change made by the player or another mod while hidden is the view
        // to return to, such as Epic Fight leaving combat or Moves turning off.
        if(int const view=options.getPlayerViewPerspective();view!=1){
            previousView=view;
            options.setPlayerViewPerspective(1);
        }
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
        watch.arm(returnHost,feet(p),hurtTime);
    }
    if(!action.doing && watch.live && watch.remaining){
        if(was)priorX=priorZ={};
        intended.store({});
        exiting=&*p.mBuiltInComponents->mAABBShapeComponent;
    }else if(exiting.load())exiting=nullptr;
}
void host(ServerPlayer& p){
    if(action.doing && p.isAlive() && !p.isSpectator() && !p.getVehicle() && nearby(p)){
        if(auto c=p.getEntityContext().tryGetComponent<BreathableComponent>()){
            using Where=BreathableComponent::BreathableState;
            bool dry=(c->mBreathableState==Where::InSolids || c->mBreathableState==Where::InAir) &&
                      !p.isInWater() && !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava);
            c->mBreathesSolids=air.update(c->mBreathesSolids,dry);
        }else air={};
        protectedActor=&p;
        auto const target=area.position(action.age);
        place(p,target,phase(action.age));
        hostAnchor.bind(p,target);
    }else{
        auto const held=hostAnchor.target();
        if(held)hostAnchor.clear();
        if(returnHost && stillCovered(area,held,feet(p))){
            auto const before=feet(p);
            auto const confirmed=leave(p,*returnHost);
            if(!confirmed)watch.cancel();
            else if(*confirmed!=*returnHost)returnLocal=confirmed;
            else if(held){
                auto const travel=intended.load();
                if(auto const step=firstStep(*held,before,destination(area,*confirmed),travel))follow(p,*step,travel);
            }
        }
        if(returnHost)watch.renew();
        protectedActor=nullptr;
        returnHost.reset();
    }
}
void hurt(ll::event::ActorHurtEvent& e){
    if(e.source().mCause==SharedTypes::Legacy::ActorDamageCause::Suffocation &&
       &e.self()==protectedActor.load()){
        // A zero-damage hit still sets hurt time and would end cover. Only
        // cancel in-wall damage for the host player held inside the blocks.
        e.cancel();
    }
}
} // namespace parcool::cover
