#include "GrappleAdapter.h"
#include "GrappleMesh.h"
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
template<class V> Point unpack(V const& p){return {p.x,p.y,p.z};}

bool submit(BaseActorRenderContext& ctx,Point eye,char const* path,std::span<RopeVertex const> data) {
    if(data.empty())return true;
    auto& screen=ctx.mScreenContext;
    auto service=screen.tessellator.mBufferResourceService.lock();
    auto group=ctx.mClientInstance.getTextureGroup();
    if(!group || !service)return false;
    auto texture=group->getTexture(::ResourceLocation{Core::PathView(path)},false,{},cg::TextureSetLayerType::Color);
    if(!texture.mClientTexture || texture.mClientTexture->mIsMissingTexture==IsMissingTexture::Yes)return false;
    mce::MaterialPtr material(mce::RenderMaterialGroup::common(),HashedString("particles_alpha"));
    auto const& info=material.mRenderMaterialInfoPtr.get();
    if(!info || !info->mPtr || info->mHashedName->getString()!="particles_alpha")return false;
    Tessellator local(service);
    local.begin({},mce::PrimitiveMode::TriangleList,int(data.size()),false);
    for(auto const& v:data) {
        auto p=sub(v.pos,eye);
        local.mNextUV[0]->emplace(v.u,v.v);
        local.color(v.shade,v.shade,v.shade,1.f);
        local.vertex(float(p[0]),float(p[1]),float(p[2]));
    }
    if(local.mCount!=data.size())return false;
    using Binding=std::variant<std::monostate,mce::TexturePtr,mce::ClientTexture,mce::ServerTexture>;
    Binding const binding(std::in_place_type<mce::TexturePtr>,texture);
    MeshHelpers::renderMeshImmediately(screen,local,material,binding,OffscreenCaptureDescription{});
    return true;
}

void draw(BaseActorRenderContext& ctx,Snapshot const& f) {
    if(!ctx.mImpl || !ctx.mIsOnScreen || ctx.mIsRenderingOnMap ||
       ctx.mImpl->mOffscreenCaptureDescription->index()!=0)return;
    auto& client=ctx.mClientInstance;
    auto* p=client.getLocalPlayer();
    if(!p || !p->hasRuntimeID() || uint64_t(p->getRuntimeID().rawID)!=f.actor ||
        int(p->getDimensionId())!=f.dimension)return;
    auto& screen=ctx.mScreenContext;
    auto& stack=screen.camera.worldMatrixStack.get();
    if(screen.isDrawingUI || screen.tessellator.mTessellating ||
       stack.stack->empty() || *stack.top()._m!=glm::mat4(1.f))return;
    auto eye=unpack(ctx.mImpl->mCameraPosition.get());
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
    if(!f || f->level!=reinterpret_cast<uintptr_t>(&mLevel))return;
    try {draw(ctx,*f);}catch(...){++failed;}
}
} // namespace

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
bool startRenderer() noexcept {
    try {return CablePass::hook()>=0;}catch(...){return false;}
}
bool stopRenderer() noexcept {
    clearCable();
    try {
        if(!CablePass::unhook())return false;
        ll::mod::NativeMod::current()->getLogger().info("Grapple casts {}, draws {}, first person {}, failed {}",
            casts.load(),draws.load(),firstDraws.load(),failed.load());
        return true;
    }catch(...){return false;}
}
} // namespace parcool::hook
