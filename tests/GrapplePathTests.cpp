#include "../src/GrapplePath.h"
#include <cassert>
#include <iostream>

using namespace parcool::grapple;

bool near(Point a,Point b) {return length(sub(a,b))<1.e-8;}

int main() {
    Grapple g;
    RopePath path;
    auto& r=g.rope;
    auto& p=path.points;
    Point start{}, wobble{0,0,.15};
    r.anchor=r.pivot={12.,0.,0.};
    g.duration=6;
    g.phase=Phase::Flying;
    g.ticks=2;
    path.sample(g,start,.5f,1.,wobble);
    assert(near(p.front(),start) && std::abs(p.back()[0]-5.)<1.e-6);
    for (auto const& pt:p) assert(pt[1]==0. && pt[2]==0.);
    g.phase=Phase::Retracting;
    g.ticks=7;
    path.sample(g,start,.5f,1.,wobble);
    assert(near(p.back(),{6,0,0}));
    g.phase=Phase::Attached;
    r.total=20.;
    path.sample(g,start,0.,1.,wobble);
    assert(p.size()==21 && near(p[10],{6.,-.45,.15}));
    assert(near(p.front(),start) && near(p.back(),r.anchor));
    path.sample(g,start,0.,0.,{0.,0.,.00009});
    assert(near(p[10],{6.,0.,0.}));
    r.total=13.;
    path.sample(g,start,0.,1.,{});
    assert(near(p[10],{6.,-.2,0.}));
    r.anchor=r.pivot={0,12,0};
    r.total=50.;
    path.sample(g,start,0.,1.,{});
    assert(near(p[10],{0,6,0}));
    r.anchor={3.4,0.,3.4};
    r.pivot={3.4,0.,0.};
    path.sample(g,start,0.,1.,wobble);
    assert(p.size()==18);
    assert(near(p[5],{3.,0.,0.}) && near(p[12],{3.4,0.,.4}));
    assert(p[2][1]<0. && p[2][2]>0.);
    for (std::size_t i=5;i<p.size();++i) assert(p[i][1]==0.);
    auto previous=p;
    Hinge pivot;
    pivot.start=r.pivot;
    r.contacts.push_back(pivot);
    path.sample(g,start,0.,1.,wobble);
    assert(p==previous);
    Hinge next;
    next.start=r.anchor;
    r.contacts.insert(r.contacts.begin(),next);
    r.anchor={6.8,0.,3.4};
    path.sample(g,start,0.,1.,wobble);
    assert(near(p[5],{3.,0.,0.}) && near(p[12],{3.4,0.,.4}));
    assert(near(p[17],{3.4,0.,3.}) && near(p[24],{3.8,0.,3.4}));
    assert(near(p.back(),r.anchor));
    r.contacts.push_back(pivot);
    path.sample(g,start,0.,1.,wobble);
    for(auto const& pt:p) assert(std::isfinite(dot(pt,pt)));
    r.contacts.clear();
    // Rotating the same bend into any pair of axes must preserve the exit.
    for (int a=0;a<3;++a) for (int b=0;b<3;++b) if (a!=b) {
        for (int sign:{-1,1}) {
            r.pivot={};
            r.pivot[a]=sign*3.4;
            r.anchor=r.pivot;
            r.anchor[b]=sign*3.4;
            path.sample(g,start,0.,0.,{});
            auto leave=r.pivot;
            leave[b]=sign*.4;
            assert(p.size()==18 && near(p[12],leave));
        }
    }
    r.anchor={.05,.2,0.};
    r.pivot={.05,0.,0.};
    path.sample(g,start,0.,0.,{});
    assert(p.size()==10 && near(p[1],{.0275,0.,0.}) && near(p[8],{.05,.0225,0.}));
    r.anchor=r.pivot={100.,0.,0.};
    path.sample(g,start,0.,1.,{});
    assert(p.size()==81 && near(p.back(),r.anchor));
    g.phase=Phase::Idle;
    path.sample(g,start,0.,1.,{});
    assert(p.empty());
    std::cout<<"PASS rope flight, retraction, slack, sway, ordered bends, short spans and segment limit\n";
}
