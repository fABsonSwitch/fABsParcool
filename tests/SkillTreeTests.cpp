#include "../src/SkillTree.h"
#include <cassert>
#include <cstdio>
using namespace parcool;
using namespace parcool::hud;
int main(){
    learning::Progress p{};
    p.ready=true;
    p.level=69;
    unsigned seen=0;
    for(auto id:graph.order){
        auto bit=learning::bit(id);
        assert(!(seen&bit));
        auto parent=learning::info(id)->parent;
        if(parent!=Skill::None){
            assert(seen&learning::bit(parent));
            assert(graph.nodes[size_t(id)].y==graph.nodes[size_t(parent)].y+96);
        }
        seen|=bit;
    }
    assert(seen==(1u<<22)-1);
    p.registered=seen;
    int hits=0;
    for(int w:{128,186,240,312,520,868,1024}){
        for(int h:{96,132,190,360}){
            TreeView v;
            v.resize({8,28,w,h});
            assert(v.selected==Skill::None && v.purchase(p,true)==Skill::None);
            for(int scale=16;scale<=64;scale+=8){
                v.zoom(scale-v.side);
                assert(v.side==scale);
                for(auto id:graph.order){
                    auto r=v.icon(id);
                    v.offsetX+=v.view.x+w/2-r.x-r.w/2;
                    v.offsetY+=v.view.y+h/2-r.y-r.h/2;
                    v.bound();
                    r=v.icon(id);
                    int x=r.x+r.w/2,y=r.y+r.h/2;
                    assert(v.at(float(x),float(y))==id);
                    assert(v.at(0.f,0.f)==Skill::None);
                    for(auto other:graph.order){
                        if(id==other)continue;
                        auto b=v.icon(other);
                        assert(r.x+r.w<=b.x || b.x+b.w<=r.x || r.y+r.h<=b.y || b.y+b.h<=r.y);
                    }
                    v.down(float(x),float(y));
                    v.up(float(x),float(y));
                    assert(v.selected==id && v.purchase(p,false)==Skill::None);
                    bool root=learning::info(id)->parent==Skill::None;
                    assert(v.purchase(p,true)==(root?id:Skill::None));
                    p.pending=true;
                    assert(v.purchase(p,true)==Skill::None);
                    p.pending=false;
                    v.down(float(x),float(y));v.pan(float(x+80),float(y-20));v.up(float(x),float(y));
                    assert(v.selected==id && !v.held);
                    v.down(float(x),float(y));v.up(-999.f,-999.f);
                    assert(v.selected==id);
                    ++hits;
                }
            }
            v.zoom(8);assert(v.side==64);
            v.zoom(-100);assert(v.side==16);
        }
    }
    std::printf("PASS %d skill selections across 28 viewports, seven sizes, locked, pending and disabled states\n",hits);
}
