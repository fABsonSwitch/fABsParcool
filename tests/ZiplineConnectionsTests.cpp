#include "../src/ZiplineConnections.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace parcool::zipline;

int main() {
    Connections world;
    Rope rope;
    Hook a{{0,80,0},{1,0,0}}, b{{192,80,0},{-1,0,0}}, c{{30,86,10}};
    bool missing=false, obstruction=false;
    int samples=0;
    auto use=[&](std::optional<Hook> next,bool crouch=false) {
        return world.use(rope,next,crouch,[&](Cell p)->std::optional<Hook> {
            if(missing)return {};
            assert(p==a.cell || p==b.cell || p==c.cell);
            return p==a.cell?a:p==b.cell?b:c;
        },[&](Point,double radius){assert(radius==.2);++samples;return obstruction;});
    };
    assert(use({})==Result::Pass);
    for(auto tension:{Tension::Loose,Tension::VeryLoose,Tension::Straight,Tension::Standard}) {
        assert(use({},true)==Result::TensionChanged && rope.tension==tension);
    }
    assert(use(a,true)==Result::Selected);
    assert(use(a)==Result::Pass && rope.anchor==a.cell);
    assert(use(Hook{{192,80,1}})==Result::TooFar);
    assert(use(Hook{{std::numeric_limits<int>::min(),80,0}})==Result::TooFar);
    assert(use(Hook{{0,81,0}})==Result::TooSteep);
    assert(use(Hook{{96,177,0}})==Result::TooSteep);
    assert(use(Hook{{110,178,0}})==Result::TooSteep);
    assert(samples==0 && rope.anchor==a.cell);
    obstruction=true;
    assert(use(b)==Result::Obstructed && rope.anchor==a.cell && samples==1);
    obstruction=false;
    assert(use(b)==Result::Connected && !rope.anchor && samples==191);
    assert(std::abs(world.lines.at(0).shape.length()-192.4)<1e-9);
    assert(use(b)==Result::Selected);
    assert(use(a)==Result::Duplicate && rope.anchor==b.cell);
    assert(use({},true)==Result::Reset && !rope.anchor);
    assert(use(a)==Result::Selected);
    missing=true;
    assert(use(c)==Result::Missing && !rope.anchor);
    missing=false;
    assert(use({},true)==Result::TensionChanged);
    rope.color=0xff00cc;
    assert(use(a)==Result::Selected && use(c)==Result::Connected);
    assert(use(b)==Result::Selected && use(c)==Result::Connected);
    assert(world.lines.size()==3 && world.lines[1].tension==Tension::Loose);
    auto drops=world.detach(a.cell);
    assert(drops.size()==2 && drops[0].color==5013478 && drops[1].color==rope.color);
    assert(drops[1].tension==Tension::Standard && !drops[1].anchor);
    assert(world.detach(a.cell).empty() && world.lines.size()==1);
    assert(world.detach(c.cell).size()==1 && world.lines.empty());
    assert(use(a)==Result::Selected && use(Hook{{97,177,0}})==Result::Connected);
    std::puts("Rope selection, limits, iron offsets, obstacles, reverse duplicates and multicut passed.");
}
