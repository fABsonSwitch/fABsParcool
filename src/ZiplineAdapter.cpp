#include "ZiplineAdapter.h"
#include "Interop.h"
#include "Relay.h"
#include "ll/api/service/Bedrock.h"
#include "mc/server/ServerInstance.h"
#include "ZiplineHost.h"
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
std::atomic<std::shared_ptr<Display const>> visible;
std::atomic_bool accepting{};
std::mutex input;
std::optional<Click> pending;
bool installed{};
HostWorld world;
unsigned published{};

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
        int(p.getDimensionId()),world.graph}));
}
} // namespace

std::shared_ptr<Display const> snapshot() {return visible.load();}
void reset() {
    std::lock_guard lock(input);
    accepting.store(false);
    pending.reset();
    visible.store(nullptr);
    hook::updateZiplines(nullptr,{});
    world={};
    published=0;
}
bool start() { return installed=UseHook::hook()>=0; }
bool stop() {
    if(installed && UseHook::unhook())installed=false;
    return !installed;
}
void hostTick(ServerPlayer& p,bool enabled) {
    accepting.store(enabled && !world.locked);
    std::optional<Click> use;
    {std::lock_guard lock(input);use=std::exchange(pending,std::nullopt);}
    world.tick(p,enabled?use:std::nullopt);
    if(world.locked)visible.store(nullptr);
    else if(!world.storageKey.empty() && (!visible.load() || published!=world.revision)){published=world.revision;publish(p);}
}
void remote(std::uint64_t actor,int dimension,Connections graph) {
    visible.store(std::make_shared<Display>(Display{actor,dimension,std::move(graph)}));
}
void remoteSound(bool placed) { world.sound=placed?"parcool.zipline.set":"parcool.zipline.remove"; }
void clientTick(LocalPlayer& p,bool remoteUse) {
    if(!ll::service::getServerInstance()) {
        accepting.store(remoteUse);
        std::optional<Click> use;
        {std::lock_guard lock(input);use=std::exchange(pending,std::nullopt);}
        if(use && remoteUse)relay::use({use->slot,use->cell,use->shear,use->secondary});
        // The server sends the cables of a new dimension after the change.
        if(auto now=visible.load();now && now->dimension!=int(p.getDimensionId()))visible.store(nullptr);
    }
    hook::updateZiplines(&p,visible.load());
    if(!world.sound)return;
    auto cue=std::exchange(world.sound,nullptr);
    p.getLevel().getSoundPlayer()->play(cue,p.getPosition(),1.f,1.f,std::nullopt);
}
}
