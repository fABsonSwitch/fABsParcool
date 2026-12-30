#include "Hud.h"
#include "CrawlAdapter.h"
#include "ChargeJump.h"
#include "LongJump.h"
#include "FallAdapter.h"
#include "DodgeAdapter.h"
#include "Vault.h"
#include "Wall.h"
#include "HorizontalWall.h"
#include "Dive.h"
#include "HideAdapter.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/entity/ActorHurtEvent.h"
#include "Obstacle.h"
#include "PoseRender.h"
#include "Slide.h"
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
#include "mc/world/effect/MobEffectInstance.h"
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <random>

namespace parcool {
namespace {
using Id=std::uint64_t;
std::atomic_bool active{},accept{},full{},clientSpeed{},hostSpeed{};
std::atomic_int held{},menuHeld{},crawlHeld{},dodgeHeld{};
std::mutex simulation;
Motion motion;
SuperSprint sprint;
ChargeJump charge;
LongJump leap;
Slide slide;
TrickJump trick;
Vault vault;
Wall wall;
HorizontalWall horizontal;
Dive dive;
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
    float chargeDelta{},launchY{};
    bool clearFall{};
    bool alongWall{};
    bool control{};
    int dimension{};
} host;

void resetMotion(){
    motion.reset();
    sprint.reset();
    charge.reset();
    leap.reset();
    slide.reset();
    vault.reset();
    wall.reset();
    horizontal.reset();
    dive.reset();
    cover::reset();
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
    held=menuHeld=crawlHeld=dodgeHeld=0;
    {
        std::lock_guard lock(simulation);
        host={};
        resetMotion();
    }
    interop::reset();
    learning::reset();
    hud::reset();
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
        if(ownsKey(code,held,false))held=0;
        if(code==crawlHeld)crawlHeld=0;
        if(code==dodgeHeld)dodgeHeld=0;
        if(code==menuHeld)menuHeld=0;
        return;
    }
    if(e.isCancelled() || e.controller().mTextboxIsFocused)return;
    if(hud::key(code,true)){e.cancel();return;}
    if(!accept || hud::visible())return;
    auto client=ll::service::getClientInstance();
    if(!client || !client->getMouseGrabbed() || !client->isInGameInputEnabled())return;
    auto cfg=settings::current();
    if(!cfg.enabled)return;
    if(code && code==cfg.menuBinding(full)){
        if(!menuHeld.exchange(code))hud::open();
        e.cancel();
    }else if(ownsKey(code,cfg.fastMove,true))held=cfg.fastMove;
    else if(code && code==cfg.crawlBinding(full))crawlHeld=code;
    else if(code && code==cfg.dodgeBinding(full))dodgeHeld=code;
}

