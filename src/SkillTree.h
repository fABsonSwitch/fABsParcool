#pragma once
#include "Learning.h"
#include "HudLayout.h"

namespace parcool::hud {
using learning::Skill;
struct SkillGraph {
    struct Node { int x{},y{}; };
    std::array<Node,learning::skills.size()> nodes{};
    int w{},h{};
    // Child and root order in the supplied 4.0.2.0 skill trees.
    static constexpr std::array order{
        Skill::Run,Skill::Swim,Skill::Vault,Skill::Breakfall,Skill::TrickJump,Skill::LongJump,Skill::Dodge,
        Skill::Dive,Skill::Skydive,Skill::HorizontalWallRun,Skill::WallJump,Skill::WallRun,Skill::Castaway,
        Skill::Crawl,Skill::Slide,Skill::HideInBlock,Skill::ChargeJump,
        Skill::HangOn,Skill::ClimbUp,Skill::PoleClimb,Skill::SlideDown,Skill::HangDown
    };
    constexpr int branch(Skill s,int x,int y) {
        int width=0;
        for(auto id:order)if(learning::info(id)->parent==s){
            if(width)width+=32;
            width+=branch(id,x+width,y+96);
        }
        width=std::max(32,width);
        nodes[static_cast<size_t>(s)]={x+(width-32)/2,y};
        h=std::max(h,y+32);
        return width;
    }
    constexpr SkillGraph(){
        for(auto root:order)if(learning::info(root)->parent==Skill::None){
            if(w)w+=40;
            w+=branch(root,w,0);
        }
    }
};
inline constexpr SkillGraph graph{};
static_assert(graph.order.size()==learning::skills.size());

struct TreeView {
    Rect view{};
    Skill selected{Skill::None},pressed{Skill::None};
    int side{},offsetX{},offsetY{};
    float startX{},startY{};
    int startOffsetX{},startOffsetY{};
    bool held{},dragging{};
    int units(int value) const {return (value*side+16)/32;}
    static int bounded(int v,int window,int content){
        return content<=window?(window-content)/2:std::clamp(v,window-content,0);
    }
    void bound(){
        offsetX=bounded(offsetX,view.w,units(graph.w));
        offsetY=bounded(offsetY,view.h,units(graph.h));
    }
    void fit(){
        side=std::clamp(std::min(view.w*32/graph.w,view.h*32/graph.h),16,32);
        offsetX=offsetY=0;
        bound();
    }
    void resize(Rect area){
        if(view.x==area.x && view.y==area.y && view.w==area.w && view.h==area.h)return;
        view=area;
        held=dragging=false;
        fit();
    }
    Rect icon(Skill id) const {
        if(!learning::info(id))return {};
        auto n=graph.nodes[static_cast<size_t>(id)];
        return {view.x+offsetX+units(n.x),view.y+offsetY+units(n.y),side,side};
    }
    Skill at(float x,float y) const {
        if(view.hit(x,y))for(auto id:graph.order)if(icon(id).hit(x,y))return id;
        return Skill::None;
    }
    void zoom(int delta){
        if(!side)return;
        int next=std::clamp(side+delta,16,64);
        int ax=view.w/2, ay=view.h/2;
        auto r=icon(selected);
        if(selected!=Skill::None && view.hit(float(r.x+side/2),float(r.y+side/2))){
            ax=r.x+side/2-view.x;ay=r.y+side/2-view.y;
        }
        offsetX=ax-(ax-offsetX)*next/side;
        offsetY=ay-(ay-offsetY)*next/side;
        side=next;
        bound();
    }
    void down(float x,float y){
        held=view.hit(x,y);
        dragging=false;
        pressed=at(x,y);
        startX=x;startY=y;startOffsetX=offsetX;startOffsetY=offsetY;
    }
    void pan(float x,float y){
        if(!held)return;
        if(std::abs(x-startX)>2 || std::abs(y-startY)>2)dragging=true;
        if(dragging){
            offsetX=startOffsetX+int(x-startX);
            offsetY=startOffsetY+int(y-startY);
            bound();
        }
    }
    void up(float x,float y){
        pan(x,y);
        if(held && !dragging && at(x,y)==pressed)selected=pressed;
        held=dragging=false;
    }
    Skill purchase(learning::Progress const& p,bool learningOn) const {
        return learningOn && p.canLearn(selected)?selected:Skill::None;
    }
};
} // namespace parcool::hud
