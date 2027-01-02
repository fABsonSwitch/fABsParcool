#include "GrappleAdapter.h"
#include "Interop.h"
#include "CableReplay.h"
#include "third_party/playback/abi.h"
#include "GrappleMesh.h"
#include "GrappleCamera.h"
#include "ZiplineAdapter.h"
#include "ZiplineMesh.h"
#include <glm/gtc/matrix_transform.hpp>
#include "Settings.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/mod/NativeMod.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/TessellatorQuadInfo.h"
#include "mc/client/renderer/TextureGroup.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/common/client/renderer/helpers/MeshHelpers.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/file/PathBuffer.h"
#include "mc/deps/core/renderer/RenderMaterialInfo.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/core_graphics/TextureSetLayerType.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include "mc/deps/minecraft_renderer/renderer/IsMissingTexture.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/renderer/MatrixStack.h"
#include "mc/deps/minecraft_renderer/renderer/RenderMaterial.h"
#include "mc/deps/minecraft_renderer/resources/ClientTexture.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include <atomic>

namespace parcool::hook {
namespace {
using namespace grapple;
struct Snapshot {
    uintptr_t level{};
    std::uint64_t actor{},cast{};
    int dimension{};
    Grapple state;
    Point feet{},oldFeet{},target{};
    RopeMotion motion;
    float hand{},tip{};
};
std::atomic<std::shared_ptr<Snapshot const>> active;
using Marker=std::array<float,2>;
constexpr Marker hidden{-1.f,-1.f};
std::atomic<Marker> marker{hidden};
std::atomic_uint64_t casts{},draws{},failed{},firstDraws{};
struct CameraFrame {
    LocalPlayer* player{};
    uintptr_t level{};
    uint64_t actor{};
    int dimension{};
    CameraMotion motion{};
    float fov{},roll{};
};
std::atomic<CameraFrame> cameraFrame{};
std::atomic_bool cameraActive{};
std::atomic_uint64_t fovFrames{},bankFrames{};
bool cableInstalled{},fovInstalled{},bankInstalled{};

bool matches(IClientInstance& client,CameraFrame const& frame) {
    if(interop::replaying())return false;
    auto* player=client.getLocalPlayer();
    if(!player || player!=frame.player || !player->hasRuntimeID() || !player->mLevel ||
       uint64_t(player->getRuntimeID().rawID)!=frame.actor || int(player->getDimensionId())!=frame.dimension ||
       reinterpret_cast<uintptr_t>(&player->getLevel())!=frame.level)return false;
    auto* camera=client.getCameraActor();
    if(!camera)camera=client.getCameraTargetActor();
    return camera==player;
}

// Preserve the camera selected by Moves or the game. Modify only the
// variable world FOV, never the fixed first-person hand projection.
LL_TYPE_INSTANCE_HOOK(GrappleFov,ll::memory::HookPriority::Low,LevelRendererPlayer,
    &LevelRendererPlayer::getFov,float,float alpha,bool variable) {
    float value=origin(alpha,variable);
    if(!variable || !cameraActive.load() || !(alpha>=0 && alpha<=1) || !std::isfinite(value))return value;
    auto frame=cameraFrame.load();
    float scale=frame.motion.fovScale(alpha,frame.fov);
    if(scale==1.f || !matches(mClientInstance,frame))return value;
    ++fovFrames;
    return value*scale;
}

LL_TYPE_INSTANCE_HOOK(GrappleBank,ll::memory::HookPriority::Low,LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera,void,::mce::Camera& camera,float alpha) {
    origin(camera,alpha);
    if(!cameraActive.load() || !(alpha>=0 && alpha<=1) || &camera!=&mClientInstance.getCamera())return;
    auto frame=cameraFrame.load();
    float roll=frame.motion.rollDegrees(alpha,frame.roll);
    if(roll==0.f || !matches(mClientInstance,frame) || camera.viewMatrixStack->stack->empty())return;
    auto& view=*camera.viewMatrixStack->getTop()._m;
    view=glm::rotate(glm::mat4{1.f},glm::radians(roll),glm::vec3{0,0,1})*view;
    camera.updateViewMatrixDependencies();
    ++bankFrames;
}
template<class V> Point unpack(V const& p){return {p.x,p.y,p.z};}

bool submit(BaseActorRenderContext& ctx,Point eye,char const* path,std::span<RopeVertex const> data,
            std::uint32_t tint=0xffffff) {
    if(data.empty())return true;
    if(data.size()%3)return false;
    auto& screen=ctx.mScreenContext;
    auto service=screen.tessellator.mBufferResourceService.lock();
    auto group=ctx.mClientInstance.getTextureGroup();
    if(!group || !service)return false;
    auto texture=group->getTexture(::ResourceLocation{Core::PathView(path)},false,{},cg::TextureSetLayerType::Color);
    if(!texture.mClientTexture || texture.mClientTexture->mIsMissingTexture==IsMissingTexture::Yes)return false;
    // The common particle shader receives black lighting in the live deferred
    // block-entity pass. Use the active entity material with a normal and tint.
    constexpr char const* name="item_in_hand_entity_alphatest_one_sided_color";
    mce::MaterialPtr material(mce::RenderMaterialGroup::switchable(),HashedString(name));
    auto const& info=material.mRenderMaterialInfoPtr.get();
    if(!info || !info->mPtr || info->mHashedName->getString()!=name)return false;
    Tessellator local(service);
    float r=((tint>>16)&255)/255.f,g=((tint>>8)&255)/255.f,b=(tint&255)/255.f;
    local.begin({},mce::PrimitiveMode::TriangleList,int(data.size()),false);
    for(std::size_t i=0;i<data.size();i+=3) {
        auto n=faceNormal(data[i].pos,data[i+1].pos,data[i+2].pos);
        glm::vec3 normal{float(n[0]),float(n[1]),float(n[2])};
        for(auto const& v:data.subspan(i,3)) {
            auto p=sub(v.pos,eye);
            local.mNextUV[0]->emplace(v.u,v.v);
            local.mNextNormal->emplace(normal,0.f);
            local.color(r*v.shade,g*v.shade,b*v.shade,1.f);
            local.vertex(float(p[0]),float(p[1]),float(p[2]));
        }
    }
    if(local.mCount!=data.size())return false;
    using Binding=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
    Binding const binding(std::in_place_type<mce::TexturePtr>,texture);
    MeshHelpers::renderMeshImmediately(screen,local,material,binding,OffscreenCaptureDescription{});
    return true;
}

struct ZipFrame : replay::Lines {
    std::uint64_t actor{};
    uintptr_t level{};
};
std::atomic<std::shared_ptr<ZipFrame const>> zipFrame;
std::atomic_uint64_t zipDraws{},zipFailures{};

std::atomic<std::shared_ptr<replay::Lines const>> recordedLines;
std::atomic<std::shared_ptr<replay::Swing const>> recordedSwing;
std::atomic_uint64_t replayWrites{},replayReads{},replayDraws{},replayErrors{};
void resetLines(void*) noexcept {recordedLines.store(nullptr);}
void resetSwing(void*) noexcept {recordedSwing.store(nullptr);}
template<class Frame,auto Decode,auto& sink>
void receive(void*, PlaybackRecord const* record) noexcept {
    try {
        if(record && record->structSize>=sizeof(*record) && record->channelVersion==1 &&
           record->size<=replay::limit && (!record->size || record->data)){
            ++replayReads;
            if(!record->size){sink.store(nullptr);return;}
            auto value=Decode({record->data,record->size});
            if(value){sink.store(std::make_shared<Frame>(std::move(*value)));return;}
        }
    }catch(...){}
    ++replayErrors;
    sink.store(nullptr);
}
struct Track {
    char const* name;
    PlaybackRecordFn receive;
    PlaybackResetFn clear;
    uint32_t id{};
    bool sent{};
    replay::Bytes previous;
    void connect(PlaybackApiV1 const& api){
        if(id)return;
        PlaybackChannelDesc desc{sizeof(desc),PLAYBACK_CHANNEL_STATE,1,0,name,nullptr,receive,clear};
        id=api.registerChannel(&desc);
    }
    void publish(PlaybackApiV1 const& api,replay::Bytes bytes){
        if(!id || (sent && previous==bytes))return;
        if(!api.writeRecord(id,0,bytes.empty()?nullptr:bytes.data(),uint32_t(bytes.size()))){
            ++replayErrors;
            return;
        }
        ++replayWrites;
        previous=std::move(bytes);
        sent=true;
    }
    void stop(PlaybackApiV1 const& api){
        if(id)api.unregisterChannel(id);
        id=0;
        sent=false;
        clear(nullptr);
    }
};
Track zipTrack{"fabs.parcool.ziplines",receive<replay::Lines,replay::readLines,recordedLines>,resetLines};
Track castTrack{"fabs.parcool.grapple",receive<replay::Swing,replay::readSwing,recordedSwing>,resetSwing};
static_assert(replay::limit==PLAYBACK_MOD_DATA_MAX_RECORD_SIZE);
void sample(PlaybackApiV1 const& api,void* user) {
    castTrack.connect(api);
    zipTrack.connect(api);
    PlaybackState state{};
    state.structSize=sizeof(state);
    static int64_t last=-1;
    static std::weak_ptr<ZipFrame const> previous;
    if(!api.getState(&state) || !(state.flags&PLAYBACK_STATE_RECORDING) ||
       (state.flags&PLAYBACK_STATE_RECORDING_PAUSED) || state.currentTick<last){
        zipTrack.sent=castTrack.sent=false;
        previous.reset();
        last=-1;
        if(!(state.flags&PLAYBACK_STATE_RECORDING) || (state.flags&PLAYBACK_STATE_RECORDING_PAUSED))return;
    }
    last=state.currentTick;
    auto& p=*static_cast<LocalPlayer*>(user);
    auto level=reinterpret_cast<uintptr_t>(&p.getLevel());
    auto lines=zipFrame.load();
    if(lines && (lines->level!=level || lines->dimension!=int(p.getDimensionId())))lines.reset();
    if(!zipTrack.sent || previous.lock()!=lines || (!lines && !zipTrack.previous.empty())){
        zipTrack.publish(api,lines?replay::encode(*lines):replay::Bytes{});
        previous=lines;
    }
    auto f=active.load();
    if(!f || !f->cast || f->level!=level || f->dimension!=int(p.getDimensionId())){
        castTrack.publish(api,{});
        return;
    }
    replay::Swing swing{f->dimension,f->hand,f->tip};
    RopePath path;
    for(int i=0;i<2;++i){
        auto feet=i?f->feet:f->oldFeet;
        auto point=shoulderOrigin(feet,obstacle::horizontal(p.getInterpolatedBodyRot(float(i)),1.));
        path.sample(f->state,point,float(i),settings::current().ropeSag,f->motion.offset);
        (i?swing.b:swing.a).swap(path.points);
    }
    castTrack.publish(api,replay::encode(swing));
}

void draw(BaseActorRenderContext& ctx,Snapshot const* grappleFrame,replay::Lines const* cables,
          replay::Swing const* swing=nullptr) {
    if(!ctx.mImpl || !ctx.mIsOnScreen || ctx.mIsRenderingOnMap ||
       ctx.mImpl->mOffscreenCaptureDescription->index()!=0)return;
    auto& client=ctx.mClientInstance;
    auto* p=client.getLocalPlayer();
    if(!p || !p->hasRuntimeID())return;
    auto actor=uint64_t(p->getRuntimeID().rawID);
    auto dim=int(p->getDimensionId());
    auto& screen=ctx.mScreenContext;
    auto& stack=screen.camera.worldMatrixStack.get();
    if(screen.isDrawingUI || screen.tessellator.mTessellating ||
       stack.stack->empty() || *stack.top()._m!=glm::mat4(1.f))return;
    auto eye=unpack(ctx.mImpl->mCameraPosition.get());
    if(cables && dim==cables->dimension) {
        for(auto const& line:cables->lines) {
            if(submit(ctx,eye,"textures/parcool/misc/zipline",line.vertices,line.color))++zipDraws;
            else ++zipFailures;
        }
    }
    if(swing && dim==swing->dimension) {
        thread_local std::vector<Point> points;
        thread_local RopeMesh replayMesh;
        Lens lens{eye,unit(unpack(screen.camera.mForward.get()))};
        float alpha=std::clamp(float(ctx.mFrameAlpha),0.f,1.f);
        interop::withPlayback([](PlaybackApiV1 const& api,void* v){
            PlaybackState s{};
            s.structSize=sizeof(s);
            if(api.getState(&s) && (s.flags&PLAYBACK_STATE_HAS_TICK_ALPHA) &&
               s.tickAlpha>=0 && s.tickAlpha<=1)*static_cast<float*>(v)=s.tickAlpha;
        },&alpha);
        replay::interpolate(*swing,std::isfinite(alpha)?alpha:0.f,points);
        bool held=replay::holdInView(points,eye,handOrigin(eye,unit(unpack(screen.camera.mForward.get())),
                                                         unit(unpack(screen.camera.mUp.get()))));
        replayMesh.first={};
        replayMesh.build(points,swing->hand,swing->tip,held?nullptr:&lens);
        if(!submit(ctx,eye,"textures/parcool/misc/grapple_rope",replayMesh.cable) ||
           !submit(ctx,eye,"textures/parcool/item/grappling_hook_model",replayMesh.tip))++replayErrors;
    }
    if(!grappleFrame || actor!=grappleFrame->actor || dim!=grappleFrame->dimension)return;
    auto const& f=*grappleFrame;
    Lens lens{eye,unit(unpack(screen.camera.mForward.get()))};
    if(!f.cast) {
        Marker projected=hidden;
        if(!screen.camera.projectionMatrixStack->stack->empty()) {
            auto proj=screen.camera.getProjectionMatrix();
            projected=lens.project(f.target,unpack(screen.camera.mRight.get()),unpack(screen.camera.mUp.get()),
                                   std::abs(proj[0][0]),std::abs(proj[1][1]));
        }
        marker.store(projected);
        return;
    }
    auto t=std::clamp(float(ctx.mFrameAlpha),0.f,1.f);
    if(!std::isfinite(t) || !(length(sub(eye,f.feet))<128.))return;
    auto feet=add(f.oldFeet,scale(sub(f.feet,f.oldFeet),t));
    bool first=client.getOptions().getPlayerViewPerspective()==0 && length(sub(eye,feet))<2.5;
    Point origin;
    if(first) {
        origin=handOrigin(eye,unit(unpack(screen.camera.mForward.get())),unit(unpack(screen.camera.mUp.get())));
    } else {
        origin=shoulderOrigin(feet,obstacle::horizontal(p->getInterpolatedBodyRot(t),1.));
    }
    thread_local RopePath path;
    thread_local RopeMesh mesh;
    thread_local uint64_t previous{};
    if(previous!=f.cast){previous=f.cast;mesh.first={};}
    path.sample(f.state,origin,t,settings::current().ropeSag,f.motion.offset);
    mesh.build(path.points,f.hand,f.tip,first?nullptr:&lens);
    if(mesh.cable.empty())return;
    if(submit(ctx,eye,"textures/parcool/misc/grapple_rope",mesh.cable) &&
       submit(ctx,eye,"textures/parcool/item/grappling_hook_model",mesh.tip)){
        ++draws;
        if(first)++firstDraws;
    } else ++failed;
}

LL_TYPE_INSTANCE_HOOK(CablePass,ll::memory::HookPriority::Low,LevelRendererPlayer,
    &LevelRendererPlayer::$renderBlockEntities,void,BaseActorRenderContext& ctx,bool alpha) {
    origin(ctx,alpha);
    if(alpha)return;
    auto f=active.load(std::memory_order_acquire);
    auto lines=zipFrame.load();
    auto level=reinterpret_cast<uintptr_t>(&mLevel);
    if(f && f->level!=level)f.reset();
    if(lines && lines->level!=level)lines.reset();
    auto recorded=recordedLines.load();
    auto swing=recordedSwing.load();
    if(!f && !lines && !recorded && !swing)return;
    if(interop::replaying()){
        if(!recorded && !swing)return;
        try{draw(ctx,nullptr,recorded.get(),swing.get());++replayDraws;}catch(...){++replayErrors;}
        return;
    }
    if(lines){
        auto* p=ctx.mClientInstance.getLocalPlayer();
        if(!p || !p->hasRuntimeID() || lines->actor!=uint64_t(p->getRuntimeID().rawID))lines.reset();
    }
    try {draw(ctx,f.get(),lines.get());}catch(...){++failed;if(lines)++zipFailures;}
}
} // namespace

void replayTick(LocalPlayer& p) noexcept {
    try{if(p.mLevel && p.hasRuntimeID())interop::withPlayback(sample,&p);}
    catch(...){++replayErrors;}
}

// Keep block lookups off the render thread. A stationary, unchanged line
// only needs occasional lighting refreshes as the time of day changes.
void updateZiplines(LocalPlayer* player,std::shared_ptr<zipline::Display const> const& scene) {
    static std::shared_ptr<zipline::Display const> previous;
    static Point origin{};
    static unsigned ticks{};
    if(!player || !scene || scene->graph.lines.empty()) {
        if(previous){previous.reset();zipFrame.store(nullptr);}
        return;
    }
    auto feet=unpack(player->getFeetPos());
    if(previous==scene && ++ticks<20 && length(sub(feet,origin))<8.)return;
    ticks=0;
    previous=scene;
    origin=feet;
    auto& region=player->getDimensionBlockSource();
    auto frame=std::make_shared<ZipFrame>();
    frame->actor=scene->actor;
    frame->dimension=scene->dimension;
    frame->level=reinterpret_cast<uintptr_t>(&player->getLevel());
    for(auto const& line:scene->graph.lines) {
        auto const& shape=line.shape;
        auto nearest=shape.position(std::clamp(shape.parameter(feet),0.f,1.f));
        BlockPos cell{int(std::floor(nearest[0])),int(std::floor(nearest[1])),int(std::floor(nearest[2]))};
        if(!region.hasChunksAt(cell,0,false))continue;
        auto& mesh=frame->lines.emplace_back(line);
        if(mesh.powered)continue;
        for(std::size_t i=0;i<mesh.samples.size();++i) {
            auto v=mesh.samples[i];
            BlockPos at{int(std::floor(v[0])),int(std::floor(v[1])),int(std::floor(v[2]))};
            if(region.hasChunksAt(at,0,false))mesh.light(i,std::clamp(region.getBrightness(at),.08f,1.f));
        }
    }
    zipFrame.store(std::move(frame));
}

void drawTarget(MinecraftUIRenderContext& ui,float width,float height) noexcept {
    auto xy=marker.load();
    if(xy==hidden)return;
    auto current=active.load();
    if(!current || current->cast)return;
    try {
        auto tex=ui.getTexture(::ResourceLocation{Core::PathView("textures/parcool/misc/grapple_target")},false);
        auto* data=tex.mClientTexture.get();
        if(!data || data->mIsMissingTexture==IsMissingTexture::Yes ||
           !(unsigned(data->mTextureLoadState)&unsigned(TextureLoadState::LoadedBit)))return;
        static HashedString const material("ui_textured_and_glcolor");
        float const size=float(settings::current().targetIndicatorSize);
        ui.drawImage(*data->mClientTexture,{std::round(xy[0]*width-size*.5f),std::round(xy[1]*height-size*.5f)},
                     {size,size},{0.f,0.f},{1.f,1.f},false);
        ui.flushImages(mce::Color{1,1,1,1},1.f,material);
    }catch(...) {++failed;}
}
void publishTarget(LocalPlayer& p,Point target) {
    auto prev=active.load();
    auto actor=uint64_t(p.getRuntimeID().rawID);
    int dim=int(p.getDimensionId());
    auto level=reinterpret_cast<uintptr_t>(&p.getLevel());
    if(prev && !prev->cast && prev->actor==actor && prev->dimension==dim &&
       prev->level==level && prev->target==target)return;
    auto f=std::make_shared<Snapshot>();
    f->actor=actor;
    f->dimension=dim;
    f->level=level;
    f->target=target;
    active.store(std::move(f),std::memory_order_release);
}
void publishCable(LocalPlayer& p,grapple::Grapple const& state) {
    auto prev=active.load();
    if(prev && !prev->cast){marker.store(hidden);prev.reset();}
    auto f=std::make_shared<Snapshot>();
    f->actor=uint64_t(p.getRuntimeID().rawID);
    f->dimension=int(p.getDimensionId());
    f->level=reinterpret_cast<uintptr_t>(&p.getLevel());
    f->state=state;
    f->feet=f->oldFeet=unpack(p.getFeetPos());
    if(prev && prev->actor==f->actor && prev->dimension==f->dimension && prev->level==f->level){
        f->cast=prev->cast;
        f->oldFeet=prev->feet;
        if(state.phase==Phase::Attached) {
            f->motion=prev->motion;
            f->motion.update(sub(f->feet,prev->feet),direction(state.rope.pivot,attachment(f->feet)));
        }
    } else f->cast=++casts;
    auto& region=p.getDimensionBlockSource();
    auto light=[&](Point v){
        BlockPos b{int(std::floor(v[0])),int(std::floor(v[1])),int(std::floor(v[2]))};
        return region.hasChunksAt(b,0,false)?std::clamp(region.getBrightness(b),.08f,1.f):1.f;
    };
    f->hand=light(attachment(f->feet));
    f->tip=light(state.rope.anchor);
    active.store(std::move(f),std::memory_order_release);
}
void clearCable() noexcept {active.store(nullptr);marker.store(hidden);}
void clearCamera() noexcept {cameraActive.store(false);}
void publishCamera(LocalPlayer& p,CameraMotion const& motion) {
    auto cfg=settings::current();
    if(!p.hasRuntimeID() || !(cfg.grappleFov>0 || cfg.grappleRoll>0)){clearCamera();return;}
    cameraFrame.store({&p,reinterpret_cast<uintptr_t>(&p.getLevel()),uint64_t(p.getRuntimeID().rawID),
                       int(p.getDimensionId()),motion,cfg.grappleFov,cfg.grappleRoll});
    cameraActive.store(true);
}
bool startRenderer() noexcept {
    try {
        cableInstalled=CablePass::hook()>=0;
        if(cableInstalled)fovInstalled=GrappleFov::hook()>=0;
        if(fovInstalled)bankInstalled=GrappleBank::hook()>=0;
        if(bankInstalled)return true;
    }catch(...) {}
    stopRenderer();
    return false;
}
bool stopRenderer() noexcept {
    clearCable();
    clearCamera();
    try {
        interop::withPlayback([](PlaybackApiV1 const& api,void*){
            zipTrack.stop(api);
            castTrack.stop(api);
        },nullptr);
        ll::mod::NativeMod::current()->getLogger().info("Replay cables writes {}, reads {}, passes {}, errors {}",
            replayWrites.load(),replayReads.load(),replayDraws.load(),replayErrors.load());
        if(bankInstalled && GrappleBank::unhook())bankInstalled=false;
        if(fovInstalled && GrappleFov::unhook())fovInstalled=false;
        if(cableInstalled && CablePass::unhook())cableInstalled=false;
        if(bankInstalled || fovInstalled || cableInstalled)return false;
        ll::mod::NativeMod::current()->getLogger().info("Zipline draws {}, failures {}",zipDraws.load(),zipFailures.load());
        ll::mod::NativeMod::current()->getLogger().info("Grapple camera FOV passes {}, bank passes {}",fovFrames.load(),bankFrames.load());
        ll::mod::NativeMod::current()->getLogger().info("Grapple casts {}, draws {}, first person {}, failed {}",
            casts.load(),draws.load(),firstDraws.load(),failed.load());
        return true;
    }catch(...){return false;}
}
} // namespace parcool::hook
