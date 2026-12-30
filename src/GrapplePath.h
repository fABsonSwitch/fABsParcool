#pragma once

#include "Grapple.h"

namespace parcool::grapple {

// Keep the visual curve separate from physical contacts. Round corners without
// changing the pivot that controls the player's pendulum.
struct RopePath {
    std::vector<Point> points;
    std::vector<Point> nodes;

    void straight(Point from,Point to,double slack,double sag,Point wobble) {
        Point offset=sub(to,from);
        double distance=length(offset);
        int segments=static_cast<int>(std::clamp(std::ceil(distance/.6),1.,80.));
        double drop=0.;
        if (slack>0 && distance>1.e-6) {
            double horizontal=std::sqrt(offset[0]*offset[0]+offset[2]*offset[2])/distance;
            drop=std::min(slack*.2,.45)*horizontal*sag;
        }
        bool sway=dot(wobble,wobble)>1.e-8;
        for (int i=points.empty()?0:1;i<=segments;++i) {
            double t=double(i)/segments;
            Point p=add(from,scale(offset,t));
            double weight=4.*t*(1.-t);
            if (drop>0) p[1]-=drop*weight;
            if (sway) p=add(p,scale(wobble,weight));
            points.push_back(p);
        }
    }

    void corner(Point from,Point center,Point to) {
        for (int i=1;i<=7;++i) {
            double t=double(i)/7., u=1.-t;
            points.push_back(add(add(scale(from,u*u),scale(center,2.*u*t)),scale(to,t*t)));
        }
    }

    // Read contacts in hand-to-anchor order. The only span that can hang
    // loose or wobble is the first one, between the hand and nearest pivot.
    void sample(Grapple const& g,Point origin,float partial,double sag,Point wobble) {
        points.clear();
        if (g.phase==Phase::Idle) return;
        auto const& rope=g.rope;
        if (g.phase!=Phase::Attached) {
            straight(origin,add(origin,scale(sub(rope.anchor,origin),g.progress(partial))),0.,0.,{});
            return;
        }
        nodes.clear();
        nodes.push_back(origin);
        for (auto it=rope.contacts.rbegin();it!=rope.contacts.rend();++it)
            nodes.push_back(it->position());
        auto separation=sub(rope.pivot,rope.anchor);
        if (rope.contacts.empty() && dot(separation,separation)>1.e-4)
            nodes.push_back(rope.pivot);
        nodes.push_back(rope.anchor);
        double slack=double(float(rope.freeLength()))-length(sub(nodes[1],origin));
        Point start=origin;
        for (std::size_t i=1;i<nodes.size();++i) {
            auto center=nodes[i];
            Point entry=center,leave=center;
            if (i+1<nodes.size()) {
                Point a=sub(center,start), b=sub(nodes[i+1],center);
                double in=length(a),out=length(b);
                if (in>1.e-4 && out>1.e-4) {
                    double radius=std::min(.4,.45*std::min(in,out));
                    for (int axis=0;axis<3;++axis) {
                        entry[axis]=center[axis]-a[axis]*(radius/in);
                        leave[axis]=center[axis]+b[axis]*(radius/out);
                    }
                }
            }
            straight(start,entry,i==1?slack:0.,sag,i==1?wobble:Point{});
            if (i+1<nodes.size()) corner(entry,center,leave);
            start=leave;
        }
    }
};
} // namespace parcool::grapple
