#include "../src/GrappleRope.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace {
using namespace parcool::grapple;
using Cell=std::array<int,3>;
using Box=parcool::obstacle::Box;
int lane{},tick{};

void check(bool pass,int line) {
    if (pass) return;
    std::fprintf(stderr,"GrappleGeometry case %d frame %d failed at line %d\n",lane,tick,line);
    std::exit(1);
}
#define CHECK(test) check((test),__LINE__)

struct Level {
    std::vector<Cell> cells;
    std::optional<Box> bounds(Cell c) const {
        Point p{double(c[0]),double(c[1]),double(c[2])};
        return Box{p,add(p,{1,1,1})};
    }
    bool empty(Box b) const {
        for (auto c:cells) {
            bool overlap=true;
            for (int i=0;i<3;++i)
                if (b.max[i]<=c[i] || b.min[i]>=c[i]+1) overlap=false;
            if (overlap) return false;
        }
        return true;
    }
    std::optional<Hit> operator()(Point a,Point b) const {
        std::optional<Hit> result;
        Point d=sub(b,a);
        double nearest=2.;
        for (auto c:cells) {
            double start=0.,end=1.;
            int face=-1;
            for (int i=0;i<3;++i) {
                if (std::abs(d[i])<1.e-12) {
                    if (a[i]<=c[i] || a[i]>=c[i]+1) end=-1.;
                    continue;
                }
                double t0=(c[i]-a[i])/d[i],t1=(c[i]+1-a[i])/d[i];
                if (t0>t1) std::swap(t0,t1);
                if (t0>start) {start=t0;face=i;}
                end=std::min(end,t1);
            }
            if (start>end || start>=nearest) continue;
            nearest=start;
            Point normal{};
            if (face>=0) normal[face]=d[face]>0?-1.:1.;
            result=Hit{add(a,scale(d,start)),normal,c};
        }
        return result;
    }
};
}

int main() {
    std::ifstream in("build/motion/contacts.txt");
    auto scalar=[&](){double n{}; CHECK(bool(in>>n)); return n;};
    auto integer=[&](){int n{}; CHECK(bool(in>>n)); return n;};
    auto point=[&](){return Point{scalar(),scalar(),scalar()};};
    auto cell=[&](){return Cell{integer(),integer(),integer()};};
    Level scene;
    Geometry world(scene);
    int wrapped=0, peak=0, assisted=0, direct=0, removed=0;
    for(lane=0;lane<12;++lane) {
        Rope r;
        Rules cfg;
        if(!lane) cfg.maxBends=0;
        for(tick=0;tick<64;++tick) {
            CHECK(lane==integer() && tick==integer());
            auto anchor=point(),body=point();
            if (!tick) {
                r.anchor=r.pivot=anchor;
                r.total=7.5;
            }
            int count=integer();
            scene.cells.clear();
            for(int i=0;i<count;++i) scene.cells.push_back(cell());
            if (tick%4==0) r.setFree(std::max(1.5,length(sub(body,r.pivot))-.08));
            auto before=r.contacts.size();
            world.update(r,body,cfg,tick%3==0);
            CHECK(std::abs(r.total-scalar())<1.e-8);
            CHECK(std::abs(r.wrapped-scalar())<1.e-8);
            CHECK(std::abs(r.freeLength()-scalar())<1.e-8);
            CHECK(length(sub(r.pivot,point()))<1.e-8);
            CHECK(int(r.contacts.size())==integer());
            if (!r.contacts.empty()) ++wrapped;
            if (r.contacts.size()<before) ++removed;
            peak=std::max(peak,int(r.contacts.size()));
            for (auto const& h:r.contacts) CHECK(length(sub(h.position(),point()))<1.e-8);
            auto t=find(world,{anchor,point(),point()},cfg);
            int expected=integer();
            CHECK((t ? t->assisted ? 2 : 1 : 0)==expected);
            if (t) {
                if (t->assisted) ++assisted;
                else ++direct;
                CHECK(length(sub(t->point,point()))<1.e-8);
                CHECK(t->block==cell());
            }
        }
    }
    CHECK((in>>std::ws).eof());
    std::printf("PASS 768 Java contact and aim frames, %d bent, %d maximum bends, %d removals, %d direct hits, %d assisted\n",
                wrapped,peak,removed,direct,assisted);
    CHECK(wrapped>0 && removed>0 && peak>=2 && assisted>0 && direct>0);
}
