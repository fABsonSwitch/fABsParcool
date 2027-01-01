#include "GrappleAdapter.h"
#include "Grapple.h"
#include "GrappleInput.h"
#include "GrappleCamera.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
#include "mc/client/input/Keymapping.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/audio/SoundPlayerInterface.h"
#include "mc/deps/audio/ServerSoundHandle.h"
#include "mc/world/level/Level.h"
#include "mc/deps/vanilla_components/HorizontalCollisionFlagComponent.h"
#include "mc/deps/vanilla_components/VerticalCollisionFlagComponent.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/ShapeType.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/phys/HitResult.h"

namespace parcool::hook {
void publishCable(LocalPlayer&,grapple::Grapple const&);
void clearCable() noexcept;
void publishTarget(LocalPlayer&,grapple::Point);
void publishCamera(LocalPlayer&,grapple::CameraMotion const&);
void clearCamera() noexcept;
namespace {
using namespace grapple;
using Cell=std::array<int,3>;
using Box=obstacle::Box;

Point point(::Vec3 const& v) {return {v.x,v.y,v.z};}
::Vec3 nativePoint(Point p) {return {float(p[0]),float(p[1]),float(p[2])};}

struct Blocks {
    LocalPlayer& player;
    BlockSource& source;
    std::vector<::AABB> parts;
    bool missing{};

    bool loaded(BlockPos const& cell) {
        return cell.y>=source.getMinHeight() && cell.y<source.getMaxHeight()
            && source.hasChunksAt(cell,0,false);
    }

