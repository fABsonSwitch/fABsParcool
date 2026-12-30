#pragma once
#include "GrapplePhysics.h"

#include <limits>
#include <numbers>
#include <optional>

namespace parcool::grapple {

// ParCool 4.0.2.0 server defaults. Distances are blocks, times are game ticks.
struct Rules {
    double maxRange=48., hookSpeed=4., minLength=1.5, reelOut=.35;
    double control=.012, assist=.35, damping=.015, airResistance=.013;
    double maxSpeed=1.6, drag=.997, compliance=.0005, boost=.36;
    int keepTicks=30;
    double momentumDrag=.98;
    int assistDegrees=14, substeps=6;
    bool allowWrapping=true;
    int maxBends=40;
    double maxTension=26., pullStrength=.12, pullLimit=.75;
};

struct Hit {
    Point point{}, normal{};
    std::array<int,3> block{};
    bool assisted{};
};
struct Aim {
    Point eye{}, look{}, velocity{};
};
inline Point unit(Point v) {
    auto d=length(v);
    return d<1.e-4 ? Point{} : scale(v,1./d);
}
constexpr Point cross(Point a,Point b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}

inline Point ideal(Aim const& aim,double reach) {
    constexpr double elevation=50.*std::numbers::pi/180.;
    Point forward{aim.look[0],0.,aim.look[2]};
    forward=dot(forward,forward)<1.e-6 ? Point{0,0,1} : unit(forward);
    auto distance=std::min(10.+12.*length({aim.velocity[0],0.,aim.velocity[2]}),reach*.8);
    return add(add(aim.eye,scale(forward,distance*std::cos(elevation))),{0,distance*std::sin(elevation),0});
}

// The ray visitor returns the first solid collision, never a fluid or entity.
// Test the minimum range before moving the anchor off the face.
template<class Ray>
std::optional<Hit> cast(Ray& trace, Point eye, Point ray, double reach, bool assisted) {
    auto hit=trace(eye,add(eye,scale(ray,reach)));
    if (!hit) return {};
    auto delta=sub(hit->point,eye);
    if (dot(delta,delta)<9.) return {};
    hit->point=add(hit->point,scale(hit->normal,.09));
    hit->assisted=assisted;
    return hit;
}

template<class Ray>
std::optional<Hit> find(Ray& trace,Aim const& aim,Rules const& cfg) {
    auto forward=unit(aim.look);
    auto best=cast(trace,aim.eye,forward,cfg.maxRange,false);
    if (best || cfg.assistDegrees<=0) return best;
    auto side=cross(forward,{0,1,0});
    side=dot(side,side)<1.e-6 ? Point{1,0,0} : unit(side);
    auto up=unit(cross(side,forward));
    auto preferred=ideal(aim,cfg.maxRange);
    double cost=std::numeric_limits<double>::max();
    constexpr double pi=std::numbers::pi;
    for(int ring=1;ring<=3;++ring) {
        double theta=cfg.assistDegrees*pi/180.*ring/3.;
        double radius=std::sin(theta);
        auto centre=scale(forward,std::cos(theta));
        for (int i=0;i<12;++i) {
            double phi=pi*ring/12.+2.*pi*i/12.;
            auto ray=add(add(centre,scale(side,radius*std::cos(phi))),scale(up,radius*std::sin(phi)));
            auto candidate=cast(trace,aim.eye,ray,cfg.maxRange,true);
            if (!candidate) continue;
            auto delta=sub(candidate->point,preferred);
            double score=dot(delta,delta);
            if (score<cost) {
                cost=score;
                best=candidate;
            }
        }
    }
    return best;
}

struct Preview {
    std::optional<Hit> target;
    int cooldown{};
    template<class Ray>
    void update(Ray& trace,Aim const& aim,Rules const& cfg,bool visible) {
        if (!visible) { target.reset(); return; }
        if (auto direct=cast(trace,aim.eye,unit(aim.look),cfg.maxRange,false)) {
            target=direct;
            cooldown=0;
        } else if (cooldown>0) --cooldown;
        else {
            cooldown=3;
            target=find(trace,aim,cfg);
        }
    }
};
} // namespace parcool::grapple
