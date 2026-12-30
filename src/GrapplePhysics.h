#pragma once

#include "Obstacle.h"

#include <algorithm>
#include <cmath>

namespace parcool::grapple {
using Point = obstacle::Vector;
constexpr Point add(Point a, Point b) { return {a[0]+b[0],a[1]+b[1],a[2]+b[2]}; }
constexpr Point sub(Point a, Point b) { return {a[0]-b[0],a[1]-b[1],a[2]-b[2]}; }
constexpr Point scale(Point a, double s) { return {a[0]*s,a[1]*s,a[2]*s}; }
constexpr double dot(Point a, Point b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
inline double length(Point a) { return std::sqrt(dot(a,a)); }
constexpr Point attachment(Point feet) { return add(feet,{0.,1.4,0.}); }
constexpr Point tangential(Point v, Point radial) { return sub(v,scale(radial,dot(v,radial))); }

inline Point direction(Point pivot, Point body) {
    auto offset=sub(body,pivot);
    double d=length(offset);
    return d<1.e-6 ? Point{0,-1,0} : scale(offset,1./d);
}

inline Point clampSpeed(Point v, double limit) {
    double sq=dot(v,v);
    return sq<=limit*limit || sq<1.e-12 ? v : scale(v,limit/std::sqrt(sq));
}

struct Solve {
    Point position, velocity;
    double tension;
};

// Java GrapplePhysics uses a compliant unilateral constraint. A slack
// rope cannot push the player, even during the initial three catch ticks.
inline Solve substep(Point p, Point v, Point pivot, double freeLength, Point force,
                     double drag, double dt, double compliance) {
    v=scale(add(v,scale(force,dt)),drag);
    auto next=add(p,scale(v,dt));
    auto radial=sub(next,pivot);
    double d=length(radial);
    double stretch=d-freeLength;
    double tension=0;
    if (stretch>0 && d>1.e-7) {
        double correction=-stretch/(1.+compliance/(dt*dt));
        next=add(next,scale(radial,correction/d));
        tension=std::abs(correction)/(dt*dt);
    }
    return {next,scale(sub(next,p),1./dt),tension};
}

inline Point reconcile(Point velocity, Point planned, Point actual) {
    for (int i=0;i<3;++i)
        if (std::abs(actual[i])<std::abs(planned[i])-1.e-5) velocity[i]=actual[i];
    return velocity;
}

// Return the blocked side of the boundary, which RopeState uses to add a bend.
template<class Geometry>
Point contactBoundary(Geometry& world, Point pivot, Point from, Point to) {
    if (!world.clear(pivot,from)) return to;
    double lo=0,hi=1;
    auto span=sub(to,from);
    for (int i=0;i<8;++i) {
        double mid=(lo+hi)*.5;
        if (world.clear(pivot,add(from,scale(span,mid)))) lo=mid;
        else hi=mid;
    }
    return add(from,scale(span,hi));
}
} // namespace parcool::grapple
