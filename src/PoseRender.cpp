#include "PoseRender.h"
#include "HideAdapter.h"

#if __has_include("../build/pose/PoseData.h")
#include "../build/pose/PoseData.h"
#include "PoseRig.h"
#include "PosePayload.h"
#include "PoseJumps.h"
#include "PoseGrapple.h"
#include "PoseZipline.h"
#include "Interop.h"

#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/model/models/DataDrivenGeometry.h"
#include "mc/client/model/models/DataDrivenModel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/actor/ActorRenderData.h"
#include "mc/client/renderer/actor/v2/GameplayRelatedRenderData.h"
#include "mc/client/renderer/actor/v2/DataDrivenRendererV2.h"
#include "mc/client/world/actor/animation/ClientAnimationComponent.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/entity/components/SwimAmountComponent.h"
#include "mc/world/actor/ActorFlags.h"
#include "mc/world/actor/RenderParams.h"
#include "mc/world/actor/animation/ActorAnimationControllerPlayer.h"
#include "mc/world/actor/animation/BoneOrientation.h"
#include "mc/world/actor/animation/BoneTransformType.h"
#include "mc/world/level/Level.h"
#include <Windows.h>
#include <atomic>
#include <bit>
#include <mutex>
#include <random>
#include <type_traits>
#include <vector>
#include <unordered_map>

namespace parcool::render {
namespace {
namespace rig = pose::rig;
using Bones = std::vector<::BoneOrientation>;
using Layers = std::unordered_map<::SkeletalHierarchyIndex,Bones>;
static_assert(int(BoneTransformType::Position)==0 && int(BoneTransformType::Rotation)==1);
constexpr pose::Clips clips{pose::data::fast_run,pose::data::fast_swim,pose::data::fast_swim_legs};
constexpr pose::JumpClips jumps{
    pose::data::back_flip,pose::data::front_flip,pose::data::side_flip,pose::data::stride,
    pose::data::jump_charging,pose::data::charge_jump,pose::data::long_jump,
    pose::data::slide,pose::data::kong_vault,pose::data::dash_vault,
    pose::data::speed_vault,pose::data::reverse_vault,
    pose::data::dodge_front,pose::data::dodge_back,pose::data::dodge_side,
    pose::data::wall_jump,pose::data::wall_run,pose::data::roll,pose::data::tap,
    pose::data::h_wall_run_left_to_wall,pose::data::dive,pose::data::dive,
    pose::data::dive_into_water,pose::data::skydive,pose::data::skydive_forward,
    pose::data::skydive_back,pose::data::skydive_left,pose::data::hide_in_block_crawl,{},
    pose::data::hang_moving_right,pose::data::hang_left_to_wall,pose::data::hang_back_to_wall,
    pose::data::climb_up,pose::data::climb_up_jump,pose::data::castaway,
    pose::data::hang_down_along_bar,pose::data::hang_down_orthogonal,
    pose::data::back_flip,pose::data::front_flip,pose::data::pole_climb,
    pose::data::slide_down_front,pose::data::slide_down_side};

struct Frame {
    std::uint64_t actor{};
    int dimension{}, tick{};
    pose::Clock clock{};
    pose::JumpStack air{};
    pose::GrappleBlend grapple{};
    pose::ZiplineBlend zipline{};
    pose::Vec feet{};
    float body{}, head{}, pitch{}, swim{};
    float bodyOld{}, headOld{}, pitchOld{}, swimOld{};
    bool fluid{};