    std::optional<Hit> operator()(Point from,Point to) {
        auto ray=source.clip(nativePoint(from),nativePoint(to),false,::ShapeType::Collision,256,
            false,false,&player,[](::BlockSource const&,::Block const&,bool){return true;},false);
        if (ray.mType!=HitResultType::Tile || ray.mFacing>5) return {};
        if (!loaded(ray.mBlock)) {missing=true;return {};}
        // Bedrock face order is down, up, north, south, west, east.
        constexpr Point faces[]={{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
        return Hit{point(ray.mPos),faces[ray.mFacing],{ray.mBlock.x,ray.mBlock.y,ray.mBlock.z}};
    }

    std::optional<Box> bounds(Cell c) {
        BlockPos cell{c[0],c[1],c[2]};
        if (!loaded(cell)) {missing=true;return {};}
        auto const& block=source.getBlock(cell);
        ::AABB region{{float(c[0]),float(c[1]),float(c[2])},{float(c[0]+1),float(c[1]+1),float(c[2]+1)}};
        parts.clear();
        block.getBlockType().addCollisionShapes(block,source,cell,&region,parts,{});
        std::optional<Box> result;
        for (auto const& part:parts) {
            Box box{point(part.min),point(part.max)};
            if (!box.valid()) continue;
            if (!result) result=box;
            else for(int i=0;i<3;++i) {
                result->min[i]=std::min(result->min[i],box.min[i]);
                result->max[i]=std::max(result->max[i],box.max[i]);
            }
        }
        return result;
    }

    bool empty(Box b) {
        ::AABB box{nativePoint(b.min),nativePoint(b.max)};
        parts.clear();
        source.fetchAABBs(parts,box,true);
        for(auto const& part:parts) {
            if (part.max.x>b.min[0] && part.min.x<b.max[0] &&
                part.max.y>b.min[1] && part.min.y<b.max[1] &&
                part.max.z>b.min[2] && part.min.z<b.max[2]) return false;
        }
        return true;
    }
};

Grapple action;
CameraMotion cameraMotion;
Preview preview;
constexpr Rules cfg{};
Controls controls;

void cue(LocalPlayer& p, Phase before, Phase after) noexcept {
    if(before==after)return;
    try {
        auto audio=p.getLevel().getSoundPlayer();
        if(after==Phase::Flying)audio->play("parcool.grapple.shot",p.getPosition(),.7f,1.5f,std::nullopt);
        else if(after==Phase::Attached)audio->play("parcool.grapple.attach",p.getPosition(),.9f,1.4f,std::nullopt);
        else if(before==Phase::Attached)audio->play("parcool.grapple.detach",p.getPosition(),.4f,1.6f,std::nullopt);
    }catch(...) {}
}

Bindings bindings(LocalPlayer& p) {
    auto layout=p.mClient.getOptions().getCurrentKeyboardRemapping();
    Bindings result;
    if(layout) {
        for(auto const& mapping:*layout->mKeymappings) {
            if(mapping.mKeys->empty()) continue;
            result.map(*mapping.mAction,mapping.mKeys->front());
        }
    }
    return result;
}
} // namespace

bool key(int code,bool down) noexcept {
    return controls.key(code,down);
}

void reset() noexcept {
    if(cameraMotion.visible())clearCamera();
    cameraMotion={};
    clearCable();
    preview={};
    controls.sample({});
    action={};
}

static Result simulate(LocalPlayer& p,Frame const& f) noexcept {
    try {
        if(!f.enabled || p.isFlying() || p.isSpectator()) {reset();return {};}
        auto const& item=p.getSelectedItem();
        bool held=!item.isNull() && item.getTypeName()=="parcool:grappling_hook";
        bool capture=held && (f.canStart || action.phase!=Phase::Idle);
        auto keys=controls.sample(capture ? bindings(p) : Bindings{});
        bool attack=keys.attackPressed;
        bool show=capture && f.showTarget && !attack && action.phase==Phase::Idle;
        if(!show && preview.target) {preview.target.reset();clearCable();}
        if (!show && action.phase==Phase::Idle && !action.momentumTicks && !attack) return {};

        Blocks blocks{p,p.getDimensionBlockSource(),{}};
        Geometry geometry(blocks);
        grapple::Input in;
        in.held=held;
        in.attackPressed=held && attack && (f.canStart || action.phase!=Phase::Idle);
        in.use=keys.use;
        in.sneak=f.sneak;
        in.jumpPressed=f.jumpPressed;
        in.forward=f.forward;
        in.left=f.left;
        in.aim={point(p.getEyePos()),point(p.getViewVector(1.f)),point(p.getPosDelta())};
        if(show) {
            preview.update(geometry,in.aim,cfg,true);
            if(preview.target && !blocks.missing)publishTarget(p,preview.target->point);
            else clearCable();
            if(!action.momentumTicks)return {};
        }
        in.horizontalLook=obstacle::horizontal(p.getRotation().y,1.);
        in.feet=point(p.getFeetPos());
        in.grounded=p.isOnGround();
        in.fluid=f.inFluid;
        in.fallFlying=p.isGliding();
        if(auto collision=p.getEntityContext().tryGetComponent<::HorizontalCollisionFlagComponent>())
            in.horizontalCollision=collision->mCollidedOnXAxis || collision->mCollidedOnZAxis;
        in.verticalCollision=p.getEntityContext().hasComponent<::VerticalCollisionFlagComponent>();
        if(action.target) {
            auto const& b=action.target->block;
            BlockPos cell{b[0],b[1],b[2]};
            in.anchorGone=!blocks.loaded(cell) || blocks.source.getBlock(cell).isAir();
        }
        auto before=action.phase;
        auto velocity=action.step(in,cfg,geometry);
        if(blocks.missing || (velocity && !std::isfinite(dot(*velocity,*velocity)))) {
            reset();
            return {};
        }
        if(f.actionSounds)cue(p,before,action.phase);
        if(action.phase==Phase::Idle) {if(!show)clearCable();}
        else publishCable(p,action);
        bool active=action.phase!=Phase::Idle,attached=action.phase==Phase::Attached;
        Swing pose{};
        if(active)pose={true,attached,direction(action.rope.pivot,attachment(in.feet)),action.acceleration};
        return {velocity,active,attached,pose};
    } catch (...) {
        reset();
        return {};
    }
}
Result local(LocalPlayer& p,Frame const& f) noexcept {
    auto result=simulate(p,f);
    // Continue to decay through preview and idle ticks, even after changing
    // items. Avoid camera reads and publications outside of a swing.
    if(result.attached || action.momentumTicks>0 || cameraMotion.visible()) {
        try {
            Point toward{},look{};
            if(result.attached) {
                toward=sub(action.rope.pivot,point(p.getFeetPos()));
                look=obstacle::horizontal(p.getRotation().y,1.);
            }
            cameraMotion.advance(result.attached,action.momentumTicks>0,
                result.velocity.value_or(point(p.getPosDelta())),toward,look);
            if(cameraMotion.visible())publishCamera(p,cameraMotion);
            else clearCamera();
        } catch(...) {cameraMotion={};clearCamera();}
    }
    return result;
}
} // namespace parcool::hook