// Only the ephemeral modifier below belongs to this mod. The base attribute,
// potions and modifiers from equipment must survive every start and stop.
bool speed(Player& player,float bonus) {
    static auto const key=::mce::UUID::fromString("ab7cd50a-4289-4639-8352-7af12a7aa67c");
    auto ref=player.getMutableAttribute(::SharedAttributes::MOVEMENT_SPEED());
    auto* attribute=ref.mInstance->mPtr;
    if(!attribute)return false;
    auto const& modifiers=*attribute->mModifierList;
    auto it=std::find_if(modifiers.begin(),modifiers.end(),[](auto const& m){return *m.mId==key;});
    if(it!=modifiers.end()){
        if(it->mAmount==bonus && bonus>0)return true;
        attribute->removeModifier(key,*ref.mContext);
    }
    if(bonus<=0)return false;
    auto modifier=std::make_shared<::AttributeModifier>(key,
        bonus>0.03f?"parcool.modi.fast_swim":"parcool.modi.fast_run",bonus,
        ::AttributeModifierOperation::OperationAddition,::AttributeOperands::OperandCurrent,false);
    attribute->addModifier(modifier,*ref.mContext);
    return true;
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
            dodge::reset();
            fall::reset();
            host.control=false;
            crawl::setSkydive(false);
        }
        return;
    }
    IClientInstance& c=p.mClient;
    auto cfg=settings::current();
    Id id(p.getRuntimeID().rawID);
    bool localWorld=bool(ll::service::getServerInstance()) && !interop::replaying();
    bool playable=localWorld && cfg.enabled && p.isAlive() && !p.isSpectator();
    bool focused=playable && c.isInGameInputEnabled() && c.getMouseGrabbed() && !hud::visible();
    bool allowed=focused && !interop::blocked(id);
    bool battle=allowed && interop::epicCombat();
    accept=allowed;
    if(!allowed)held=crawlHeld=dodgeHeld=0;
    if(allowed){
        auto layout=c.getOptions().getCurrentKeyboardRemapping();
        full=layout && layout->mKeyboardType==::KeyboardType::FullKeyboard;
    }
    Input input;
    input.enabled=allowed && !p.getVehicle() && !p.isSleeping();
    input.fastMove=cfg.fastMove && held==cfg.fastMove;
    float forward{},left{};
    bool shift{},jump{},downCrawl=cfg.crawlBinding(full) && crawlHeld==cfg.crawlBinding(full);
    bool forwardDown{},backwardDown{},downDodge=cfg.dodgeBinding(full) && dodgeHeld==cfg.dodgeBinding(full);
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
    }
    input.sprinting=p.isSprinting();
    input.slowed=p.isSneaking();
    input.onGround=p.isOnGround();
    input.inFluid=p.isInWater();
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
    {
        std::lock_guard lock(simulation);
        auto owner=localWorld?id:0;
        if(owner!=host.player || dimension!=host.dimension) {
            host={};
            host.player=owner;
            host.dimension=dimension;
            resetMotion();
            learning::reset();
        }
        auto progress=learning::progress();
        using learning::Skill;
        auto has=[&](Skill s){return !cfg.skillTree || progress.learned(s);};
        input.allowRun=cfg.fastRun && has(Skill::Run);
        input.allowSwim=cfg.fastSwim && has(Skill::Swim);
        input.enabled=input.enabled && host.ready;
        bool const wasHiding=cover::active();
        bool const diveLanding=input.onGround && dive.doing;
        bool const hideEligible=input.enabled && cfg.hideInBlock && has(Skill::HideInBlock) &&
            !input.flying && !input.fallFlying && !input.inFluid && !input.swimming &&
            !motion.exhausted && !p.isCrawling() && !crawl::doing() &&
            !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava);
        cover::local(p,hideEligible,diveLanding,shift,downCrawl,jumps);
        bool const inCover=wasHiding || jumps.hiding;
        if(inCover){
            shift=jump=downCrawl=downDodge=false;
            input.fastMove=input.forward=input.sprinting=false;
            input.runBlocked=true;
            wantJump=0;
        }
        input.runBlocked=input.runBlocked || crawl::doing() || dodgeState.doing || dive.doing;
        host.control=input.enabled;
        auto v=p.getPosDelta();
        bool canCharge=cfg.chargeJump && has(Skill::ChargeJump);
        bool canLeap=cfg.longJump && has(Skill::LongJump);
        if(jump)wantJump=3;
        else if(wantJump>0)--wantJump;
        // Bedrock can set the launch velocity one tick before clearing onGround.
        bool takeoff=input.enabled && grounded && (!input.onGround || v.y>.3f) && v.y>0 && wantJump>0
                  && !input.flying && !input.fallFlying && !input.inFluid;
        Launch impulse;
        host.movement={};
        host.alongWall=false;
        host.chargeDelta=0;
        if(takeoff && canCharge && charge.doing){
            auto extra=charge.onJump();
            if(extra>0){
                impulse={true,false,0,v.y+float(extra),0};
                host.chargeDelta=float(extra);
                host.launchY=p.getFeetPos().y;
            }
        }
        motion.step(input);
        wall.local(p,input,motion,sprint,jump,takeoff,cfg.wallJump && has(Skill::WallJump),
                   cfg.wallRun && has(Skill::WallRun),crawl::doing() || vault.doing || horizontal.doing);
        if(wall.jumped || wall.ran){
            impulse={true,true,float(wall.x),float(wall.y),float(wall.z)};
            host.chargeDelta=0;
        }
        host.clearFall=wall.jumped;
        sprint.step(input,motion,cfg.enableActionsWithSprint,cfg.superSprint);
        auto attr=p.getAttribute(::SharedAttributes::MOVEMENT_SPEED());
        float velocity=attr.mPtr?float(attr.mPtr->mCurrentValue):0.f;
        static thread_local std::minstd_rand draws{static_cast<unsigned>(GetTickCount64())};
        auto variant=[](){return std::uniform_int_distribution<int>(0,7)(draws);};
        vault.local(p,input,motion,sprint,velocity,sprint.doing?variant():0,cfg.vault && has(Skill::Vault)
                    && !wall.jumped && !wall.ran);
        horizontal.step(input,motion,sprint,downDodge,wall.jumped,
                        cfg.horizontalWallRun && has(Skill::HorizontalWallRun) && !vault.doing && !wall.ran && !dive.doing,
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
            impulse={true,true,float(leap.x),float(leap.jumpY(normal)),float(leap.z)};
        }
        if(canLeap && leap.showStatus(sprint,motion))status=leap.progress(sprint);
        if(vault.doing)impulse={true,true,float(vault.x),float(vault.y),float(vault.z)};
        double const dy=dive.height.update(unsigned(p.mTickCount),p.getFeetPos().y);
        dive.step(input,motion,{dy,forward,left,jump,downCrawl,
                  takeoff,leap.started,!inCover && cfg.dive && has(Skill::Dive) && !impulse.active &&
                  (input.onGround || !p.isUnderLiquid(SharedTypes::v1_26_20::MaterialType::Lava)),
                  cfg.skydive && has(Skill::Skydive)},[&](bool air){return obstacle::diveClear(p,air);});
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
                               clearAhead?variant():0,canTrick);
        jumps.strideMirror=trick.strideMirror;
        crawl::local(p,input,motion,downCrawl,sprint.doing,!inCover && cfg.crawl && !dodgeState.doing && !horizontal.doing && !dive.doing && has(Skill::Crawl));
        slide.step(input,motion,crawl::doing(),crawl::requestSlide(),p.getRotation().y,
                   velocity,cfg.slide && has(Skill::Slide));
        dodgeState.step(input,motion,downDodge,forward,left,p.getRotation().y,velocity,
                        cfg.dodge && has(Skill::Dodge) && !crawl::doing() && !impulse.active,battle);
        dodge::local(p,dodgeState);
        auto landing=fall::local(id,input,motion,downDodge,cfg.breakfall && has(Skill::Breakfall),
                                p.getRotation().y,velocity);
        if(landing.active || slide.doing){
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
        jumps.horizontalWall=horizontal.doing;
        jumps.horizontalMirror=horizontal.mirrored;
        jumps.horizontalYaw=horizontal.yaw;
        jumps.breakfall=landing.started;
        jumps.roll=landing.roll;
        jumps.slide=slide.doing;
        jumps.slideYaw=p.getRotation().y;
        if(vault.started)jumps.vault=vault.type;
        if(dodgeState.started){
            jumps.dodge=dodgeState.animation;
            jumps.dodgeYaw=dodgeState.startedYaw;
        }
        jumps.charging=charge.doing;
        jumps.chargeJump=charge.finished && charge.jumpTriggered;
        jumps.oldCharge=charge.progress(0);
        jumps.charge=charge.progress(1);
        grounded=input.enabled && input.onGround && !takeoff && !impulse.active;
        if(impulse.active)impulse.apply(p);
        if(impulse.active || landing.active || slide.doing || dodgeState.doing){
            auto const& d=p.getPosDelta();
            host.movement={impulse.active,impulse.horizontal || landing.active || slide.doing || dodgeState.doing,d.x,d.y,d.z};
        }
        host.bonus=motion.speedBonus();
        state=motion;
    }
    if(localWorld && (clientSpeed || state.speedBonus()>0))clientSpeed=speed(p,state.speedBonus());
    if(playable)interop::publish(id,state.running,state.swimming,float(state.stamina),float(state.maxStamina),state.exhausted);
    else interop::reset();
    render::tick(p,state.running,state.swimming,playable,jumps);
    hud::tick(c,allowed,state.stamina,state.maxStamina,state.exhausted,input.infinite,playable,status);
}
LL_TYPE_INSTANCE_HOOK(PlayerTick,ll::memory::HookPriority::Normal,LocalPlayer,&LocalPlayer::$normalTick,void){
    origin();
    local(*this);
}
LL_TYPE_INSTANCE_HOOK(HostTick,ll::memory::HookPriority::Normal,ServerPlayer,&ServerPlayer::$normalTick,void){
    origin();
    if(!hasRuntimeID())return;
    Id id(getRuntimeID().rawID);
    float desired{};
    {
        std::lock_guard lock(simulation);
        if(!id || !mIsHostingPlayer || host.player!=id || host.dimension!=int(getDimensionId()))return;
        host.ready=active && isAlive();
        bool control=host.control && host.ready && !isSpectator() && !getVehicle();
        if(control)desired=host.bonus;
        crawl::host(*this,control);
        fall::host(*this,control);
        dodge::host(*this,control);
        cover::host(*this);
        // Local prediction carries position but not the velocity the host
        // will use on its next tick. Match only axes owned by the action.
        auto step=host.movement;
        host.movement={};
        bool const wallStep=host.alongWall;
        host.alongWall=false;
        if(control && host.clearFall)setFallDistance(0.f);
        host.clearFall=false;
        if(control && (step.horizontal || step.active) && !isFlying() && !isGliding() && !isInWater()){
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
                }else delta.y=step.y;
            }
        }
        host.chargeDelta=0;
    }
    if(active)learning::tick(*this);
    if(hostSpeed || desired>0)hostSpeed=speed(*this,desired);
}
} // namespace

