#include "Hud.h"
#include "ActionAudio.h"
#include <numbers>
#include "CrawlAdapter.h"
#include "ChargeJump.h"
#include "LongJump.h"
#include "FallAdapter.h"
#include "DodgeAdapter.h"
#include "Vault.h"
#include "StepSample.h"
#include "TravelStep.h"
#include "Wall.h"
#include "HorizontalWall.h"
#include "Dive.h"
#include "HideAdapter.h"
#include "Hide.h"
#include "LedgeAdapter.h"
#include "BarAdapter.h"
#include "GrappleAdapter.h"
#include "GlideGate.h"
#include "ZiplineAdapter.h"
#include "ZiplineRider.h"
#include "Friction.h"
#include "mc/deps/vanilla_components/HorizontalCollisionFlagComponent.h"
#include "mc/deps/vanilla_components/VerticalCollisionFlagComponent.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/actor/ActorDamageSource.h"
#include "mc/world/actor/ActorHurtResult.h"
#include "mc/world/actor/HurtParameters.h"
#include "mc/world/item/ItemStack.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "Obstacle.h"
#include "PoseRender.h"
#include "Slide.h"
#include "mc/entity/components/MobHurtTimeComponent.h"
#include "Interop.h"
#include "Learning.h"
#include "Motion.h"
#include "Settings.h"
#include "SuperSprint.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/client/ClientExitLevelEvent.h"
#include "ll/api/event/input/KeyInputEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/Bedrock.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/input/KeyboardRemappingLayout.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/input/HIDController.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/platform/UUID.h"
#include "mc/server/ServerPlayer.h"
#include "mc/world/attribute/AttributeInstance.h"
#include "mc/world/attribute/AttributeInstanceConstRef.h"
#include "mc/world/attribute/AttributeModifier.h"
#include "mc/world/attribute/MutableAttributeWithContext.h"
#include "mc/world/attribute/SharedAttributes.h"
#include "mc/world/level/Level.h"
#include "mc/comprehensive/ParticleType.h"
#include "mc/deps/audio/SoundPlayerInterface.h"
#include "mc/deps/audio/ServerSoundHandle.h"
#include "mc/deps/audio/PlayingSoundAttributes.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/effect/MobEffectInstance.h"
#include "Relay.h"
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <random>
#include <utility>

