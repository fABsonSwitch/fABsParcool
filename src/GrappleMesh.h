#pragma once
#include "GrapplePath.h"
#include <array>
#include <span>

namespace parcool::grapple {
struct RopeMotion {
    Point movement{}, velocity{}, offset{};
    void update(Point delta,Point radial) {
        auto kick=tangential(sub(delta,movement),radial);
        movement=delta;
        velocity=scale(sub(add(velocity,scale(kick,.7)),scale(offset,.4)),.82);
        offset=clampSpeed(tangential(add(offset,velocity),radial),.08);
    }
};

inline Point handOrigin(Point eye,Point forward,Point up) {
    return add(eye,add(scale(forward,.45),sub(scale(unit(cross(forward,up)),.3),scale(up,.28))));
}
inline Point shoulderOrigin(Point feet,Point forward,bool left=false) {
    return add(attachment(feet),add(scale(forward,.1),scale(Point{-forward[2],0.,forward[0]},left?-.22:.22)));
}

struct Lens {
    Point eye,forward;
    double depth(Point p) const { return dot(sub(p,eye),forward); }
    std::array<float,2> project(Point p,Point right,Point up,double sx,double sy) const {
        double z=depth(p);
        if(!(z>1.e-4))return {-1,-1};
        auto delta=sub(p,eye);
        double x=sx*dot(delta,right)/z,y=sy*dot(delta,up)/z;
        if(!(std::abs(x)<=1.5 && std::abs(y)<=1.5))return {-1,-1};
        return {float(.5+.5*x),float(.5-.5*y)};
    }
};

struct RopeVertex {
    Point pos;
    float u,v,shade;
};

// A tapered rope can end in a triangle with two identical vertices.
inline Point faceNormal(Point a,Point b,Point c) {
    auto n=cross(sub(b,a),sub(c,a));
    auto squared=dot(n,n);
    return squared>1.e-24 ? scale(n,1./std::sqrt(squared)) : Point{0.,1.,0.};
}

// Transport the previous cross section along the curve, including across frames.
// A fixed world up vector would flip the texture on almost vertical swings.
struct RopeFrame {
    Point tangent{},side{};
    void turn(Point t) {
        Point axis=cross(tangent,t);
        double s=length(axis);
        if(s>1.e-9) {
            axis=scale(axis,1./s);
            double c=dot(tangent,t);
            side=add(add(scale(side,c),scale(cross(axis,side),s)),scale(axis,dot(axis,side)*(1.-c)));
        }
        tangent=t;
        side=tangential(side,t);
        if(dot(side,side)<1.e-10) side=cross(t,std::abs(t[1])<.9?Point{0,1,0}:Point{1,0,0});
        side=scale(side,1./length(side));
    }
    std::array<Point,4> section(Point p) const {
        auto a=scale(side,double(.04f)),b=cross(tangent,a);
        return {add(p,add(a,b)),add(p,sub(a,b)),sub(p,add(a,b)),sub(p,sub(a,b))};
    }
};

struct RopeMesh {
    RopeFrame first;
    std::vector<RopeVertex> cable,tip;
    using Ring=std::array<Point,4>;
    static float shade(Point n) {
        n=unit(n);
        return float((.81+.19*n[1])*(1.-.12*std::abs(n[0])));
    }
    static void quad(std::vector<RopeVertex>& vertices,Ring const& r,float u0,float v0,float u1,float v1,float a,float b) {
        RopeVertex const q[]={{r[0],u0,v0,a},{r[1],u1,v0,a},{r[2],u1,v1,b},{r[3],u0,v1,b}};
        for(int i:{0,1,2,0,2,3})vertices.push_back(q[i]);
    }
    // GrappleTipModel uses a two-pixel shaft, four cutout flukes and a cap.
    void hook(Point head,Point back,float light) {
        auto right=unit(Point{back[2],0.,-back[0]});
        if(dot(right,right)<.5)right={1,0,0};
        auto z=cross(right,back);
        auto at=[&](double x,double y,double depth) {
            return add(head,scale(add(add(scale(right,-x),scale(back,-y)),scale(z,depth)),1./16.));
        };
        auto face=[&](Ring corners,float u,float v,float w,float h) {
            quad(tip,corners,u/32,v/32,(u+w)/32,(v+h)/32,light,light);
        };
        face({at(1,-8,-1),at(1,-8,1),at(1,0,1),at(1,0,-1)},28,2,2,8);
        face({at(-1,-8,1),at(-1,-8,-1),at(-1,0,-1),at(-1,0,1)},24,2,2,8);
        face({at(-1,-8,-1),at(1,-8,-1),at(1,0,-1),at(-1,0,-1)},26,2,2,8);
        face({at(1,-8,1),at(-1,-8,1),at(-1,0,1),at(1,0,1)},30,2,2,8);
        face({at(-1,-8,1),at(1,-8,1),at(1,-8,-1),at(-1,-8,-1)},26,0,2,2);
        face({at(-1,0,-1),at(1,0,-1),at(1,0,1),at(-1,0,1)},28,2,2,-2);
        for(double sign:{-1.,1.}) {
            face({at(-3*sign,-6,3*sign),at(3*sign,-6,3*sign),at(3*sign,0,3*sign),at(-3*sign,0,3*sign)},
                 sign<0?0.f:12.f,sign<0?6.f:0.f,6,6);
            face({at(3*sign,-6,3),at(3*sign,-6,-3),at(3*sign,0,-3),at(3*sign,0,3)},12,0,6,6);
        }
        face({at(-3,0,3),at(3,0,3),at(3,0,-3),at(-3,0,-3)},0,0,6,6);
    }
    void build(std::span<Point const> p,float startLight=1.f,float endLight=1.f,
               Lens const* observer=nullptr) {
        cable.clear();tip.clear();
        if(p.size()<2)return;
        auto tangent=[&](size_t i){
            Point d=sub(p[std::min(i+1,p.size()-1)],p[i?i-1:0]);
            return dot(d,d)<1.e-16?Point{0,-1,0}:scale(d,1./length(d));
        };
        first.turn(tangent(0));
        auto frame=first;
        auto prev=frame.section(p[0]);
        double distance=0;
        float light=startLight;
        for(size_t i=1;i<p.size();++i) {
            frame.turn(tangent(i));
            auto next=frame.section(p[i]);
            double span=length(sub(p[i],p[i-1]));
            if(!(span<=128.)) {cable.clear();first={};return;}
            float last=std::lerp(startLight,endLight,float(i)/float(p.size()-1));
            double start=0.,finish=span;
            // A front-facing spectator camera can intersect the middle of a
            // swing. Clip the tube in camera space, preserving its UV phase.
            if(observer && span>1.e-8) {
                constexpr double nearDepth=1.25;
                double a=observer->depth(p[i-1]),b=observer->depth(p[i]);
                if(a<nearDepth && b<nearDepth)finish=0.;
                else if(a<nearDepth)start=span*(nearDepth-a)/(b-a);
                else if(b<nearDepth)finish=span*(nearDepth-a)/(b-a);
            }
            if(span>1.e-8) {
                // Split at each repeat boundary so a clamped sampler tiles like Java.
                for(double s=start;s<finish;) {
                    double v=distance+s-std::floor(distance+s);
                    double e=std::min(finish,s+1.-v);
                    if(e<=s)break;
                    auto blend=[&](int j,double t){
                        auto point=add(prev[j],scale(sub(next[j],prev[j]),t/span));
                        if(!observer)return point;
                        auto mid=add(p[i-1],scale(sub(p[i],p[i-1]),t/span));
                        // Taper just before the observer plane to avoid a cut-off
                        // black rectangle when looking back along the cable.
                        double width=std::clamp((observer->depth(mid)-1.25)/1.25,0.,1.);
                        return add(mid,scale(sub(point,mid),width));
                    };
                    for(int j=0;j<4;++j) {
                        int k=(j+1)%4;
                        auto brightness=shade(add(sub(prev[j],p[i-1]),sub(prev[k],p[i-1])));
                        quad(cable,{blend(j,s),blend(k,s),blend(k,e),blend(j,e)},float(j)/4,float(v),
                             float(j+1)/4,float(v+e-s),brightness*std::lerp(light,last,float(s/span)),
                             brightness*std::lerp(light,last,float(e/span)));
                    }
                    s=e;
                }
                distance+=span;
            }
            prev=next;light=last;
        }
        if(observer && observer->depth(p.back())<1.25)return;
        auto tail=sub(p[p.size()-2],p.back());
        if(dot(tail,tail)>=1.e-12)hook(p.back(),scale(tail,1./length(tail)),endLight);
    }
};
} // namespace parcool::grapple
