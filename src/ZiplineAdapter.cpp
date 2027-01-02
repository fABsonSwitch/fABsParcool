#include "ZiplineAdapter.h"
#include "Interop.h"
#include "ZiplineStorage.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/NativeMod.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/server/ServerPlayer.h"
#include "mc/legacy/ActorRuntimeID.h"
#include "mc/deps/audio/SoundPlayerInterface.h"
#include "mc/deps/audio/ServerSoundHandle.h"
#include "mc/deps/audio/PlayingSoundAttributes.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/world/gamemode/GameMode.h"
#include "mc/world/gamemode/InteractionResult.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/Spawner.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/storage/LevelStorage.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/redstone/circuit/components/BaseCircuitComponent.h"
#include "mc/world/redstone/circuit/CircuitSystem.h"
#include "mc/world/phys/AABB.h"
#include <atomic>
#include <mutex>

namespace parcool::hook {
void updateZiplines(LocalPlayer*,std::shared_ptr<zipline::Display const> const&);
}
namespace parcool::zipline {
namespace {
constexpr auto ropeId="parcool:zipline_rope";
constexpr auto key="parcool:rope";
constexpr auto category=DBHelpers::Category::WorldFeature;
std::atomic<std::shared_ptr<Display const>> visible;
std::atomic_bool accepting{};
struct Click {
    std::uint64_t actor;
    int dimension,slot;
    Cell cell;
    bool shear,secondary;
};
std::mutex input;
std::optional<Click> pending;
bool installed{};
std::string storageKey;
Connections graph;
std::size_t cursor{};
bool locked{};
char const* sound{};

BlockPos position(Cell c) {return {c[0],c[1],c[2]};}
bool loaded(BlockSource& region,Cell c) {
    return validCell(c) && c[1]>=region.getMinHeight() && c[1]<region.getMaxHeight()
        && region.hasChunksAt(position(c),0,false);
}
HookProbe readHook(BlockSource& region,Cell c) {
    auto const& block=region.getBlock(position(c));
    auto const name=block.getTypeName();
    if(name!="parcool:wooden_zipline_hook" && name!="parcool:iron_zipline_hook")
        return probeHook(c,name,{});
    auto const& tag=block.mSerializationId.get();
    if(!tag.contains("states",Tag::Type::Compound))return probeHook(c,name,{});
    auto const& states=tag.at("states").get<CompoundTag>();
    if(!states.contains("minecraft:block_face",Tag::Type::String))return probeHook(c,name,{});
    return probeHook(c,name,states.at("minecraft:block_face").get_ref<std::string const&>());
}
std::optional<bool> powered(ServerPlayer& p,Cell c,Cell face) {
    // Only the supporting block supplies a signal to the Java hook.
    for(int i=0;i<3;++i)c[i]-=face[i];
    auto& region=p.getDimensionBlockSource();
    if(!loaded(region,c))return {};
    auto pos=position(c);
    if(region.getBlock(pos).getTypeName()=="minecraft:redstone_block")return true;
    auto const& circuit=p.getDimension().mCircuitSystem.get();
    if(!circuit || circuit->mLockGraph)return {};
    auto const& nodes=circuit->mSceneGraph->mAllComponents;
    auto it=nodes.find(pos);
    return it!=nodes.end() && it->second && it->second->getStrength()>0;
}
// Empty for an undyed rope, so the default never hides an older colour.
std::optional<std::uint32_t> dye(ItemStack const& stack) {
    auto const* item=stack.mItem.get();
    if(!item || !item->hasCustomColor(stack))return {};
    auto color=stack.getColor();
    return color.toARGB()&0xffffff;
}
Rope readRope(ItemStack const& stack) {
    Rope rope;
    auto const dyed=dye(stack);
    rope.color=ropeColor(dyed,undyedRope);
    if(!stack.mUserData || !stack.mUserData->contains(key,Tag::Type::Compound))return rope;
    auto const& data=stack.mUserData->at(key).get<CompoundTag>();
    auto value=[&](char const* k,int fallback) {
        return data.contains(k,Tag::Type::Int)?data.at(k).get<int>():fallback;
    };
    rope.tension=Tension(std::clamp(value("type",1),0,3));
    rope.color=ropeColor(dyed,value("color",undyedRope));
    Cell p{value("x",INT_MAX),value("y",INT_MAX),value("z",INT_MAX)};
    if(validCell(p))rope.anchor=p;
    return rope;
}
void writeRope(ItemStack& stack,Rope const& rope) {
    auto const* item=stack.mItem.get();
    if(item && rope.color!=undyedRope && dye(stack)!=rope.color)item->setColor(stack,mce::Color(uint(rope.color)));
    // Keep our tag only if the item can't hold the dye. A second copy would
    // bring the colour back after washing the rope.
    bool const stored=rope.color!=undyedRope && dye(stack)!=rope.color;
    if(rope.anchor || rope.tension!=Tension::Standard || stored) {
        CompoundTag data;
        data.putInt("type",int(rope.tension));
        if(stored)data.putInt("color",int(rope.color));
        if(rope.anchor) {
            auto [x,y,z]=*rope.anchor;
            data.putInt("x",x);
            data.putInt("y",y);
            data.putInt("z",z);
        }
        if(!stack.mUserData)stack.setUserData(std::make_unique<CompoundTag>());
        stack.mUserData->putCompound(key,std::move(data));
    } else if(stack.mUserData) {
        stack.mUserData->remove(key);
        if(stack.mUserData->empty())stack.mUserData.reset();
    }
}

bool select(Player& p,ItemStack const& item,BlockPos const& pos) {
    if(!accepting.load() || !p.getLevel().isClientSide() || !p.isLocalPlayer() || !p.hasRuntimeID() || item.isNull())return false;
    auto name=item.getTypeName();
    bool shear=name=="minecraft:shears";
    if((!shear && name!=ropeId) || interop::replaying())return false;
    auto current=visible.load();
    if(!current || current->actor!=std::uint64_t(p.getRuntimeID().rawID) ||
        current->dimension!=int(p.getDimensionId()))return false;
    Cell c{pos.x,pos.y,pos.z};
    auto& region=p.getDimensionBlockSource();
    if(!loaded(region,c))return false;
    bool secondary=p.isSneaking();
    auto probe=readHook(region,c);
    if(!probe.hook && (!probe.missing || shear || !secondary))return false;
    std::lock_guard lock(input);
    pending=Click{current->actor,current->dimension,p.getSelectedItemSlot(),c,shear,secondary};
    return true;
}
LL_TYPE_INSTANCE_HOOK(UseHook,ll::memory::HookPriority::Normal,GameMode,&GameMode::$useItemOn,
    ::InteractionResult,ItemStack& item,BlockPos const& pos,uchar face,
    Vec3 const& hit,HandSlot hand,Block const* block,bool first) {
    if(first && hand==HandSlot::Mainhand && select(mPlayer,item,pos))return {true,true};
    return origin(item,pos,face,hit,hand,block,first);
}

void publish(ServerPlayer& p) {
    visible.store(std::make_shared<Display>(Display{std::uint64_t(p.getRuntimeID().rawID),
        int(p.getDimensionId()),graph}));
}
void save(ServerPlayer& p) {
    p.getLevel().getLevelStorage().saveData(storageKey,serialize(graph),category);
    publish(p);
}
void detach(ServerPlayer& p,Cell c) {
    auto drops=graph.detach(c);
    if(drops.empty())return;
    save(p);
    for(auto const& rope:drops) {
        ItemStack item;
        item.reinit(ropeId,1,0);
        if(item.isNull())continue;
        writeRope(item,rope);
        p.getLevel().getSpawner().spawnItem(p.getDimensionBlockSource(),item,nullptr,
            Vec3{c[0]+.5f,c[1]+.5f,c[2]+.5f},10);
    }
    sound="parcool.zipline.remove";
}
void interact(ServerPlayer& p,Click use) {
    if(use.actor!=std::uint64_t(p.getRuntimeID().rawID) || use.dimension!=int(p.getDimensionId()) ||
       use.slot!=p.getSelectedItemSlot())return;
    auto& region=p.getDimensionBlockSource();
    if(!loaded(region,use.cell))return;
    auto eye=p.getEyePos();
    auto d=sub(Hook{use.cell}.point(),{eye.x,eye.y,eye.z});
    if(dot(d,d)>49.)return;
    ItemStack item(p.getSelectedItem());
    if(item.isNull() || item.getTypeName()!=(use.shear?"minecraft:shears":ropeId))return;
    auto probe=readHook(region,use.cell);
    if(!probe.hook && !probe.missing)return;
    auto target=probe.hook;
    if(use.shear) {
        if(!target)return;
        auto before=graph.lines.size();
        detach(p,use.cell);
        if(before==graph.lines.size() || p.isCreative())return;
        item.hurtAndBreak(1,&p);
    } else {
        auto rope=readRope(item);
        if(target && rope.anchor && !loaded(region,*rope.anchor)) {
            p.sendMessage("Move closer to the first hook or sneak and use the rope on another block to reset it.");
            return;
        }
        if(target && rope.anchor && graph.lines.size()>=maxConnections) {
            p.sendMessage("This dimension has reached its zipline limit.");
            return;
        }
        std::vector<::AABB> parts;
        auto obstacle=[&](Point center,double r) {
            if(!loaded(region,{int(std::floor(center[0])),int(std::floor(center[1])),int(std::floor(center[2]))}))return true;
            auto at=[&](double k){return Vec3{float(center[0]+k),float(center[1]+k),float(center[2]+k)};};
            ::AABB box{at(-r),at(r)};
            parts.clear();
            region.fetchAABBs(parts,box,true);
            for(auto const& b:parts)if(b.max.x>box.min.x && b.max.y>box.min.y && b.max.z>box.min.z &&
                b.min.x<box.max.x && b.min.y<box.max.y && b.min.z<box.max.z)return true;
            return false;
        };
        HookProbe first;
        if(target && rope.anchor) {
            first=readHook(region,*rope.anchor);
            if(!first.hook && !first.missing)return;
        }
        auto result=graph.use(rope,target,use.secondary,[&](Cell){return first.hook;},obstacle);
        constexpr char const* names[]={"Straight","Normal","Loose","Very loose"};
        switch(result) {
        case Result::Pass:return;
        case Result::Selected:p.sendMessage("First zipline hook selected.");break;
        case Result::Reset:p.sendMessage("Zipline hook selection cleared.");break;
        case Result::TensionChanged:p.sendMessage(std::string("Rope tension: ")+names[int(rope.tension)]);break;
        case Result::TooFar:p.sendMessage("The hooks are too far apart.");return;
        case Result::TooSteep:p.sendMessage("The zipline is too steep.");return;
        case Result::Missing:p.sendMessage("The first hook is missing. Select another hook.");break;
        case Result::Obstructed:p.sendMessage("The zipline path is obstructed.");return;
        case Result::Duplicate:p.sendMessage("These hooks are already connected.");return;
        case Result::Connected:
            save(p);
            if(!p.isCreative())item.remove(1);
            sound="parcool.zipline.set";
            break;
        }
        if(!item.isNull())writeRope(item,rope);
    }
    p.setCarriedItem(item);
    p.sendInventory(true);
}
} // namespace

std::shared_ptr<Display const> snapshot() {return visible.load();}
void reset() {
    std::lock_guard lock(input);
    accepting.store(false);
    pending.reset();
    visible.store(nullptr);
    hook::updateZiplines(nullptr,{});
    graph={};
    storageKey.clear();
    cursor=0;
    locked=false;
    sound=nullptr;
}
bool start() { return installed=UseHook::hook()>=0; }
bool stop() {
    if(installed && UseHook::unhook())installed=false;
    return !installed;
}
void hostTick(ServerPlayer& p,bool enabled) {
    accepting.store(enabled && !locked);
    if(locked || !p.getLevel().hasLevelStorage())return;
    try {
        if(storageKey.empty()) {
            storageKey="fabsparcool:ziplines:"+std::to_string(int(p.getDimensionId()));
            auto& db=p.getLevel().getLevelStorage();
            if(db.hasKey(storageKey,category)) {
                std::string raw;
                if(!db.loadData(storageKey,raw,category))throw std::runtime_error("Cannot read saved ziplines");
                auto parsed=deserialize(std::move(raw));
                if(!parsed)throw std::runtime_error("Unrecognised zipline data");
                graph=std::move(*parsed);
            }
            publish(p);
        }
        std::optional<Click> use;
        {std::lock_guard lock(input);use=std::exchange(pending,std::nullopt);}
        if(use && enabled)interact(p,*use);
        // Check a bounded set per tick. Never remove a hook in an unloaded chunk.
        auto& region=p.getDimensionBlockSource();
        auto budget=std::min<std::size_t>(graph.lines.size(),4);
        bool changed=false;
        for(std::size_t n=0;n<budget;++n) {
            auto& l=graph.lines[cursor++%graph.lines.size()];
            Supply supply;
            for(Cell c:{l.first,l.second}) {
                if(!loaded(region,c)){supply.sample({});continue;}
                auto probe=readHook(region,c);
                if(probe.detached(c==l.first?l.firstNormal:l.secondNormal)) {
                    detach(p,c);
                    return;
                }
                if(probe.face==Cell{}){supply.sample({});continue;}
                if(!supply.live)supply.sample(powered(p,c,probe.face));
            }
            auto signal=supply.resolve(l.powered);
            if(l.powered!=signal){l.powered=signal;changed=true;}
        }
        if(changed)publish(p);
    }catch(std::exception const& e) {
        locked=true;
        visible.store(nullptr);
        ll::mod::NativeMod::current()->getLogger().error("Zipline storage paused. {}",e.what());
    }
}
void clientTick(LocalPlayer& p) {
    hook::updateZiplines(&p,visible.load());
    if(!sound)return;
    auto cue=std::exchange(sound,nullptr);
    p.getLevel().getSoundPlayer()->play(cue,p.getPosition(),1.f,1.f,std::nullopt);
}
}