namespace parcool {
namespace {
using Id=std::uint64_t;
std::atomic_bool active{},accept{},full{},clientSpeed{},hostSpeed{};
std::atomic_int held{},menuHeld{},crawlHeld{},dodgeHeld{},hangHeld{};
std::atomic_bool holdingLedge{};
std::mutex simulation;
Motion motion;
SuperSprint sprint;
ChargeJump charge;
LongJump leap;
Slide slide;
TrickJump trick;
Vault vault;
StepSample travelled;
Wall wall;
HorizontalWall horizontal;
Dive dive;
Ledge ledgeState;
HangDown barState;
PoleClimb poleState;
SlideDown descent;
zipline::Rider rider;
bool isGlove(ItemStack const& item) {
    return !item.isNull() && item.getTypeName()=="parcool:traceur_gloves";
}
bool previousJump{};
Dodge dodgeState;
bool grounded{};
int wantJump{};
struct Launch {
    bool active{}, horizontal{};
    float x{},y{},z{};
    void apply(Player& player) const {
        if(!active)return;
        auto& v=*player.mBuiltInComponents->mStateVectorComponent->mPosDelta;
        if(horizontal){v.x=x;v.z=z;}
        v.y=y;
    }
};
struct Host {
    Id player{};
    float bonus{};
    bool ready{};
    Launch movement{};
    TravelStep vaultTarget{};
    bool wholeStep{}, launchStep{};
    std::optional<Slide::Step> nextSlide;
    float chargeDelta{},launchY{};
    bool clearFall{};
    bool alongWall{};
    bool hookMotion{};
    bool rollMotion{};
    bool zipline{},powered{};
    bool damageWithoutGlove{true};
    SlideDown::Host sliding{};
    bool slideStart{};
    std::optional<obstacle::Vector> ledgePoint;
    bool control{};
    int dimension{};
    GlideGate glide;
} host;

void resetMotion(){
    motion.reset();
    rider={};
    hook::ziplineAudio(nullptr,0);
    hook::diveAudio(nullptr,false,{});
    hook::reset();
    sprint.reset();
    charge.reset();
    leap.reset();
    slide.reset();
    vault.reset();
    travelled={};
    wall.reset();
    horizontal.reset();
    dive.reset();
    cover::reset();
    ledgeState.reset();
    barState.reset();
    poleState.reset();
    descent.reset();
    previousJump=false;
    holdingLedge=false;
    dodgeState.reset();
    dodge::reset();
    trick.reset();
    fall::reset();
    render::reset();
    crawl::reset();
    wantJump=0;
    grounded=false;
}
void clear() {
    accept=full=clientSpeed=hostSpeed=false;
    held=menuHeld=crawlHeld=dodgeHeld=hangHeld=0;
    {
        std::lock_guard lock(simulation);
        host={};
        zipline::reset();
        resetMotion();
        cover::forgetAir();
    }
    interop::reset();
    learning::reset();
    relay::reset();
    hud::reset();
}
// Apply the server's choices on top of the player's own settings. Hiding
// inside blocks needs host changes that a server does not make.
void remoteRules(settings::Config& c,relay::Rules const& r){
    using learning::Skill;
    c.enabled=c.enabled && r.enabled;
    c.skillTree=r.skillTree;
    c.damageWithoutGlove=r.damageWithoutGlove;
    c.hideInBlock=false;
    auto limit=[&](bool& on,Skill s){on=on && (r.allowed&learning::bit(s));};
    limit(c.fastRun,Skill::Run);limit(c.fastSwim,Skill::Swim);limit(c.crawl,Skill::Crawl);
    limit(c.chargeJump,Skill::ChargeJump);limit(c.vault,Skill::Vault);limit(c.breakfall,Skill::Breakfall);
    limit(c.trickJump,Skill::TrickJump);limit(c.longJump,Skill::LongJump);limit(c.dodge,Skill::Dodge);
    limit(c.dive,Skill::Dive);limit(c.skydive,Skill::Skydive);limit(c.horizontalWallRun,Skill::HorizontalWallRun);
    limit(c.wallJump,Skill::WallJump);limit(c.wallRun,Skill::WallRun);limit(c.castaway,Skill::Castaway);
    limit(c.slide,Skill::Slide);limit(c.hangOn,Skill::HangOn);limit(c.climbUp,Skill::ClimbUp);
    limit(c.poleClimb,Skill::PoleClimb);limit(c.slideDown,Skill::SlideDown);limit(c.hangDown,Skill::HangDown);
}
bool ownsKey(int code,int binding,bool down){
    if(!binding)return false;
    if(code==binding)return true;
    if(code!=VK_CONTROL || (binding!=VK_LCONTROL && binding!=VK_RCONTROL))return false;
    bool pressed=(GetAsyncKeyState(binding)&0x8000)!=0;
    return down==pressed;
}
void keyboard(ll::event::KeyInputEvent& e) {
    if(!active)return;
    int code=e.keyCode();
    bool down=e.isDown();
    if(!down){
        hook::key(code,false);
        if(ownsKey(code,held,false))held=0;
        if(code==crawlHeld)crawlHeld=0;
        if(code==dodgeHeld)dodgeHeld=0;
        if(code==hangHeld)hangHeld=0;
        if(code==menuHeld)menuHeld=0;
        return;
    }
    if(e.isCancelled() || e.controller().mTextboxIsFocused || interop::replaying())return;
    if(hud::key(code,true)){e.cancel();return;}
    if(!accept || hud::visible())return;
    auto client=ll::service::getClientInstance();
    if(!client || !client->getMouseGrabbed() || !client->isInGameInputEnabled())return;
    auto cfg=settings::current();
    if(!cfg.enabled)return;
    if(hook::key(code,true)){e.cancel();return;}
    if(code && code==cfg.menuBinding(full)){
        if(!menuHeld.exchange(code))hud::open();
        e.cancel();
    }else if(ownsKey(code,cfg.fastMove,true))held=cfg.fastMove;
    else if(code && code==cfg.crawlBinding(full))crawlHeld=code;
    else if(code && code==cfg.dodgeBinding(full))dodgeHeld=code;
    else if(code && code==cfg.hangKey)hangHeld=code;
}

// Separate UUIDs keep the passive base multiplier independent of the active
// movement bonus and leave potion and third-party modifiers intact.
bool speed(Player& player,float bonus,bool boots=false) {
    static auto const key=::mce::UUID::fromString("ab7cd50a-4289-4639-8352-7af12a7aa67c");
    static auto const bootKey=::mce::UUID::fromString("6826905b-06ad-44a2-be83-b4c37bf1851c");
    auto ref=player.getMutableAttribute(::SharedAttributes::MOVEMENT_SPEED());
    auto* attribute=ref.mInstance->mPtr;
    if(!attribute)return false;
    auto apply=[&](auto const& id,char const* name,float amount,::AttributeModifierOperation op) {
        auto const& modifiers=*attribute->mModifierList;
        auto it=std::find_if(modifiers.begin(),modifiers.end(),[&](auto const& m){return *m.mId==id;});
        if(it!=modifiers.end()){
            if(it->mAmount==amount && amount>0)return;
            attribute->removeModifier(id,*ref.mContext);
        }
        if(amount>0)attribute->addModifier(std::make_shared<::AttributeModifier>(
            id,name,amount,op,::AttributeOperands::OperandCurrent,false),*ref.mContext);
    };
    apply(key,bonus>0.03f?"parcool.modi.fast_swim":"parcool.modi.fast_run",bonus,
          ::AttributeModifierOperation::OperationAddition);
    apply(bootKey,"parcool.modi.traceur_boots",boots?.05f:0.f,::AttributeModifierOperation::OperationMultiplyBase);
    return bonus>0 || boots;
}

void local(LocalPlayer& p) {
    if(unsigned(p.getClientSubId())!=0)return;
    if(!active || !p.hasRuntimeID()){
        if(clientSpeed)clientSpeed=speed(p,0);
        if(p.hasRuntimeID()){
            std::lock_guard lock(simulation);
            Input input;
            input.enabled=false;
            crawl::local(p,input,motion,false,false,false);
            render::Jumps inactive;
            cover::local(p,false,false,false,false,inactive);
            ledgeState.reset();
            barState.reset();
            poleState.reset();
            descent.reset();
            host.slideStart=false;
            host.sliding.reset();
            previousJump=false;
            holdingLedge=false;
            host.ledgePoint.reset();
            host.zipline=host.powered=false;
            rider.stop();
            hook::ziplineAudio(nullptr,0);
            hook::diveAudio(nullptr,false,{});
            dodge::reset();
            fall::reset();
            host.control=false;
            host.glide={};
            hook::reset();
            crawl::setSkydive(false);
            host.nextSlide.reset();
            host.wholeStep=false;
            crawl::ownStep(p,false,false);
        }
        return;
    }
    IClientInstance& c=p.mClient;
    auto cfg=settings::current();
    Id id(p.getRuntimeID().rawID);
    bool const replay=interop::replaying();
    // A dedicated server with ParCool stands in for the integrated host.
    auto const remote=active?relay::poll(p,id):std::nullopt;
    if(remote)remoteRules(cfg,*remote);
    bool localWorld=(bool(ll::service::getServerInstance()) || remote) && !replay;
    bool playable=localWorld && cfg.enabled && p.isAlive() && !p.isSpectator();
    bool focused=playable && c.isInGameInputEnabled() && c.getMouseGrabbed() && !hud::visible();
    bool allowed=focused && !interop::blocked(id,replay);
    auto const combat=allowed?interop::combatFrame(id,int(p.getDimensionId())):interop::CombatFrame{};
    bool battle=combat.battle;
    accept=allowed;
    if(!allowed)held=crawlHeld=dodgeHeld=hangHeld=0;
    if(allowed){
        auto layout=c.getOptions().getCurrentKeyboardRemapping();
        full=layout && layout->mKeyboardType==::KeyboardType::FullKeyboard;
    }
    Input input;
    input.enabled=allowed && !p.getVehicle() && !p.isSleeping();
    input.fastMove=cfg.fastMove && held==cfg.fastMove;
    float forward{},left{};
    bool shift{},jump{},downCrawl=cfg.crawlBinding(full) && crawlHeld==cfg.crawlBinding(full);
    DodgeDirection dodgeDirection{};
    bool forwardDown{},backwardDown{},downDodge=cfg.dodgeBinding(full) && dodgeHeld==cfg.dodgeBinding(full);
    bool downGrab=cfg.hangKey && hangHeld==cfg.hangKey;
    if(auto move=p.getEntityContext().tryGetComponent<::MoveInputComponent>()){
        using F=::MoveInputState::Flag;
        auto down=[&](F f){return move->mRawInputState->mFlagValues->test(unsigned(f));};
        shift=down(F::SneakDown) || down(F::SneakInputCurrentlyDown);
        jump=down(F::JumpDown) || down(F::JumpInputCurrentlyDown) || down(F::JumpInputWasPressed);
        forward=move->mMove->y;
        left=move->mMove->x;
        input.forward=forward>0;
        forwardDown=down(F::Up) || down(F::UpLeft) || down(F::UpRight);
        backwardDown=down(F::Down) || down(F::DownLeft) || down(F::DownRight);
        dodgeDirection=DodgeDirection::sample(forwardDown,backwardDown,
            down(F::Left) || down(F::UpLeft) || down(F::DownLeft),
            down(F::Right) || down(F::UpRight) || down(F::DownRight),forward,left);
    }
    input.sprinting=p.isSprinting();
    input.slowed=p.isSneaking();
    input.onGround=p.isOnGround();
    // Java's fluid check covers lava as well as water.
    input.inFluid=p.isInWater() ||
        ::Actor::isInLiquid(SharedTypes::v1_26_20::MaterialType::Lava,p.getDimensionBlockSource(),p.getAABB(),{});
    input.standing=!input.slowed && !p.isCrawling() && !p.isSwimming();
    input.swimming=input.swimPose=p.isSwimming();
    input.flying=p.isFlying();
    input.fallFlying=p.isGliding();
    input.spectator=p.isSpectator();
    input.infinite=p.isCreative();
    input.runBlocked=p.isCrawling();
    input.useStamina=cfg.useStamina;
    float status=-1.f;
    auto dimension=int(p.getDimensionId());
    Motion state;
    render::Jumps jumps;
    audio::Starts sounds;
    std::optional<zipline::Rider::Dust> cableDust;
    {
        std::lock_guard lock(simulation);
        auto owner=localWorld?id:0;
        if(owner!=host.player || dimension!=host.dimension) {
            host={};
            host.player=owner;
            host.dimension=dimension;
            zipline::reset();
            resetMotion();
            learning::reset();
            relay::renew();
        }
        if(owner)zipline::clientTick(p,remote && accept);
        if(remote)host.ready=p.isAlive();
        if(!input.enabled || !host.ready)host.glide={};
        else if(host.glide.client(input.fallFlying)){
            p.stopGliding();
            input.fallFlying=false;
        }
        auto progress=learning::progress();
        using learning::Skill;
        auto has=[&](Skill s){return !cfg.skillTree || progress.learned(s);};
        input.allowRun=cfg.fastRun && has(Skill::Run);
        input.allowSwim=cfg.fastSwim && has(Skill::Swim);
        input.enabled=input.enabled && host.ready;
        // ActionProcessor updates the equipment-dependent limit and recovers
        // stamina before any action checks, including a one-tick dive landing.
        bool const worn=isGlove(p.getArmor(SharedTypes::Legacy::ArmorSlot::Torso));
        auto const& footwear=p.getArmor(SharedTypes::Legacy::ArmorSlot::Feet);
        // A same-dimension respawn can reuse the local player's runtime ID.
        // ParCool copies the unlocked actions on death, not the stamina pool.
        if(owner && !p.isAlive())motion.reset();
        motion.equipment(worn,playable && !footwear.isNull() && footwear.getTypeName()=="parcool:traceur_boots");
        motion.beginTick(input);
        if(playable && motion.exhausted && input.sprinting){
            p.setSprinting(false);
            input.sprinting=false;
        }
        bool const wasHiding=cover::active();
        bool const diveLanding=input.onGround && dive.doing;
        bool const wasOnLedge=ledgeState.controlling() || barState.doing || barState.moving || poleState.doing;
        bool const hideEligible=input.enabled && !wasOnLedge && cfg.hideInBlock && has(Skill::HideInBlock) &&
            !input.flying && !input.fallFlying && !input.inFluid && !input.swimming &&
            !motion.exhausted && !p.isCrawling() && !crawl::doing() &&
            !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava);
        cover::local(p,hideEligible,diveLanding,shift,downCrawl,jumps);
        bool const inCover=wasHiding || jumps.hiding;
        if(inCover){
            // Cover already placed the player. End ongoing actions as well as
            // blocking new presses so a latched dodge cannot overwrite the
            // return velocity on either side of the integrated simulation.
            cover::reserveMovement(input);
            shift=jump=downCrawl=downDodge=false;
            wantJump=0;
        }
        input.runBlocked=input.runBlocked || crawl::doing() || dodgeState.doing || dive.doing || wasOnLedge;
        host.control=input.enabled;
        host.damageWithoutGlove=cfg.damageWithoutGlove;
        auto v=p.getPosDelta();
        bool canCharge=cfg.chargeJump && has(Skill::ChargeJump) && !wasOnLedge;
        bool canLeap=cfg.longJump && has(Skill::LongJump) && !wasOnLedge;
        if(jump)wantJump=3;
        else if(wantJump>0)--wantJump;
        // Bedrock can set the launch velocity one tick before clearing onGround.
        bool takeoff=input.enabled && grounded && (!input.onGround || v.y>.3f) && v.y>0 && wantJump>0
                  && !input.flying && !input.fallFlying && !input.inFluid;
        Launch impulse;
        host.movement={};
        host.ledgePoint.reset();
        host.alongWall=false;
        host.chargeDelta=0;
        auto rope=hook::local(p,{cfg.grapple && input.enabled && !inCover,
                                 !input.fallFlying && !wasOnLedge && !horizontal.doing && !descent.doing && !rider.endpoints,
                                 jump && !previousJump,shift,input.inFluid,forward,left,cfg.grappleTarget,cfg.actionSounds});
        // Java writes the speed kept after a release before any other action
        // runs. Later actions may use it, and only an active hook blocks them.
        if(rope.velocity && !rope.active){
            auto const& d=*rope.velocity;
            Launch{true,true,float(d[0]),float(d[1]),float(d[2])}.apply(p);
            v=p.getPosDelta();
        }
        auto attr=p.getAttribute(::SharedAttributes::MOVEMENT_SPEED());
        float velocity=attr.mPtr?float(attr.mPtr->mCurrentValue):0.f;
        auto const feet=p.getFeetPos();
        auto const moved=travelled.update(unsigned(p.mTickCount),{feet.x,feet.y,feet.z});
        auto const& shape=p.getAABB();
        std::optional<zipline::Point> cablePoint;
        auto cables=zipline::snapshot();
        if(cfg.zipline && zipline::Rider::allowed(input,motion) && !inCover && !p.isCrawling() &&
           !wasOnLedge && !vault.doing && !horizontal.doing && !crawl::doing() && !dodgeState.doing &&
           !rope.active && cables && !cables->graph.lines.empty()) {
            zipline::Rider::Frame f;
            f.feet={feet.x,feet.y,feet.z};
            f.velocity={v.x,v.y,v.z};
            // A hook released on this tick already carries its swing speed.
            if(rope.velocity)f.velocity=*rope.velocity;
            f.look=obstacle::horizontal(p.getRotation().y,1.);
            f.forward=forward;
            f.left=left;
            f.width=shape.max.x-shape.min.x;
            f.fluid=input.inFluid;
            f.held=downGrab;
            f.jump=jump;
            f.jumpPressed=jump && !previousJump;
            if(auto collision=p.getEntityContext().tryGetComponent<::HorizontalCollisionFlagComponent>())
                f.collision=collision->mCollidedOnXAxis || collision->mCollidedOnZAxis;
            f.collision=f.collision || p.getEntityContext().hasComponent<::VerticalCollisionFlagComponent>();
            if(attr.mPtr && attr.mPtr->mDefaultValue>0.f)f.speedRatio=velocity/attr.mPtr->mDefaultValue;
            cablePoint=rider.tick(cables->graph,f);
        }else rider.stop();
        host.zipline=host.powered=false;
        if(cablePoint) {
            input.runBlocked=true;
            input.fastMove=input.sprinting=false;
            if(p.isSprinting())p.setSprinting(false);
            canCharge=canLeap=false;
            downCrawl=downDodge=false;
        }
        bool const onRope=rope.active || cablePoint.has_value();
        jumps.grapple=rope.pose;
        host.hookMotion=false;
        if(takeoff && canCharge && charge.doing && !onRope){
            auto extra=charge.onJump();
            if(extra>0){
                impulse={true,false,0,v.y+float(extra),0};
                host.chargeDelta=float(extra);
                host.launchY=p.getFeetPos().y;
            }
        }
        motion.stepLocomotion(input);
        wall.local(p,input,motion,sprint,jump,takeoff || leap.started,cfg.wallJump && has(Skill::WallJump),
                   cfg.wallRun && has(Skill::WallRun),crawl::doing() || vault.doing || horizontal.doing || wasOnLedge ||
                   rope.active || descent.doing || cablePoint.has_value());
        if(wall.jumped || wall.ran){
            impulse={true,true,float(wall.x),float(wall.y),float(wall.z)};
            host.chargeDelta=0;
        }
        host.clearFall=wall.jumped || rope.attached;
        if(rope.attached)p.setFallDistance(0.f);
        sprint.step(input,motion,cfg.enableActionsWithSprint,cfg.superSprint);
        static thread_local std::minstd_rand draws{static_cast<unsigned>(GetTickCount64())};
        auto variant=[](){return std::uniform_int_distribution<int>(0,7)(draws);};
        vault.local(p,input,motion,sprint,moved,velocity,sprint.doing?variant():0,cfg.vault && has(Skill::Vault)
                    && !wall.jumped && !wall.ran && !cablePoint);
        horizontal.step(input,motion,sprint,downDodge,wall.jumped,
                        cfg.horizontalWallRun && has(Skill::HorizontalWallRun) && !vault.doing && !wall.ran && !dive.doing && !onRope,
                        [&]{
                            try{return Wall::sample(p,false,true);}
                            catch(...){return Wall::Frame{};}
                        });
        if(horizontal.doing){
            impulse={true,true,float(horizontal.x),float(horizontal.y),float(horizontal.z)};
            host.alongWall=true;
        }
        if(leap.step(input,motion,sprint,shift,v.x,v.y,v.z,p.getRotation().y,canLeap && !vault.doing && !horizontal.doing,inCover)){
            auto boost=p.getEffect(8u);
            float normal=.42f+(boost?.1f*(1+boost->mAmplifier):0.f);
            // Apply the local air input once. The integrated host receives
            // the same velocity even when its sprint flag is a tick behind.
            auto const direction=obstacle::horizontal(p.getRotation().y,1.);
            double const push=(p.isSprinting()?.026:.02)*.98/std::max(1.,std::hypot(double(forward),double(left)));
            impulse={true,true,float(leap.x+push*(direction[0]*forward+direction[2]*left)),
                     float(leap.jumpY(normal)),float(leap.z+push*(direction[2]*forward-direction[0]*left))};
        }
        if(canLeap && leap.showStatus(sprint,motion))status=leap.progress(sprint);
        if(vault.doing && !vault.yielded)impulse={true,true,float(vault.x),float(vault.y),float(vault.z)};
        double const dy=dive.height.update(unsigned(p.mTickCount),p.getFeetPos().y);
        dive.step(input,motion,{dy,forward,left,jump,downCrawl,
                  takeoff,leap.started,!inCover && !wasOnLedge && !cablePoint && !rope.active && cfg.dive && has(Skill::Dive) && !impulse.active &&
                  (input.onGround || !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava)),
                  cfg.skydive && has(Skill::Skydive)},[&](bool air){return obstacle::diveClear(p,air);});
        hook::diveAudio(cfg.actionSounds && input.enabled?&p:nullptr,dive.doing,moved);
        jumps.diving=dive.doing;
        jumps.airDive=dive.inAir;
        jumps.diveInitial=dive.initial;
        jumps.divePrevious=dive.previous;
        jumps.diveCurrent=dive.current;
        jumps.divedIntoWater=dive.enteredWater;
        jumps.sky=dive.sky;
        jumps.leanForward=dive.leanForward*.1f;
        jumps.leanLeft=dive.leanLeft*.1f;
        crawl::setSkydive(dive.sky);
        if(dive.sky){
            auto& delta=*p.mBuiltInComponents->mStateVectorComponent->mPosDelta;
            delta.y=Dive::vertical(delta.y);
        }
        bool canTrick=cfg.trickJump && has(Skill::TrickJump) && !vault.doing && !dive.doing;
        if(takeoff && canTrick && input.standing && !impulse.active)trick.onJump();
        bool clearAhead=trick.jumped && canTrick && sprint.doing && obstacle::trickClear(p);
        jumps.trick=trick.step(input,motion,sprint,forwardDown,backwardDown,clearAhead,
                               clearAhead?variant():0,canTrick,false,combat.movementLocked);
        jumps.strideMirror=trick.strideMirror;
        bool const canCrawl=cfg.crawl && has(Skill::Crawl);
        // A grab may start during Vault or Horizontal Wall Run and replaces
        // their movement. Every other queued impulse still prevents it.
        bool const wallStep=horizontal.doing || (vault.doing && !vault.yielded);
        bool const grabAllowed=input.enabled && !inCover && !dive.doing && (!impulse.active || wallStep) && !onRope &&
            !p.isCrawling() && !crawl::doing() &&
            (!(downGrab || wasOnLedge) || !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava));
        Ledge::Keys grab{downGrab,jump,backwardDown,wall.jumped,
            cfg.hangOn && has(Skill::HangOn) && grabAllowed && !barState.doing && !barState.moving && !poleState.doing,
            cfg.climbUp && has(Skill::ClimbUp),cfg.castaway && has(Skill::Castaway),canCrawl,battle,
            forward,left,p.getRotation().y,velocity,combat.inaction};
        Ledge::Result grip;
        try{grip=ledge::update(p,ledgeState,input,motion,grab);}
        catch(...){ledgeState.reset();}
        HangDown::Frame barFrame;
        barFrame.feet={feet.x,feet.y,feet.z};
        barFrame.delta=moved;
        barFrame.vy=v.y;
        barFrame.yaw=p.getRotation().y;
        barFrame.speed=velocity;
        barFrame.height=shape.max.y-shape.min.y;
        barFrame.forward=forward;
        barFrame.left=left;
        barFrame.held=downGrab;
        barFrame.jumpPressed=jump && !previousJump;
        previousJump=jump;
        barFrame.crouching=input.slowed;
        barFrame.allowed=cfg.hangDown && has(Skill::HangDown) && grabAllowed;
        barFrame.blocked=ledgeState.controlling() || grip.launch || wall.jumped || poleState.doing;
        barState.step(input,motion,barFrame,[&]{return bar::scan(p);});
        if(barState.moving){
            grip.hasTarget=true;
            grip.target={feet.x+barState.x,feet.y+barState.y,feet.z+barState.z};
        }
        PoleClimb::Frame pole;
        pole.feet=barFrame.feet;
        pole.velocityY=v.y;
        pole.forward=forward;
        pole.left=left;
        pole.yaw=barFrame.yaw;
        pole.height=barFrame.height;
        pole.width=shape.max.x-shape.min.x;
        pole.held=downGrab;
        pole.leftWall=wall.jumped;
        pole.allowed=cfg.poleClimb && has(Skill::PoleClimb) && grabAllowed && !barState.doing && !descent.doing &&
                     !grip.hasTarget && !grip.launch && !ledgeState.controlling();
        if(pole.allowed && pole.held){
            try{pole.direction=Wall::sample(p,false,true).direction;}
            catch(...){pole.allowed=false;}
        }
        if(poleState.step(input,motion,pole,[&](int x,int y,int z){return bar::query(p,x,y,z);})){
            grip.hasTarget=true;
            grip.target=poleState.target;
        }
        bool onLedge=ledgeState.controlling() || barState.doing || barState.moving || poleState.doing || cablePoint.has_value();
        bool const canDescend=grabAllowed && cfg.slideDown && has(Skill::SlideDown) &&
            !vault.doing && !horizontal.doing &&
            !onLedge && !grip.launch && ledgeState.exit.type!=LedgeExit::Type::Castaway;
        bool handProtection=worn || ((descent.doing || downGrab) &&
            (isGlove(p.getSelectedItem()) || isGlove(p.getOffhandSlot())));
        descent.step(input,motion,downGrab,wall.jumped,canDescend,forward,left,velocity,[&]{
            try{return Wall::sample(p,false,false);}catch(...){return Wall::Frame{};}
        },SlideDown::deceleration+(handProtection?.1:0.));
        if(descent.doing){
            impulse={true,true,float(descent.x),float(descent.y),float(descent.z)};
            if(descent.started)host.slideStart=true;
            onLedge=true;
        }else host.slideStart=false;
        holdingLedge=ledgeState.hanging || barState.doing || descent.doing || cablePoint.has_value();
        crawl::local(p,input,motion,downCrawl,sprint.doing,!inCover && !onLedge && canCrawl &&
                     !dodgeState.doing && !horizontal.doing && !dive.doing,grip.low,bool(remote));
        if(cablePoint){
            if(rider.commitMove(ledge::move(p,*cablePoint,true),input,motion)){
                host.ledgePoint=cablePoint;
                host.zipline=true;
                host.powered=rider.powered;
                cableDust=rider.dust({feet.x,feet.y,feet.z},moved,1.8);
                jumps.riding=true;
                jumps.cableAxis=rider.axis;
                jumps.rideAngle=rider.angle;
                host.clearFall=true;
            }
        }else if(grip.hasTarget){
            if(ledge::move(p,grip.target)){
                host.ledgePoint=grip.target;
                if(wallStep){
                    // The grip owns this step on both sides. Vault loses its
                    // path for good. The next tick ends both with Super Sprint.
                    impulse={};
                    host.movement={};
                    host.alongWall=false;
                    host.chargeDelta=0;
                    vault.yielded=vault.doing;
                }
            }
            else{ledgeState.reset();barState.reset();poleState.reset();holdingLedge=onLedge=false;}
        }
        hook::ziplineAudio(host.zipline && cfg.actionSounds?&p:nullptr,zipline::Rider::volume(barFrame.delta));
        if(grip.launch){
            auto const& d=grip.velocity;
            impulse={true,true,float(d[0]),float(d[1]),float(d[2])};
            host.chargeDelta=0;
            host.alongWall=false;
        }
        jumps.traverse(barState,poleState,descent);
        if(ledgeState.hanging && ledgeState.contact){
            jumps.hanging=true;
            jumps.fullWall=ledgeState.contact->fullWall;
        }
        jumps.climbing=ledgeState.climbing();
        jumps.climbJump=ledgeState.started && ledgeState.exit.type==LedgeExit::Type::Jump;
        jumps.castaway=ledgeState.started && ledgeState.exit.type==LedgeExit::Type::Castaway;
        if(jumps.hanging || jumps.climbing || jumps.castaway){
            auto const d=jumps.hanging?ledgeState.contact->direction:ledgeState.exit.direction;
            jumps.ledgeYaw=float(std::atan2(-double(d.x),double(d.z))*180./std::numbers::pi);
        }
        slide.step(input,motion,crawl::doing(),crawl::requestSlide(),p.getRotation().y,
                   velocity,cfg.slide && has(Skill::Slide));
        Dodge::Combat const dodgeCombat{id,dimension,combat.generation,cfg.dodgeBinding(full),combat.nativeKey,
                                        forward,left,interop::dodgeExchange};
        dodgeState.step(input,motion,downDodge,dodgeDirection.forward,dodgeDirection.left,p.getRotation().y,velocity,
                        cfg.dodge && has(Skill::Dodge) && !crawl::doing() && !impulse.active && !onLedge,battle,
                        combat.handlesDodge ? &dodgeCombat : nullptr);
        dodge::local(p,dodgeState);
        auto landing=fall::local(id,input,motion,downDodge,cfg.breakfall && has(Skill::Breakfall),
                                p.getRotation().y,velocity);
        if(!host.ledgePoint && (landing.active || slide.doing)){
            auto& delta=*p.mBuiltInComponents->mStateVectorComponent->mPosDelta;
            delta.x=landing.active?landing.x:float(slide.x);
            delta.z=landing.active?landing.z:float(slide.z);
        }
        charge.step(input,motion,shift,forward,left,canCharge);
        if(canCharge && charge.isCharging())status=charge.progress();
        jumps.longJump=leap.started;
        jumps.wallJump=wall.jumped;
        jumps.wallMirror=wall.mirrored;
        jumps.wallRun=wall.ran;
        jumps.horizontalWall=horizontal.doing && !host.ledgePoint;
        jumps.horizontalMirror=horizontal.mirrored;
        jumps.horizontalYaw=horizontal.yaw;
        jumps.breakfall=landing.started;
        jumps.roll=landing.roll;
        jumps.slide=slide.doing;
        jumps.slideYaw=p.getRotation().y;
        if(vault.started && !vault.yielded)jumps.vault=vault.type;
        if(dodgeState.started){
            jumps.dodge=dodgeState.animation;
            jumps.dodgeYaw=dodgeState.startedYaw;
        }
        jumps.charging=charge.doing;
        jumps.chargeJump=charge.finished && charge.jumpTriggered;
        jumps.oldCharge=charge.progress(0);
        jumps.charge=charge.progress(1);
        sounds.dodge=dodgeState.started;
        sounds.vault=vault.started && !vault.yielded;
        sounds.longJump=leap.started;
        sounds.wallJump=wall.jumped;
        sounds.wallRun=wall.ran;
        sounds.chargeJump=charge.started;
        // A ledge start is a new grip, a climb or a castaway. Java has no
        // sound for the castaway.
        sounds.hangOn=ledgeState.started && ledgeState.exit.type==LedgeExit::Type::None;
        sounds.climbUp=ledgeState.climbing() && ledgeState.started;
        sounds.hangDown=barState.started;
        sounds.breakfall=landing.started;
        sounds.perfect=landing.perfect;
        sounds.fallDistance=landing.distance;
        if(rope.velocity && !cablePoint && !host.ledgePoint && (rope.attached || (!impulse.active && !landing.active && !slide.doing && !dodgeState.doing))){
            auto const& d=*rope.velocity;
            impulse={true,true,float(d[0]),float(d[1]),float(d[2])};
            host.hookMotion=true;
            host.alongWall=false;
            host.chargeDelta=0;
        }
        // Java replaces the complete movement step for these actions, so walking
        // acceleration from a held direction must not be added on top.
        bool const gripOwns=host.ledgePoint.has_value();
        bool const pathOwns=impulse.active && !grip.launch && ((vault.doing && !vault.yielded) || descent.doing);
        bool const groundStep=!impulse.active && !gripOwns &&
                              (landing.active || slide.doing || (dodgeState.doing && p.isOnGround()));
        // Grips place both actors directly. A vault or descent also has a
        // vertical component. Never queue a second horizontal-only copy.
        bool const wholeStep=!host.hookMotion && (gripOwns || pathOwns || groundStep);
        // Queue the takeoff at the position where the client chose it. An
        // integrated host may already be about to travel from this point.
        // Every ledge release, backward or straight up, also launches just once.
        bool const launch=impulse.active &&
                          TravelStep::launches(leap.started,grip.launch,host.hookMotion,gripOwns);
        if(impulse.active)impulse.apply(p);
        bool const vaultStep=pathOwns && vault.doing && !vault.yielded && !gripOwns && !host.hookMotion;
        // A cable has a moving target. Deliver all three axes to travel when
        // the integrated host is at the same starting point as prediction.
        bool const pathStep=vaultStep || host.zipline;
        crawl::ownStep(p,false,wholeStep || launch,launch,groundStep || launch || pathStep,pathStep);
        host.vaultTarget={};
        if(vaultStep){
            host.vaultTarget.path=true;
            host.vaultTarget.y=feet.y;
            host.vaultTarget.dy=impulse.y;
        }
        host.launchStep=launch;
        host.wholeStep=wholeStep || launch;
        host.nextSlide=groundStep && slide.doing && !landing.active ? slide.nextStep() : std::nullopt;
        grounded=input.enabled && input.onGround && !takeoff && !impulse.active;
        if(!gripOwns && (impulse.active || landing.active || slide.doing || dodgeState.doing)){
            auto const& d=p.getPosDelta();
            host.movement={impulse.active,impulse.horizontal || landing.active || slide.doing || dodgeState.doing,d.x,d.y,d.z};
        }
        // A landing roll keeps its speed when it runs into water.
        host.rollMotion=groundStep && landing.active;
        host.glide.blocked=input.enabled && (holdingLedge || rope.active || horizontal.doing);
        host.bonus=motion.speedBonus();
        state=motion;
        if(remote){
            relay::Action a;
            a.bonus=host.bonus;
            auto set=[&](relay::Flag f,bool on){if(on)a.flags|=f;};
            set(relay::Control,host.control);
            set(relay::Moving,host.movement.active || host.movement.horizontal || host.ledgePoint ||
                wholeStep || launch || rope.active || rope.velocity || dive.sky);
            set(relay::Dodging,dodgeState.protects(false));
            set(relay::CrawlPose,crawl::held());
            set(relay::ClearFall,host.clearFall || host.ledgePoint.has_value());
            set(relay::CanBreakfall,fall::permitted());
            set(input.forward?relay::RollHeld:relay::TapHeld,downDodge);
            set(relay::Zipline,host.zipline);
            set(relay::Powered,host.powered);
            set(relay::Descending,descent.doing);
            set(relay::Sky,dive.sky);
            set(relay::CloseGlider,host.glide.blocked);
            set(relay::Swimming,motion.swimming);
            set(relay::Rope,rope.active);
            a.descentStart=float(descent.beginningY);
            relay::send(p,a);
        }
    }
    // Epic ParCool maps only flips. Stride leaves the combat gait alone.
    if(jumps.trick==TrickJump::Type::Forward || jumps.trick==TrickJump::Type::Back)
        interop::combatFlip(id,int(p.getDimensionId()),combat,jumps.trick==TrickJump::Type::Back);
    if(cfg.actionSounds && sounds.wallRun){
        // Java skips the sound when the block one step ahead is air.
        auto const at=p.getFeetPos();
        double const yaw=double(p.getRotation().y)*(std::numbers::pi/180.);
        BlockPos const ahead{int(std::floor(at.x-std::sin(yaw))),int(std::floor(at.y+.1)),
                             int(std::floor(at.z+std::cos(yaw)))};
        auto& world=p.getDimensionBlockSource();
        sounds.wallRun=world.hasChunksAt(ahead,0,false) && !world.getBlock(ahead).isAir();
    }
    if(auto const cues=audio::starts(sounds,cfg.actionSounds);cues.count){
        try{
            auto player=p.getLevel().getSoundPlayer();
            for(auto const& cue:cues)player->play(cue.event,p.getPosition(),cue.volume,cue.pitch,std::nullopt);
        }catch(...){}
    }
    if(cableDust){
        auto asVec=[](zipline::Point const& a){return ::Vec3{float(a[0]),float(a[1]),float(a[2])};};
        p.getLevel().addParticle(::ParticleType::RedDust,asVec(cableDust->position),
                                 asVec(cableDust->velocity),0,nullptr,false);
    }
    if(localWorld && (clientSpeed || state.speedBonus()>0 || state.boots))
        clientSpeed=speed(p,state.speedBonus(),state.boots);
    if(playable)interop::publish(id,state.running,state.swimming,float(state.stamina),float(state.staminaLimit),state.exhausted);
    else interop::reset();
    render::tick(p,state.running,state.swimming,playable,jumps);
    hud::tick(c,allowed,state.stamina,state.staminaLimit,state.exhausted,input.infinite,playable,status);
}
LL_TYPE_INSTANCE_HOOK(PlayerTick,ll::memory::HookPriority::Normal,LocalPlayer,&LocalPlayer::$normalTick,void){
    origin();
    local(*this);
    if(active)hook::replayTick(*this);
}
LL_TYPE_INSTANCE_HOOK(HostTick,ll::memory::HookPriority::Normal,ServerPlayer,&ServerPlayer::$normalTick,void){
    origin();
    if(!hasRuntimeID())return;
    Id id(getRuntimeID().rawID);
    float desired{};
    bool boots{};
    float frictionDamage{};
    {
        std::lock_guard lock(simulation);
        if(!mIsHostingPlayer)return;
        cover::settle(*this);
        if(!id || host.player!=id || host.dimension!=int(getDimensionId()))return;
        host.ready=active && isAlive();
        if(host.ready && !isSpectator() && settings::current().enabled) {
            auto const& footwear=getArmor(SharedTypes::Legacy::ArmorSlot::Feet);
            boots=!footwear.isNull() && footwear.getTypeName()=="parcool:traceur_boots";
        }
        bool control=host.control && host.ready && !isSpectator() && !getVehicle();
        if(control)desired=host.bonus;
        if(control && host.glide.host(isGliding()))stopGliding();
        if(active)zipline::hostTick(*this,control);
        crawl::host(*this,control);
        fall::host(*this,control);
        dodge::host(*this,control);
        cover::host(*this);
        // Two host ticks can run before the next local sample. Holding a
        // static grip is correct, but replaying a cable point zeroes speed
        // and pulls the rider back on the next prediction correction.
        bool const travelled=crawl::finishHostStep();
        bool const moveGrip=TravelStep::applyGrip(host.zipline,host.wholeStep,travelled);
        if(control && host.ledgePoint && moveGrip && !ledge::move(*this,*host.ledgePoint,host.zipline) && host.zipline){
            rider.stop(true);
            host.ledgePoint.reset();
            host.zipline=host.powered=false;
        }
        auto protectedHands=[&]{return isGlove(getArmor(SharedTypes::Legacy::ArmorSlot::Torso)) ||
                    isGlove(getSelectedItem()) || isGlove(getOffhandSlot());};
        if(control && host.zipline && poweredFrictionTick(host.damageWithoutGlove,host.powered,mTickCount) &&
           !protectedHands())frictionDamage=.3f;
        if(control && descent.doing && !isOnGround() && !isFlying() && !isGliding() && !isInWater()){
            Wall::Frame localWall{};
            try{localWall=Wall::sample(*this,false,false);}catch(...){}
            if(localWall.loaded && localWall.direction){
                if(host.slideStart){
                    auto const& body=getAABB();
                    host.sliding.start(descent.beginningY,body.max.y-body.min.y);
                    host.slideStart=false;
                }
                bool const equipped=protectedHands();
                float distance=getFallDistance();
                frictionDamage=host.sliding.tick(distance,localWall.friction,equipped,host.damageWithoutGlove,
                    SlideDown::deceleration+(equipped?.1:0.));
                setFallDistance(distance);
            }
        }else if(!control || !descent.doing)host.sliding.reset();
        // Local prediction carries position but not the velocity the host
        // will use on its next tick. Match only axes owned by the action.
        auto step=host.movement;
        auto const vaultTarget=std::exchange(host.vaultTarget,TravelStep{});
        host.movement={};
        bool wholeStep=std::exchange(host.wholeStep,false);
        // A host already at the start of the requested step can apply it
        // inside travel. Replaying it here would extend the action by one.
        if(travelled && wholeStep) {
            step={};
            wholeStep=false;
            host.nextSlide.reset();
        }
        // The host can take a second travel step just before the client
        // publishes its next sample. Bridge that one step only, using the
        // latched slide curve. Never extend the last tick or repeat a jump.
        if(!wholeStep && host.nextSlide) {
            auto const v=*host.nextSlide;
            host.nextSlide.reset();
            if(control && slide.doing && !step.active && !step.horizontal && isOnGround() &&
               !isInWater() && !isFlying() && !isGliding() && !isSleeping() &&
               mBuiltInMobComponents->mMobHurtTimeComponent->mValue==0) {
                step={false,true,float(v.x),0.f,float(v.z)};
                wholeStep=true;
            }
        }
        bool const jumping=std::exchange(host.launchStep,false);
        crawl::ownStep(*this,true,control && wholeStep,wholeStep && jumping && step.active);
        bool const wallStep=host.alongWall;
        host.alongWall=false;
        if(control && host.clearFall)setFallDistance(0.f);
        host.clearFall=false;
        bool const hookStep=host.hookMotion;
        host.hookMotion=false;
        bool const rollStep=std::exchange(host.rollMotion,false);
        if(control && (step.horizontal || step.active) && !isFlying() && (hookStep || !isGliding()) && (hookStep || rollStep || !isInWater())){
            auto& delta=*mBuiltInComponents->mStateVectorComponent->mPosDelta;
            if(wallStep){
                // Integrated simulation may already be one tick ahead.
                // Apply wall adhesion to this actor's post-gravity velocity.
                auto const& effect=horizontal.effect;
                delta.x+=float(effect.pullX);
                delta.z+=float(effect.pullZ);
                delta.y=float(effect.vertical(delta.y));
            }else if(step.horizontal){delta.x=step.x;delta.z=step.z;}
            if(step.active && !wallStep){
                // A native jump has already advanced through one gravity
                // update here. Transfer only the remaining boost once.
                if(host.chargeDelta>0 && getFeetPos().y>host.launchY+.01f){
                    float expected=(step.y-host.chargeDelta-.08f)*.98f;
                    if(std::abs(delta.y-expected)<.002f)delta.y+=host.chargeDelta*.98f;
                }else delta.y=vaultTarget.path ? vaultTarget.pathRise(getFeetPos().y) : step.y;
            }
        }
        host.chargeDelta=0;
    }
    // Hurt can raise synchronous callbacks. Keep them outside the movement lock.
    if(frictionDamage>0 && !isCreative() && !isSpectator() && isAlive()){
        ::ActorDamageSource source{SharedTypes::Legacy::ActorDamageCause::Contact,{}};
        ::HurtParameters hit{};
        hit.mKnockback=false;
        hit.mIgnition=false;
        hit.mExtraKnockbackPower=0.f;
        auto& level=getLevel();
        auto const actorId=getRuntimeID();
        auto resolve=[&]{return level.getRuntimeEntity(actorId,false);};
        if(resolve()!=this)return;
        parcool::applyFriction(static_cast<::Actor&>(*this),resolve,[&]{hurt(source,frictionDamage,hit);});
        if(resolve()!=this)return;
    }
    if(active)learning::tick(*this);
    if(hostSpeed || desired>0 || boots)hostSpeed=speed(*this,desired,boots);
}
} // namespace

