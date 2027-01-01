#pragma once

#include "GrapplePhysics.h"
#include <bit>
#include <cstdint>
#include <optional>

namespace parcool::zipline {
using grapple::Point;
using grapple::add;
using grapple::dot;
using grapple::scale;
using grapple::sub;

enum class Tension { Straight, Standard, Loose, VeryLoose };

// Cache the geometry once per pair of hooks. Parameters increase from the
// lower hook to the higher hook. Equal-height lines preserve placement order.
class Shape {
    Point start{}, delta{}, low{}, high{};
    double horizontal{}, vertex{}, coefficient{}, travel{}, distanceOffset{}, span{};
    float straightSlope{};
    bool curved{};

    static double invRoot(double x) noexcept {
        // Minecraft 1.21.1 Mth.fastInvSqrt(double) on straight lines.
        auto y=std::bit_cast<double>(6910469410427058090ULL-(std::bit_cast<std::uint64_t>(x)>>1));
        return y*(1.5-.5*x*y*y);
    }
    double arc(double x) const noexcept {
        x-=vertex*horizontal;
        double root=std::sqrt(1.+4.*travel*travel*x*x);
        return .5*(x*root+std::log(std::abs(2.*travel*x+root))/(2.*travel));
    }
    double project(Point p) const noexcept {
        auto v=sub(p,start);
        if(!curved)return dot(delta,v)/dot(delta,delta);
        return float((delta[0]*v[0]+delta[2]*v[2])/(horizontal*horizontal));
    }
    Point at(double t) const noexcept {
        auto offset=scale(delta,t);
        if(curved)offset[1]=coefficient*t*(t-2.*vertex);
        return add(start,offset);
    }
    Shape()=default;
public:
    static std::optional<Shape> create(Point a,Point b,Tension type) noexcept {
        if(a[1]>b[1])std::swap(a,b);
        Shape s;
        s.start=a;
        s.delta=sub(b,a);
        auto [x,y,z]=s.delta;
        double h=s.horizontal=std::hypot(x,z);
        // The item checks block positions. Iron hooks can move each endpoint
        // another 0.2 blocks from the centre before curve construction.
        if(!(h>=1.e-6 && h<=192.400001 && y>=0. && y<=97.400001))return {};
        double length=grapple::length(s.delta);
        s.curved=type!=Tension::Straight && (type!=Tension::Standard || y>=1.e-4);
        double bottom=a[1];
        if(s.curved) {
            double sag=type==Tension::Loose ? .35+.035*length :
                       type==Tension::VeryLoose ? .6+.06*length : 0.;
            s.vertex=y<.005 ? .5 : (std::sqrt(sag*(sag+y))-sag)/y;
            s.coefficient=std::abs(s.vertex-.5)<.005 ? 4.*sag : y/(1.-2.*s.vertex);
            // ParCool uses rise for distance integration even when the visual
            // curve has extra sag. Equal-height lines take the linear branch.
            s.travel=y/(h*h);
            s.span=h;
            if(s.travel>=.005) {
                s.distanceOffset=s.arc(0.);
                s.span=s.arc(h)-s.distanceOffset;
            }
            bottom=s.at(float(s.vertex))[1];
        } else {
            s.span=length;
            s.straightSlope=float(y*invRoot(x*x+z*z));
        }
        for(int i=0;i<3;++i) {
            s.low[i]=(std::min)(a[i],b[i])-1.;
            s.high[i]=(std::max)(a[i],b[i])+1.;
        }
        s.low[1]=bottom-1.;
        return s;
    }
    double length() const noexcept {return span;}
    Point horizontalDirection() const noexcept {return {delta[0]/horizontal,0.,delta[2]/horizontal};}
    Point position(float t) const noexcept {return at(t);}
    float parameter(Point point) const noexcept {return float(project(point));}
    float slope(float t) const noexcept {
        return curved ? float(2.*(t-vertex)*coefficient/horizontal) : straightSlope;
    }
    double advance(float t,float speed) const noexcept {
        if(!curved)return t+(speed*(1.f/std::sqrt(1.f+straightSlope*straightSlope)))/horizontal;
        if(travel<.005)return t+speed/horizontal;
        double x=t*horizontal;
        double goal=(arc(x)-distanceOffset)+speed;
        for(int i=0;i<20;++i) {
            double previous=x,rel=x-vertex*horizontal;
            x-=((arc(x)-distanceOffset)-goal)/std::sqrt(1.+4.*travel*travel*rel*rel);
            if(std::abs(x-previous)<.001)break;
        }
        return x/horizontal;
    }
    double distanceSquared(Point p,double weight) const noexcept {
        auto [x,y,z]=sub(at(project(p)),p);
        y*=weight;
        return x*x+z*z+y*y;
    }
    bool canGrab(Point feet,double standingHeight,double width,double verticalSpeed) const noexcept {
        Point p=add(feet,{0.,standingHeight*1.11,0.});
        for(int i=0;i<3;++i)if(p[i]<low[i] || p[i]>=high[i])return false;
        double weight=std::clamp(.7/(std::abs(verticalSpeed)+.7),.4,1.);
        return distanceSquared(p,weight)<width*width;
    }
    template<class Blocked> bool conflicts(Blocked&& blocked) const {
        int n=int(horizontal);
        for(int i=1;i<n-1;++i)if(blocked(position(float(i)/float(n)),.2))return true;
        return false;
    }
};

struct Ride {
    float t{};
    double speed{};
    float acceleration{};
    Point advance(Shape const& line,Point look,Point input,bool powered,bool inFluid,double gravity,double moveRatio) {
        double before=speed;
        auto axis=line.horizontalDirection();
        float incline=line.slope(t);
        speed*=inFluid?.8:.98;
        speed+=(powered?.04:0.)*dot(look,axis)+(std::min)(dot(input,axis)*.01*moveRatio,.08)
            -gravity*incline*(1.f/std::sqrt(incline*incline+1.f));
        acceleration=float(speed-before);
        t=float(line.advance(t,float(speed)));
        return line.position(t);
    }
};
} // namespace parcool::zipline