class Mod {
    bool tick{},server{},configured{},show{},poses{},falls{},dodges{},crawls{};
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
               || !learning::registerSkill(Skill::Skydive) || !learning::registerSkill(Skill::HideInBlock))
                throw std::runtime_error("Cannot register movement skills");
            if(!(dodges=dodge::start()) || !(crawls=crawl::start()))throw std::runtime_error("Cannot attach movement hooks");
            if(!(poses=render::start()) || !(falls=fall::start()))throw std::runtime_error("Cannot attach action hooks");
            if(!(show=hud::start()) || !(server=HostTick::hook()>=0) || !(tick=PlayerTick::hook()>=0))
                throw std::runtime_error("Cannot attach movement hooks");
            auto& bus=ll::event::EventBus::getInstance();
            keys=bus.emplaceListener<ll::event::KeyInputEvent>(keyboard,ll::event::EventPriority::Low);
            clicks=bus.emplaceListener<ll::event::MouseInputEvent>([](ll::event::MouseInputEvent& e){
                if(!cover::active() || !e.buttonData() || (e.actionButtonId()!=1 && e.actionButtonId()!=2))return;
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
        clear();
        if(falls && fall::stop())falls=false;
        if(dodges && dodge::stop())dodges=false;
        if(crawls && crawl::stop())crawls=false;
        if(poses && render::stop())poses=false;
        if(show && hud::stop())show=false;
        if(configured && settings::stop())configured=false;
        return !keys && !clicks && !damage && !exitLevel && !tick && !server && !show && !configured && !poses && !falls && !dodges && !crawls;
    }
};
} // namespace parcool
LL_REGISTER_MOD(parcool::Mod,parcool::Mod::instance());
