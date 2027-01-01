#include "Hud.h"
#include "GrappleAdapter.h"
#include "HudLayout.h"
#include "Interop.h"
#include "Learning.h"
#include "Settings.h"
#include "StaminaBar.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/input/MouseInputEvent.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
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
};
struct Panel {
    Position pos;
    int width{},height{};
    float pixel{1},dx{},dy{};
    bool moving{},drag{},close{};
    enum Action {none,first,second,third,fourth,back,next,move,save,restore,cancel} pressed{};
    int page{},count{};
    std::array<learning::Skill,learning::skills.size()> list{};
    void populate(){
        auto p=learning::progress();
        count=0;
        for(auto const& item:learning::skills)if(p.available(item.id))list[count++]=item.id;
    }
    Rect bar() const {return {pos.left(width),pos.top(height),81,9};}
    Rect button(Action a) const {
        int cx=width/2, cy=height/2;
        int edge=bar().y<height/2 ? height-26 : 6;
        switch (a) {
            case first:case second:case third:case fourth:
                return {cx-120,cy-36+int(a-first)*20,240,18};
            case back:return {cx-120,cy-66,26,18};
            case next:return {cx+94,cy-66,26,18};
            case move:return {cx-120,cy+49,118,18};
            case save:return {cx-103,edge,66,19};
            case restore:return {cx-33,edge,66,19};
            case cancel:return moving ? Rect{cx+37,edge,66,19} : Rect{cx+2,cy+49,118,18};
            default:return {};
        }
    }
    Action over(float x,float y) const {
        if(button(cancel).hit(x,y))return cancel;
        if(moving){
            if(button(save).hit(x,y))return save;
            if(button(restore).hit(x,y))return restore;
        }else{
            if(button(move).hit(x,y))return move;
            for(auto a:{first,second,third,fourth,back,next})if(button(a).hit(x,y))return a;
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
        if(a==back && page>0)--page;
        if(a==next && (page+1)*4<count)++page;
        if(a>=first && a<=fourth && settings::current().skillTree){
            int i=page*4+a-first;
            if(i<count)learning::request(list[i]);
        }
    }
    void click(float x,float y,bool down){
        if(close || !width)return;
        if(down){
            pressed=over(x,y);
            if(moving && pressed==none){
                auto b=bar();
                dx=b.hit(x,y)?x-b.x:40.f;
                dy=b.hit(x,y)?y-b.y:4.f;
                drag=true;
                moveTo(x,y);
            }
        }else{
            moveTo(x,y);
            if(pressed!=none && pressed==over(x,y))apply(pressed);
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
        int cx=width/2,cy=height/2;
        c.fill({0,0,width,height},0x53000000);
        c.fill({cx-126,cy-72,252,144},0xff0f1216);
        c.fill({cx-125,cy-71,250,142},0xff22282d);
        c.label({cx-90,cy-69,180,14},count>4?"ParCool   "+std::to_string(page+1)+" / "+std::to_string((count+3)/4):"ParCool",0xffb3fb85);
        if(count>4){paint(back,"<",page>0);paint(next,">",(page+1)*4<count);}
        auto p=learning::progress();
        bool learn=settings::current().skillTree;
        c.label({cx-90,cy-55,180,16},!learn?"Skill learning off":!p.ready?"Waiting for local world":
            p.pending?"Learning...":"Available levels   "+std::to_string(p.level));
        for(int i=0;i<4 && page*4+i<count;i++){
            auto skill=list[page*4+i];
            auto const& data=*learning::info(skill);
            auto parent=learning::info(data.parent);
            std::string text=data.name;
            if(!learn)text+="   /   Available";
            else if(p.learned(skill))text+="   /   Learned";
            else if(parent && !p.learned(parent->id))text+="   /   Requires "+std::string(parent->name);
            else text="Learn "+text+"   /   "+std::to_string(data.cost)+(data.cost>1?" levels":" level");
            paint(Action(first+i),text,learn && p.canLearn(skill));
        }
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
    if(!visible() || !foreground || e.isCancelled() || e.actionButtonId()!=1)return;
    e.cancel();
    std::lock_guard lock(guard);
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
    if(!ui.mClient.isPrimaryClient() || ui.mClient.getOptions().getHideHud())return;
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
        panel.populate();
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
