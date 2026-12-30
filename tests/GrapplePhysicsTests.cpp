#include "../src/GrapplePhysics.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace parcool::grapple;
namespace {
int row{};
void check(bool test, int line) {
    if (test) return;
    std::fprintf(stderr,"GrapplePhysics row %d, line %d\n",row,line);
    std::exit(1);
}
#define CHECK(t) check((t),__LINE__)

void reference() {
    std::ifstream in("build/motion/grapple.txt");
    auto scalar=[&](){
        double d{};
        CHECK(bool(in>>d));
        return d;
    };
    auto vector=[&](){ return Point{scalar(),scalar(),scalar()}; };
    auto compare=[&](Point result) {
        auto expected=vector();
        for (int i=0;i<3;++i) CHECK(std::abs(expected[i]-result[i])<1.e-9);
    };
    for(row=1;row<=4096;++row) {
        Point p=vector(),v=vector(),pivot=vector();
        double rope=scalar();
        Point force=vector();
        double drag=scalar(),dt=scalar(),compliance=scalar();
        auto s=substep(p,v,pivot,rope,force,drag,dt,compliance);
        compare(s.position);
        compare(s.velocity);
        CHECK(std::abs(s.tension-scalar())<1.e-9);
        compare(attachment(p));
        auto d=direction(pivot,p);
        compare(d);
        compare(tangential(v,d));
        compare(clampSpeed(v,1.6));
    }
    CHECK((in>>std::ws).eof());
}
}

int main(){
    reference();
    auto velocity=reconcile({1.,2.,-3.},{1.,1.,-1.},{.6,1.,-.999999});
    CHECK((velocity==Point{.6,2.,-3.}));
    struct Geometry {
        bool clear(Point,Point b) const {return b[0]<.25;}
    } world;
    CHECK(contactBoundary(world,{},{},{1,0,0})[0]==.25);
    CHECK(contactBoundary(world,{},{.4,0,0},{1,0,0})[0]==1.);
    std::puts("PASS 4096 Java GrapplePhysics rows, axis reconciliation and contact search");
}