    pose::Sample sample(float partial) const noexcept {
        auto yaw = [partial](float a,float b) { return a + std::remainder(b-a,360.f)*partial; };
        pose::View view{partial,yaw(bodyOld,body),yaw(headOld,head),
                        std::lerp(pitchOld,pitch,partial),std::lerp(swimOld,swim,partial),fluid};
        auto base=pose::overlay(air.compose(pose::sample(clips,clock,view),jumps,view),grapple.sample(view));
        return pose::overlay(base,zipline.sample(view,pose::data::ride_zipline_arms.front()));
    }
};

Frame latest;
std::mutex lifecycle, snapshots;
std::atomic_bool enabled{}, visible{};
std::atomic_uint64_t epoch{}, submitted{};
std::atomic_uint32_t active{};
bool frameHook{}, modelHook{}, geometryHook{}, controllerHook{};
thread_local unsigned depth{};

struct Guard {
    Guard() { ++active; }
    ~Guard() { --active; }
};

bool movesReserved(std::uint64_t actor, int tick) {
    HMODULE moves{};
    if (!GetModuleHandleExW(0,L"fABsPunchyMoves.dll",&moves)) return false;
    using Query=std::uint32_t(*)(std::uint32_t,std::uint64_t,std::int32_t) noexcept;
    auto released=std::bit_cast<Query>(GetProcAddress(moves,"PunchyMoves_ReleaseBodyV1"));
    bool reserved=!released || released(0,actor,tick)!=1;
    FreeLibrary(moves);
    return reserved;
}

bool epicReserved(std::uint64_t actor) {
    HMODULE epic{};
    if (!GetModuleHandleExW(0,L"fABsEpicFight.dll",&epic)) return false;
    auto combat=std::bit_cast<int(*)()>(GetProcAddress(epic,"EpicFight_InCombatV1"));
    auto emote=std::bit_cast<int(*)(std::uint64_t)>(GetProcAddress(epic,"EpicFight_EmoteV1"));
    bool reserved=!combat || combat()!=0 || !emote || emote(actor)!=0;
    FreeLibrary(epic);
    return reserved;
}

rig::Raw channels(BoneOrientationTransform const& transform) {
    auto const& p=transform.mData[0].get();
    auto const& r=transform.mData[1].get();
    return {p.x,p.y,p.z,r.x,r.y,r.z};
}
void write(BoneOrientationTransform& transform,rig::Raw const& raw) noexcept {
    auto& p=transform.mData[0].get();
    auto& r=transform.mData[1].get();
    p.x=raw[0]; p.y=raw[1]; p.z=raw[2];
    r.x=raw[3]; r.y=raw[4]; r.z=raw[5];
}

// Save the overwritten channels, including item scales only in cover.
// Nested controller passes can refresh the same
// hierarchy, but always blend from vanilla rather than our previous result.
struct Edit {
    std::shared_ptr<AnimationComponent> owner;
    SkeletalHierarchyIndex key;
    std::int64_t serial;
    std::size_t count;
    rig::Layout layout;
    pose::Sample frame;
    rig::Channels rest{}, saved{}, target{};
    bool written{}, entityHead{};
    rig::CapeMount cape{};
    rig::CoverSocket hands[2]{};
    bool concealed{};

    bool apply(Bones& bones) noexcept {
        if (bones.size()!=count) return false;
        rig::Channels base{};
        for (unsigned i=0;i<rig::written;++i) {
            auto& bone=bones[layout[i]];
            if (!rig::same(bone.mName->getString(),rig::names[i])) return false;
            base[i]=channels(*bone.mTransform);
            for (unsigned k=0;k<6;++k) {
                auto& value=base[i][k];
                if (!std::isfinite(value)) return false;
                if (written && value==target[i][k]) value=saved[i][k];
            }
        }
        rig::Channels next{};
        if (!rig::solve(frame,rest,base,next)) return false;
        saved=base;
        target=next;
        auto& head=bones[layout[rig::Skull]].mRotationRelativeMode;
        if (head==BoneAnimationRelativeMode::Entity) {
            entityHead=true;
            head=BoneAnimationRelativeMode::Parent;
        }
        for (unsigned i=0;i<rig::written;++i) write(*bones[layout[i]].mTransform,target[i]);
        if(cape.index>=0) {
            auto& b=bones[std::size_t(cape.index)];
            if(rig::same(b.mName->getString(),"cape")) {
                write(*b.mTransform,cape.pin(channels(*b.mTransform)));
                if(b.mRotationRelativeMode==BoneAnimationRelativeMode::Entity) {
                    cape.entity=true;
                    b.mRotationRelativeMode=BoneAnimationRelativeMode::Parent;
                }
            }
        }
        if(concealed)for(unsigned j=rig::ItemR;j<rig::Size;++j){
            auto& b=bones[layout[j]];
            if(rig::same(b.mName->getString(),rig::names[j]))
                hands[j-rig::ItemR].tuck(b.mTransform->mData[2].get());
        }
        written=true;
        return true;
    }
    void restore() const noexcept {
        if (!written) return;
        for (auto& [id,bones]:*owner->mBoneOrientations) {
            if (id!=key || bones.size()!=count) continue;
            if(concealed)for(unsigned j=rig::ItemR;j<rig::Size;++j){
                auto& b=bones[layout[j]];
                if(rig::same(b.mName->getString(),rig::names[j]))
                    hands[j-rig::ItemR].restore(b.mTransform->mData[2].get());
            }
            if(cape.pinned) {
                auto& b=bones[std::size_t(cape.index)];
                if(rig::same(b.mName->getString(),"cape")) {
                    write(*b.mTransform,cape.restore(channels(*b.mTransform)));
                    if(cape.entity && b.mRotationRelativeMode==BoneAnimationRelativeMode::Parent)
                        b.mRotationRelativeMode=BoneAnimationRelativeMode::Entity;
                }
            }
            for (unsigned i=0;i<rig::written;++i) {
                auto& bone=bones[layout[i]];
                if (!rig::same(bone.mName->getString(),rig::names[i])) continue;
                auto live=channels(*bone.mTransform);
                for (unsigned k=0;k<6;++k) if (live[k]==target[i][k]) live[k]=saved[i][k];
                write(*bone.mTransform,live);
                if (i==rig::Skull && entityHead && bone.mRotationRelativeMode==BoneAnimationRelativeMode::Parent)
                    bone.mRotationRelativeMode=BoneAnimationRelativeMode::Entity;
            }
            return;
        }
    }
};

struct Scope {
    static inline thread_local Scope* top{};
    Scope* previous{top};
    BaseActorRenderContext* context{};
    Actor* direct{};
    std::uint64_t generation{epoch.load()};
    std::vector<Edit> edits;