class Mod {
    bool tick{},server{},configured{},show{},poses{},falls{},dodges{},crawls{},coverPush{},ropeRenderer{};
    bool coverScan{},coverCandidate{},coverView{};
    ll::event::ListenerPtr keys,exitLevel,clicks,damage;
public:
    static Mod& instance(){static Mod mod;return mod;}
    bool load(){return true;}
    bool enable(){
        auto& mod=*ll::mod::NativeMod::current();
        try{
            auto dir=mod.getConfigDir();
            configured=true;
            if(!settings::start(dir) || !learning::start(dir))throw std::runtime_error("Cannot read ParCool settings");
            using learning::Skill;
            if(!learning::registerSkill(Skill::TrickJump) || !learning::registerSkill(Skill::LongJump)
               || !learning::registerSkill(Skill::Slide) || !learning::registerSkill(Skill::Dodge)
               || !learning::registerSkill(Skill::Vault) || !learning::registerSkill(Skill::Breakfall)
               || !learning::registerSkill(Skill::WallJump) || !learning::registerSkill(Skill::WallRun)
               || !learning::registerSkill(Skill::HorizontalWallRun) || !learning::registerSkill(Skill::Dive)
               || !learning::registerSkill(Skill::Skydive) || !learning::registerSkill(Skill::HideInBlock)
               || !learning::registerSkill(Skill::HangOn) || !learning::registerSkill(Skill::ClimbUp)
               || !learning::registerSkill(Skill::Castaway) || !learning::registerSkill(Skill::HangDown)
               || !learning::registerSkill(Skill::PoleClimb) || !learning::registerSkill(Skill::SlideDown))
                throw std::runtime_error("Cannot register movement skills");
            if(!(dodges=dodge::start()) || !(crawls=crawl::start()))throw std::runtime_error("Cannot attach movement hooks");
            if(!(coverPush=cover::start()))throw std::runtime_error("Cannot attach cover movement hook");
            if(!(coverView=cover::startView()))throw std::runtime_error("Cannot attach cover camera hook");
            if(!(coverScan=cover::startScan()) || !(coverCandidate=cover::startCandidate()))
                throw std::runtime_error("Cannot attach cover targeting hooks");
            if(!(poses=render::start()) || !(falls=fall::start()))throw std::runtime_error("Cannot attach action hooks");
            if(!zipline::start())throw std::runtime_error("Cannot attach zipline interaction");
            if(!(ropeRenderer=hook::startRenderer()))throw std::runtime_error("Cannot attach grappling hook renderer");
            if(!(show=hud::start()) || !(server=HostTick::hook()>=0) || !(tick=PlayerTick::hook()>=0))
                throw std::runtime_error("Cannot attach movement hooks");
            auto& bus=ll::event::EventBus::getInstance();
            keys=bus.emplaceListener<ll::event::KeyInputEvent>(keyboard,ll::event::EventPriority::Low);
            clicks=bus.emplaceListener<ll::event::MouseInputEvent>([](ll::event::MouseInputEvent& e){
                auto button=e.actionButtonId();
                if(active && button>=1 && button<=5 && button!=4){
                    if(e.buttonData() && interop::replaying())return;
                    int code=int(button)-100;
                    if(!e.buttonData())hook::key(code,false);
                    else if(accept && !e.isCancelled() && !hud::visible()){
                        auto c=ll::service::getClientInstance();
                        if(c && c->getMouseGrabbed() && c->isInGameInputEnabled() && hook::key(code,true)){
                            e.cancel();
                            return;
                        }
                    }
                }
                if((!cover::active() && !holdingLedge) || !e.buttonData() ||
                   (e.actionButtonId()!=1 && e.actionButtonId()!=2))return;
                auto c=ll::service::getClientInstance();
                if(c && c->getMouseGrabbed() && c->isInGameInputEnabled())e.cancel();
            });
            damage=bus.emplaceListener<ll::event::ActorHurtEvent>(cover::hurt);
            exitLevel=bus.emplaceListener<ll::event::ClientExitLevelEvent>([](auto&){clear();});
            if(!keys || !exitLevel || !clicks || !damage)throw std::runtime_error("Cannot register input");
            active=true;
            mod.getLogger().info("fABsParcool " PARCOOL_BUILD " | Local movement enabled");
            return true;
        }catch(std::exception const& e){
            mod.getLogger().error("ParCool startup failed. {}",e.what());
        }
        disable();
        return false;
    }
    bool disable(){
        active=false;
        bool pending;
        {std::lock_guard lock(simulation);pending=crawl::pending() || cover::pending();}
        if(clientSpeed || hostSpeed || hud::visible() || pending){hud::reset();return false;}
        auto& bus=ll::event::EventBus::getInstance();
        if(keys && bus.removeListener(keys))keys.reset();
        if(clicks && bus.removeListener(clicks))clicks.reset();
        if(damage && bus.removeListener(damage))damage.reset();
        if(exitLevel && bus.removeListener(exitLevel))exitLevel.reset();
        if(tick && PlayerTick::unhook())tick=false;
        if(server && HostTick::unhook())server=false;
        if(!zipline::stop())return false;
        clear();
        if(!hook::stopAudio())return false;
        if(ropeRenderer && hook::stopRenderer())ropeRenderer=false;
        if(falls && fall::stop())falls=false;
        if(dodges && dodge::stop())dodges=false;
        if(coverScan && cover::stopScan())coverScan=false;
        if(coverCandidate && cover::stopCandidate())coverCandidate=false;
        if(coverPush && cover::stop())coverPush=false;
        if(coverView && cover::stopView())coverView=false;
        if(crawls && crawl::stop())crawls=false;
        if(poses && render::stop())poses=false;
        if(show && hud::stop())show=false;
        if(configured && settings::stop())configured=false;
        return !keys && !clicks && !damage && !exitLevel && !tick && !server && !show && !configured && !poses && !falls && !dodges && !crawls && !coverPush && !coverScan && !coverCandidate && !coverView && !ropeRenderer;
    }
};
} // namespace parcool
LL_REGISTER_MOD(parcool::Mod,parcool::Mod::instance());
