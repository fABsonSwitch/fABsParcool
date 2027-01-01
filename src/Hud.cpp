#include "Hud.h"
#include "GrappleAdapter.h"
#include "HudLayout.h"
#include "Interop.h"
#include "Learning.h"
#include "SkillTree.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include "mc/deps/core/file/PathView.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/deps/core/string/HashedString.h"
#include "Settings.h"
#include "StaminaBar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/audio/SoundPlayerInterface.h"
#include "mc/deps/audio/ServerSoundHandle.h"
#include "mc/world/level/Level.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/screens/SceneFactory.h"
#include "mc/client/gui/screens/UIScene.h"
#include "mc/client/gui/screens/interfaces/ISceneStack.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/deps/input/RectangleArea.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>

namespace parcool::hud {
namespace {
using Clock = std::chrono::steady_clock;
using Color = std::uint32_t;
std::mutex guard;
StaminaBar meter;
Clock::time_point last;
bool display{};
std::atomic<AbstractScene*> dialog{};
std::atomic_bool ready{},requested{},popping{},foreground{};
std::atomic_bool unlockCue{};
ll::event::ListenerPtr before,after,mouse;
bool hookedBehind{},hookedExit{};

auto stack(IClientInstance& c) {
    return c.getSceneFactory().mUseClientInstanceStack ? c.getClientSceneStack() : c.getMainSceneStack();
}
struct Canvas {
    MinecraftUIRenderContext& ui;
    static mce::Color rgb(Color c) {
        return {float((c>>16)&255)/255.f,float((c>>8)&255)/255.f,float(c&255)/255.f,1.f};
    }
    void fill(Rect r, Color c) {
        ui.fillRectangle(RectangleArea{float(r.x),float(r.x+r.w),float(r.y),float(r.y+r.h)},rgb(c),float(c>>24)/255.f);
    }
    void label(Rect r, std::string s,Color c=0xffffffff) {
        constexpr auto center=::ui::TextAlignment::Center;
        float top=float(r.y+(r.h-8)/2);
        ui.drawDebugText(RectangleArea{float(r.x),float(r.x+r.w),top,top+12.f},
            std::move(s),rgb(c),1.f,center,TextMeasureData{1.f,0.f,false,false,false,center},CaretMeasureData{-1,false});
    }
    void drawBar(StaminaBar const& bar,Rect r,float t) {
        bar.draw(r.x,r.y,t,[this](int x,int y,int w,Color rgba){fill({x,y,w,1},rgba);});
    }
    void icon(Skill id,Rect dest,Rect clip,bool dim){
        int l=std::max(dest.x,clip.x), t=std::max(dest.y,clip.y);
        int r=std::min(dest.x+dest.w,clip.x+clip.w), b=std::min(dest.y+dest.h,clip.y+clip.h);
        if(l>=r || t>=b)return;
        auto key=learning::info(id)->key;
        auto path=std::string("textures/parcool/skills/")+key;
        auto tex=ui.getTexture(::ResourceLocation{::Core::PathView(path)},false);
        auto* data=tex.mClientTexture.get();
        if(!data || data->mIsMissingTexture==::IsMissingTexture::Yes){
            if(l==dest.x && t==dest.y && r-l==dest.w && b-t==dest.h)
                label(dest,std::to_string(int(id)+1));
            return;
        }
        ui.drawImage(*data->mClientTexture,{float(l),float(t)},{float(r-l),float(b-t)},
            {float(l-dest.x)/dest.w,float(t-dest.y)/dest.h},{float(r-l)/dest.w,float(b-t)/dest.h},false);
        static const ::HashedString material("ui_textured_and_glcolor");
        float f=dim?.54f:1.f;
        ui.flushImages(::mce::Color(f,f,f,1.f),1.f,material);
    }
};
struct Panel {
    Position pos;
    int width{},height{};
    float pixel{1},dx{},dy{};
    bool moving{},drag{},close{};
    TreeView tree;
    enum Action {none,minus,plus,fit,unlock,move,save,restore,cancel} pressed{};
    Rect bar() const {return {pos.left(width),pos.top(height),81,9};}
    Rect frame() const {
        int w=std::clamp(width-8,252,992), h=std::clamp(height-8,144,408);
        return {(width-w)/2,(height-h)/2,w,h};
    }
    Rect button(Action a) const {
        int cx=width/2;
        int edge=bar().y<height/2 ? height-26 : 6;
        auto f=frame();
        int x=f.x+f.w-112, y=f.y+f.h-23;
        switch (a) {
            case minus:return {f.x+6,y,19,18};
            case plus:return {f.x+28,y,19,18};
            case fit:return {f.x+50,y,34,18};
            case unlock:return {x,y-22,106,18};
            case move:return {x,y,64,18};
            case save:return {cx-103,edge,66,19};
            case restore:return {cx-33,edge,66,19};
            case cancel:return moving ? Rect{cx+37,edge,66,19} : Rect{x+67,y,39,18};
            default:return {};
        }
    }
    Action over(float x,float y) const {
        if(button(cancel).hit(x,y))return cancel;
        if(moving){
            if(button(save).hit(x,y))return save;
            if(button(restore).hit(x,y))return restore;
        }else{
            for(auto a:{move,minus,plus,fit,unlock})if(button(a).hit(x,y))return a;
        }
        return none;
    }
    void moveTo(float x,float y){
        if(drag)pos.place(x-dx,y-dy,width,height);
    }
    void apply(Action a){
        if(a==save)settings::moveHud(pos.x,pos.y);
        if(a==save||a==cancel)close=true;
        if(a==restore)pos={};
        if(a==move)moving=true;
        if(a==minus)tree.zoom(-8);
        if(a==plus)tree.zoom(8);
        if(a==fit)tree.fit();
        if(a==unlock){
            auto cfg=settings::current();
            auto id=tree.purchase(learning::progress(),cfg.enabled && cfg.skillTree);
            if(id!=Skill::None && learning::request(id))unlockCue=true;
        }
    }
    void click(float x,float y,bool down){
        if(close || !width)return;
        if(down){
            pressed=over(x,y);
            if(!moving && pressed==none)tree.down(x,y);
            if(moving && pressed==none){
                auto b=bar();
                dx=b.hit(x,y)?x-b.x:40.f;
                dy=b.hit(x,y)?y-b.y:4.f;
                drag=true;
                moveTo(x,y);
            }
        }else{
            moveTo(x,y);
            if(!moving && tree.held)tree.up(x,y);
            else if(pressed!=none && pressed==over(x,y))apply(pressed);
            pressed=none;
            drag=false;
        }
    }
    void draw(Canvas c,float x,float y){
        moveTo(x,y);
        auto hot=over(x,y);
        auto paint=[&](Action a,std::string s,bool enabled=true){
            auto r=button(a);
            c.fill(r,0xff12161a);
            c.fill({r.x+1,r.y+1,r.w-2,r.h-2},!enabled?0xff31373b:hot==a?0xff39852c:0xff535b64);
            c.fill({r.x+1,r.y+1,r.w-2,1},0x55ffffff);
            c.label(r,std::move(s),enabled?0xffffffff:0xffb8c3cb);
        };
        if(moving){
            auto b=bar();
            c.fill({0,0,width,height},0x38000000);
            c.fill({b.x-2,b.y-2,85,13},0xae151822);
            c.drawBar(StaminaBar{},b,1.f);
            auto line=button(save).y;
            int y0=line<height/2?line+22:line-16;
            c.fill({width/2-121,y0,242,13},0xc0151920);
            c.label({width/2-121,y0,242,13},"Drag stamina or use the arrow keys");
            paint(save,"Save");paint(restore,"Reset");paint(cancel,"Cancel");
            return;
        }
        auto f=frame();
        tree.resize({f.x+6,f.y+20,f.w-124,f.h-48});
        tree.pan(x,y);
        auto v=tree.view;
        int sx=f.x+f.w-112;
        c.fill({0,0,width,height},0x53000000);
        c.fill(f,0xff131419);
        c.fill({f.x+1,f.y+1,f.w-2,f.h-2},0xff34343e);
        c.fill({sx-2,f.y+3,110,f.h-52},0xff51525f);
        auto p=learning::progress();
        auto cfg=settings::current();
        bool learn=cfg.enabled && cfg.skillTree;
        c.label({v.x,f.y+2,v.w,16},"ParCool");
        c.label({sx,f.y+3,106,15},!learn?"Learning off":!p.ready?"Waiting for world":
            p.pending?"Learning...":"Levels   "+std::to_string(p.level),0xffc2ff95);
        auto line=[&](int x1,int y1,int x2,int y2,Color color){
            int l=std::max(v.x,std::min(x1,x2)), t=std::max(v.y,std::min(y1,y2));
            int r=std::min(v.x+v.w,std::max(x1,x2)+2), b=std::min(v.y+v.h,std::max(y1,y2)+2);
            if(r>l && b>t)c.fill({l,t,r-l,b-t},color);
        };
        for(auto id:graph.order){
            auto parent=learning::info(id)->parent;
            if(parent==Skill::None || !p.available(id))continue;
            auto a=tree.icon(parent), b=tree.icon(id);
            int l=a.x+a.w/2, r=b.x+b.w/2, mid=(a.y+a.h+b.y)/2;
            auto color=!learn || p.learned(parent)?0xffdbd8c7u:0xff101016u;
            line(l,a.y+a.h/2,l,mid,color);
            line(l,mid,r,mid,color);
            line(r,mid,r,b.y+b.h/2,color);
        }
        auto hover=tree.at(x,y);
        for(auto id:graph.order){
            if(!p.available(id))continue;
            auto r=tree.icon(id);
            bool unlocked=!learn || p.learned(id);
            auto bg=tree.selected==id?0xffffd645u:hover==id?0xffa6bacbu:unlocked?0xff5f9554u:0xff565765u;
            line(r.x,r.y,r.x+r.w-2,r.y+r.h-2,bg);
            c.icon(id,{r.x+1,r.y+1,r.w-2,r.h-2},v,learn && !unlocked && !p.canLearn(id));
        }
        int mid=f.y+18+(f.h-69)/2;
        if(auto data=learning::info(tree.selected)){
            int size=std::clamp(f.h-113,20,48);
            int top=mid-(size+36)/2;
            Rect tile{sx+53-size/2,top,size,size};
            c.icon(data->id,tile,tile,false);
            top+=size;
            c.label({sx,top,106,12},data->name);
            c.label({sx,top+12,106,12},!learn?"Available":p.learned(data->id)?"Learned":
                "Cost   "+std::to_string(data->cost)+(data->cost==1?" level":" levels"),0xffe2f5bf);
            auto parent=learning::info(data->parent);
            if(learn && p.ready && !p.learned(data->id)){
                if(parent && !p.learned(parent->id))c.label({sx,top+24,106,12},"First   "+std::string(parent->name),0xffffcc82);
                else if(p.level<data->cost)c.label({sx,top+24,106,12},"Need "+std::to_string(data->cost-p.level)+" more",0xffffcc82);
            }
        }else{
            c.label({sx,mid-14,106,14},"Select a skill");
            c.label({sx,mid,106,14},"Drag to explore",0xffd5d7e3);
        }
        paint(minus,"-",tree.side>16);paint(plus,"+",tree.side<64);paint(fit,"Fit");
        if(auto h=learning::info(hover);h && v.w>=182)
            c.label({v.x+81,button(fit).y,v.w-81,18},h->name);
        paint(unlock,"Unlock",tree.purchase(p,learn)!=Skill::None);
        paint(move,"Move HUD");paint(cancel,"Done");
    }
} panel;

LL_TYPE_INSTANCE_HOOK(Behind,ll::memory::HookPriority::Normal,UIScene,&UIScene::$renderGameBehind,bool) {
    return static_cast<AbstractScene*>(this)==dialog.load() || origin();
}
LL_TYPE_INSTANCE_HOOK(Exit,ll::memory::HookPriority::Normal,UIScene,&UIScene::$onScreenExit,
                      void,bool pop,bool transition,std::shared_ptr<AbstractScene> next) {
    auto scene=static_cast<AbstractScene*>(this);
    if(pop && dialog.compare_exchange_strong(scene,nullptr)) {
        foreground=false;
        popping=false;
    }
    origin(pop,transition,std::move(next));
}
void pointer(ll::event::MouseInputEvent& e) {
    if(!visible() || !foreground || e.isCancelled())return;
    auto button=e.actionButtonId();
    if((button!=1 && button!=4) || interop::replaying())return;
    e.cancel();
    std::lock_guard lock(guard);
    if(button==4){
        if(!panel.moving && !panel.tree.held && e.buttonData())
            panel.tree.zoom(static_cast<std::int8_t>(e.buttonData())>0?8:-8);
        return;
    }
    panel.click(e.x()*panel.pixel,e.y()*panel.pixel,e.buttonData()!=0);
}
void render(ll::event::BeforeUIRenderEvent& e){
    auto scene=dialog.load();
    if(!scene)return;
    auto& ui=e.uiRenderContext();
    UIScene const& current=ui.mCurrentScene;
    if(static_cast<AbstractScene const*>(&current)!=scene)return;
    foreground=scene==stack(ui.mClient)->getTopScene();
    if(!foreground)return;
    if(interop::replaying()){
        if(!popping.exchange(true))stack(ui.mClient)->schedulePopScreen(1);
        return;
    }
    e.cancel();
    bool close{};
    {
        std::lock_guard lock(guard);
        auto size=e.screenView().mSize.get();
        panel.width=int(size.x); panel.height=int(size.y);
        panel.pixel=ui.mClient.getGuiData()->mInvGuiScale;
        auto point=e.screenView().mPointerLocationPrevious.get();
        float alpha=ui.getTextAlpha();
        ui.setTextAlpha(1.f);
        panel.draw({ui},point.x,point.y);
        ui.flushText(0.f,std::nullopt);
        ui.setTextAlpha(alpha);
        close=panel.close;
    }
    if(close && dialog.load()==scene && stack(ui.mClient)->getTopScene()==scene && !popping.exchange(true))
        stack(ui.mClient)->schedulePopScreen(1);
}
void draw(ll::event::AfterUIRenderEvent& e){
    if(!ready || visible())return;
    auto screen=e.screenView().getScreenName();
    if(screen!="hud_screen" && screen!="hud.hud_screen")return;
    auto& ui=e.uiRenderContext();
    if(!ui.mClient.isPrimaryClient() || ui.mClient.getOptions().getHideHud() || interop::replaying())return;
    UIScene const& current=ui.mCurrentScene;
    auto const* top=ui.mClient.getTopScene();
    if(!gameplayLayer(ui.mClient.isInGameInputEnabled(),
                     top && top!=static_cast<AbstractScene const*>(&current),interop::epicMenuOpen()))return;
    auto cfg=settings::current();
    auto size=e.screenView().mSize.get();
    hook::drawTarget(ui,size.x,size.y);
    Position pos{cfg.hudX,cfg.hudY};
    StaminaBar bar;
    float t;
    {
        std::lock_guard lock(guard);
        if(!display || !meter.visible(cfg.showAlways,cfg.hideAutomatically,meter.showingStatus()))return;
        bar=meter;
        t=std::chrono::duration<float>(Clock::now()-last).count()*20.f;
    }
    Canvas{ui}.drawBar(bar,{pos.left(int(size.x)),pos.top(int(size.y)),81,9},t);
}
} // namespace

bool visible(){return dialog.load()!=nullptr;}
void open(){if(ready && !visible())requested=true;}
void reset(){
    std::lock_guard lock(guard);
    requested=display=false;
    unlockCue=false;
    meter={};
    if(visible())panel.close=true;
}
bool key(int code,bool down){
    if(!visible() || !foreground)return false;
    if(!down)return true;
    std::lock_guard lock(guard);
    if(code==27)panel.close=true;
    if(panel.moving && !panel.close){
        auto r=panel.bar();
        if(code==13)panel.apply(Panel::save);
        if(code>=37 && code<=40)
            panel.pos.place(float(r.x+(code==39)-(code==37)),float(r.y+(code==40)-(code==38)),panel.width,panel.height);
    }
    return true;
}
void tick(IClientInstance& client,bool input,int stamina,int maximum,bool exhausted,bool infinite,bool playable,float status){
    if(!ready)return;
    auto cfg=settings::current();
    // Java plays the local level-up cue when the unlock request is sent.
    if(unlockCue.exchange(false) && cfg.actionSounds){
        if(auto player=client.getLocalPlayer()){
            auto audio=player->getLevel().getSoundPlayer();
            audio->play("random.levelup",player->getPosition(),1.f,1.f,std::nullopt);
        }
    }
    {
        std::lock_guard lock(guard);
        display=playable && cfg.enabled && cfg.useStamina;
        meter.tick(stamina,maximum,infinite,exhausted);
        meter.indicator(cfg.showStatus?status:-1.f);
        last=Clock::now();
    }
    if(visible() || !input || !cfg.enabled)return;
    bool moving=settings::takeMoveRequest();
    bool learn=requested.exchange(false) || settings::takeLearnRequest();
    if(!moving && !learn)return;
    auto page=client.getSceneFactory().createCommonDialogInfoScreen("ParCool","");
    if(!page)return;
    {
        std::lock_guard lock(guard);
        panel={};
        panel.pos={cfg.hudX,cfg.hudY};
        panel.moving=moving;
        popping=false;
        foreground=true;
        dialog=page.get();
    }
    stack(client)->pushScreen(std::move(page),false);
}
bool start(){
    if(!hookedBehind)hookedBehind=Behind::hook()>=0;
    if(hookedBehind && !hookedExit)hookedExit=Exit::hook()>=0;
    if(!hookedBehind || !hookedExit){stop();return false;}
    auto& bus=ll::event::EventBus::getInstance();
    if(!before)before=bus.emplaceListener<ll::event::BeforeUIRenderEvent>(render);
    if(!after)after=bus.emplaceListener<ll::event::AfterUIRenderEvent>(draw);
    if(!mouse)mouse=bus.emplaceListener<ll::event::MouseInputEvent>(pointer);
    ready=before && after && mouse;
    if(!ready)stop();
    return ready;
}
bool stop(){
    reset();
    ready=false;
    if(visible())return false;
    auto& bus=ll::event::EventBus::getInstance();
    if(before && bus.removeListener(before))before.reset();
    if(after && bus.removeListener(after))after.reset();
    if(mouse && bus.removeListener(mouse))mouse.reset();
    if(hookedExit && Exit::unhook())hookedExit=false;
    if(hookedBehind && Behind::unhook())hookedBehind=false;
    return !before && !after && !mouse && !hookedBehind && !hookedExit;
}
} // namespace parcool::hud