    Scope(BaseActorRenderContext* render,Actor* owner):context(render),direct(owner) { top=this; }
    Scope(Scope const&)=delete;
    ~Scope() {
        top=previous;
        for (auto it=edits.rbegin();it!=edits.rend();++it) it->restore();
    }
    void apply(ClientAnimationComponent& component,Bones& bones) {
        auto n=bones.size();
        if ((n!=17 && n!=22 && n!=26) || generation!=epoch.load()) return;
        auto& params=*component.mRenderParams;
        auto* actor=params.mActor;
        auto* render=context ? context : params.mBaseActorRenderContext;
        if (!actor || !render || (direct && actor!=direct) || actor->mAnimationComponent.get()!=&component ||
            !actor->isLocalPlayer() || !actor->hasRuntimeID() || actor->mRemoved || !actor->mLevel ||
            !actor->isAlive() || actor->isSleeping() || actor->isInvisible() || actor->isSpectator() ||
            actor->getStatusFlag(ActorFlags::IsInUi)) return;
        auto& screen=render->mScreenContext;
        if (screen.isDrawingFirstPersonObjects || screen.isCapturingPanorama || screen.isDrawingUI ||
            screen.isDrawingPersistentUIElement || screen.isDrawingEditorSelectionHighlight ||
            render->mIsRenderingOnMap || unsigned(screen.subClientId)!=0 ||
            render->mClientInstance.getLocalPlayer()!=actor || !std::isfinite(render->mFrameAlpha)) return;
        int view=render->mClientInstance.getOptions().getPlayerViewPerspective();
        if (view!=1 && view!=2) return;
        Frame state;
        {
            std::lock_guard lock(snapshots);
            state=latest;
        }
        if (!state.actor || state.actor!=std::uint64_t(actor->getRuntimeID().rawID) ||
            state.tick!=int(actor->mTickCount) || state.dimension!=int(actor->getDimensionId())) return;
        auto& map=*component.mBoneOrientations;
        auto entry=std::find_if(map.begin(),map.end(),[&](auto& kv){return &kv.second==&bones;});
        if (entry==map.end()) return;
        auto key=entry->first;
        std::int64_t serial=component.mLastUpdateFrame;
        for (auto* scope=this;scope;scope=scope->previous) for (auto& edit:scope->edits) {
            if (edit.owner.get()==&component && edit.key==key) {
                if (edit.serial==serial) edit.apply(bones);
                return;
            }
        }
        if (edits.size()>=4) return;
        auto const frame=state.sample(pose::unit(render->mFrameAlpha));
        if (!frame.applyBody || !(frame.blend>0)) return;
        // Older Moves versions own the draw. Newer ones can explicitly
        // return it while disabled, without overriding combat or replays.
        if (interop::replaying() || movesReserved(state.actor,state.tick) || epicReserved(state.actor)) return;
        std::array<rig::Node,26> nodes{};
        for (std::size_t i=0;i<n;++i) {
            auto& b=bones[i];
            auto const& scale=b.mDefaultTransform->mData[2].get();
            nodes[i]={b.mName->getString(),int(b.mParentBoneIndex),int(b.mParentSkeletalHierarchyIndex),
                      channels(*b.mDefaultTransform),{scale.x,scale.y,scale.z}};
        }
        rig::Layout layout{};
        if (!rig::identify({nodes.data(),n},int(key),layout)) return;
        Edit edit{actor->mAnimationComponent,key,serial,n,layout,frame};
        edit.concealed=cover::active();
        edit.cape.find({nodes.data(),n},layout,int(key));
        for (unsigned i=0;i<rig::written;++i) edit.rest[i]=nodes[layout[i]].rest;
        if (!enabled || generation!=epoch.load()) return;
        edits.push_back(std::move(edit));
        if (edits.back().apply(bones)) ++submitted;
    }
};

LL_TYPE_INSTANCE_HOOK(PoseFrame,ll::memory::HookPriority::High,DataDrivenRendererV2,
    &DataDrivenRendererV2::generateFrame,uint,GameplayRelatedRenderData const& data) {
    Guard guard;
    if (!visible || !data.mContext) return origin(data);
    Scope scope(data.mContext,nullptr);
    return origin(data);
}
LL_TYPE_INSTANCE_HOOK(PoseModel,ll::memory::HookPriority::High,DataDrivenModel,&DataDrivenModel::render,
    void,std::shared_ptr<::DataDrivenRenderer> renderer,ActorRenderData& data,Vec3 const& pos,Vec3 const& camera) {
    Guard guard;
    if (!visible || Scope::top || data.mIsInUI || !data.mActor || !data.mActor->isLocalPlayer())
        return origin(std::move(renderer),data,pos,camera);
    Scope scope(nullptr,data.mActor);
    origin(std::move(renderer),data,pos,camera);
}
LL_TYPE_INSTANCE_HOOK(PoseController,ll::memory::HookPriority::Normal,ActorAnimationControllerPlayer,
    &ActorAnimationControllerPlayer::$applyToPose,void,::ApplyAnimationContext const& context,
    ::RenderParams& params,Layers& dest,float weight) {
    Guard guard;
    struct Nested { Nested(){++depth;} ~Nested(){--depth;} } nested;
    origin(context,params,dest,weight);
    auto* actor=params.mActor;
    if (!visible || !Scope::top || depth!=1 || !actor || !actor->isLocalPlayer() ||
        !actor->mAnimationComponent || weight<=0) return;
    auto* component=actor->mAnimationComponent->tryGetClient();
    if (!component || &*component->mBoneOrientations!=&dest) return;
    try { for (auto& entry:dest) Scope::top->apply(*component,entry.second); }
    catch (...) {}
}
LL_TYPE_INSTANCE_HOOK(PoseGeometry,ll::memory::HookPriority::Low,ClientAnimationComponent,
    &ClientAnimationComponent::getBoneOrientationsFromGeometry,Bones&,DataDrivenGeometry const& geometry) {
    Guard guard;
    auto& bones=origin(geometry);
    if (visible && !depth && Scope::top) {
        try { Scope::top->apply(*this,bones); } catch (...) {}
    }
    return bones;
}

bool detach() {
    if (controllerHook) { if (!PoseController::unhook(true)) return false; controllerHook=false; }
    if (geometryHook) { if (!PoseGeometry::unhook()) return false; geometryHook=false; }
    if (modelHook) { if (!PoseModel::unhook()) return false; modelHook=false; }
    if (frameHook) { if (!PoseFrame::unhook()) return false; frameHook=false; }
    return true;
}
} // namespace

// A cooperating renderer validates the local third-person rig. The caller owns
// visibility, scale, item sockets and draw restoration.
extern "C" __declspec(dllexport) std::uint32_t fABsParcool_SampleBodyV1(
    std::uint32_t slot,std::uint64_t actor,int tick,int dimension,float alpha,
    float const* rest,float* live,std::uint32_t count) noexcept {
    Guard guard;
    if (slot || !actor || !rest || !live || count!=PARCOOL_BODY_FLOATS || !(alpha>=0.f && alpha<=1.f) ||
        !enabled || !visible) return 0;
    Frame state;
    auto generation=epoch.load();
    {
        std::lock_guard lock(snapshots);
        if (actor!=latest.actor || tick!=latest.tick || dimension!=latest.dimension) return 0;
        state=latest;
    }
    if (interop::replaying() || epicReserved(actor)) return 0;
    auto sample=state.sample(alpha);
    return enabled && generation==epoch.load() && pose::payload(sample,rest,live,count) ? 1u : 0u;
}
static_assert(std::is_convertible_v<decltype(&fABsParcool_SampleBodyV1),ParcoolSampleBodyFnV1>);

std::uint64_t submissions() noexcept { return submitted.load(); }

void reset() {
    std::lock_guard lock(snapshots);
    ++epoch;
    latest={};
    visible=false;
}

void tick(::LocalPlayer& p,bool running,bool fastSwimming,bool allow,Jumps events) {
    if (!enabled) return;
    if (!allow || !p.hasRuntimeID() || unsigned(p.getClientSubId())!=0 || !p.isAlive() ||
        p.isSleeping() || p.isGliding() || p.isSpectator() || p.getVehicle()) {
        reset();
        return;
    }
    Frame next;
    next.actor=std::uint64_t(p.getRuntimeID().rawID);
    if (!next.actor || epicReserved(next.actor)) { reset(); return; }
    next.dimension=int(p.getDimensionId());
    next.tick=int(p.mTickCount);
    auto pos=p.getFeetPos();
    next.feet={pos.x,pos.y,pos.z};
    next.bodyOld=p.getInterpolatedBodyRot(0.f);
    next.body=p.getInterpolatedBodyRot(1.f);
    next.headOld=p.getInterpolatedHeadRot(0.f);
    next.head=p.getInterpolatedHeadRot(1.f);
    next.pitch=p.getRotation().x;
    events.ledgeLook=p.getRotation().y;
    events.tickTime=float(next.tick);
    if (auto swim=p.getEntityContext().tryGetComponent<::SwimAmountComponent>()) {
        next.swimOld=swim->mSwimAmountPrev;
        next.swim=swim->mSwimAmount;
    } else next.swimOld=next.swim=p.isSwimming()?1.f:0.f;
    next.fluid=p.isInWater();
    float speed=p.getSpeed();
    bool grounded=p.isOnGround();
    bool crawling=(p.isCrawling() && !events.climbing) || events.slide;
    auto requested=running==fastSwimming ? pose::Action::None :
                   running ? pose::Action::FastRun : pose::Action::FastSwim;
    std::lock_guard lock(snapshots);
    if (!enabled) return;
    auto const& last=latest;
    if (last.actor==next.actor && last.dimension==next.dimension && last.tick==next.tick) return;
    bool same=last.actor==next.actor && last.dimension==next.dimension && int64_t(last.tick)+1==next.tick;
    next.pitchOld=same ? last.pitch : next.pitch;
    if (same) {
        next.clock=last.clock;
        next.air=last.air;
        next.grapple=last.grapple;
        next.zipline=last.zipline;
        pose::Vec delta{pos.x-last.feet.x,pos.y-last.feet.y,pos.z-last.feet.z};
        next.clock.advance(requested==next.clock.action,delta,speed);
        events.ledgeDx=delta.x;
        events.ledgeDz=delta.z;
        events.dy=delta.y;
        events.movementSpeed=speed;
        if (events.horizontalWall || events.hanging || next.air.count)
            events.horizontalDistance=pose::horizontalProgress(delta,speed);
    } else ++epoch;
    if (requested!=pose::Action::None && (requested!=next.clock.action || next.clock.release>=0))
        next.clock.start(requested);
    unsigned variant{};
    if (events.trick==TrickJump::Type::Forward || events.vault) {
        static thread_local std::minstd_rand random(static_cast<unsigned>(next.actor)^unsigned(next.tick));
        variant=std::uniform_int_distribution<unsigned>(0,3)(random);
    }
    if (crawling) next.clock={};
    next.air.step(grounded,events,variant,crawling);
    next.grapple.update(events.grapple);
    next.zipline.update(events);
    latest=next;
    visible=next.clock.action!=pose::Action::None || next.air.count>0 || next.grapple.visible() || next.zipline.visible();
}

bool start() {
    std::lock_guard lock(lifecycle);
    if (enabled) return true;
    if (!frameHook) frameHook=PoseFrame::hook()>=0;
    if (frameHook && !modelHook) modelHook=PoseModel::hook()>=0;
    if (modelHook && !geometryHook) geometryHook=PoseGeometry::hook()>=0;
    if (geometryHook && !controllerHook) controllerHook=PoseController::hook(true)>=0;
    if (!frameHook || !modelHook || !geometryHook || !controllerHook) {
        detach();
        return false;
    }
    reset();
    enabled=true;
    return true;
}

bool stop() {
    std::lock_guard lock(lifecycle);
    enabled=false;
    reset();
    return !active.load() && detach() && !active.load();
}
} // namespace parcool::render
#else
namespace parcool::render {
bool start() { return false; }
bool stop() { return true; }
void reset() {}
void tick(::LocalPlayer&,bool,bool,bool,Jumps) {}
std::uint64_t submissions() noexcept { return 0; }
}
#endif
