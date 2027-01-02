#include "../src/GrappleBurst.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace parcool::grapple;
using Cell=std::array<int,3>;

int checks{};
void check(bool ok,int line) {
    ++checks;
    if(ok)return;
    std::fprintf(stderr,"Grapple burst check failed, line %d\n",line);
    std::exit(1);
}
#define CHECK(...) check((__VA_ARGS__),__LINE__)

std::optional<Cell> pick(Point anchor,std::vector<Cell> const& solid) {
    return anchoredCell(anchor,[&](Cell const& c) {
        for(auto const& s:solid)if(s==c)return false;
        return true;
    });
}
struct World {
    std::optional<Hit> hit;
    std::optional<Hit> operator()(Point,Point) {return hit;}
    void update(Rope&,Point,Rules const&,bool) {}
    bool clear(Point,Point) const {return true;}
};
// Run a real cast and count the ticks that would show a burst.
int bursts(std::optional<Hit> hit,int ticks) {
    World world{hit};
    Rules cfg;
    Grapple g;
    Input in;
    in.held=true;
    in.aim={{0.,1.62,0.},{0.,0.,1.},{}};
    int total=0;
    for(int i=0;i<ticks;++i) {
        in.attackPressed=i==0 || i==ticks-1;
        auto before=g.phase;
        g.step(in,cfg,world);
        total+=int(caught(before,g.phase));
        // Follow the planned swing, so the hook remains attached.
        if(g.phase==Phase::Attached)in.feet=add(in.feet,g.delta);
    }
    return total;
}
}

int main() {
    using enum Phase;
    for(auto before:{Idle,Flying,Attached,Retracting})
        for(auto after:{Idle,Flying,Attached,Retracting})
            CHECK(caught(before,after)==(after==Attached && before!=Attached));

    // Below a ceiling, above a floor, and beside a west face.
    CHECK(pick({100.5,127.91,111.5},{{100,128,111}})==Cell{100,128,111});
    CHECK(pick({.5,64.09,.5},{{0,63,0}})==Cell{0,63,0});
    CHECK(pick({9.91,64.5,.5},{{10,64,0}})==Cell{10,64,0});
    // A slab leaves the anchor in its own cell, which wins over the floor.
    CHECK(pick({.5,64.59,.5},{{0,64,0},{0,63,0}})==Cell{0,64,0});
    // Floor, not truncation, below zero.
    CHECK(pick({-.5,-1.91,-.09},{{-1,-3,-1}})==Cell{-1,-3,-1});
    // Java order: down, up, north, south, west, east.
    std::vector<Cell> around{{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
    while(!around.empty()) {
        CHECK(pick({.5,.5,.5},around)==around.front());
        around.erase(around.begin());
    }
    CHECK(!pick({.5,.5,.5},{}));
    CHECK(catchBurst.count==8.f);

    CHECK(bursts(Hit{{0.,1.62,10.},{0.,0.,-1.}},20)==1);
    CHECK(bursts({},30)==0);
    std::printf("PASS %d grapple catch burst checks\n",checks);
}
