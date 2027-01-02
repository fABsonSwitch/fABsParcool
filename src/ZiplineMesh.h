#pragma once

#include "ZiplineConnections.h"
#include "GrappleMesh.h"

namespace parcool::zipline {
using Ring = grapple::RopeMesh::Ring;

// ZiplineHookRenderer builds one rectangular section per block of travel.
// The side vector stays horizontal, even when the cable changes slope.
inline Ring section(Shape const& shape,float t) {
    auto axis=shape.horizontalDirection(),p=shape.position(t);
    auto slope=shape.slope(t);
    constexpr double half=.09375/1.4142135;
    auto up=scale(Point{-axis[0]*slope,1.,-axis[2]*slope},half/std::sqrt(1.f+slope*slope));
    auto side=scale(Point{axis[2],0.,-axis[0]},half);
    return {add(add(p,up),side),sub(add(p,up),side),sub(sub(p,up),side),add(sub(p,up),side)};
}

struct Mesh {
    std::vector<grapple::RopeVertex> vertices;
    std::vector<Point> samples;
    std::uint32_t color;
    bool powered;

    Cable source;
    explicit Mesh(Cable const& line):color(line.color),powered(line.powered),source(line) {
        auto const& shape=line.shape;
        int count=std::max(2,int(std::ceil(shape.length())));
        vertices.reserve(count*24+12);
        samples.reserve(count);
        auto last=section(shape,0);
        float offset=powered?.5f:0.f;
        for(int i=0;i<count;++i) {
            auto next=section(shape,float(i+1)/count);
            samples.push_back(scale(add(add(last[0],last[2]),add(next[0],next[2])),.25));
            for(int j=0;j<4;++j) {
                int k=(j+1)%4;
                float v=offset+j*.125f;
                face({last[j],last[k],next[k],next[j]},0.f,1.f,v,v+.125f);
            }
            if(i==0)face({last[3],last[2],last[1],last[0]},0.f,.0625f,offset,offset+.125f);
            if(i==count-1)face(next,.9375f,1.f,offset,offset+.125f);
            last=next;
        }
    }
    void face(Ring const& r,float start,float end,float v,float next) {
        grapple::RopeVertex q[]={{r[0],start,v,1},{r[1],start,next,1},{r[2],end,next,1},{r[3],end,v,1}};
        for(int i:{0,1,2,0,2,3})vertices.push_back(q[i]);
    }
    void light(std::size_t segment,float brightness) {
        if(powered || segment>=samples.size())return;
        auto begin=segment*24+(segment?6:0);
        auto end=begin+24+(segment==0 || segment+1==samples.size()?6:0);
        for(auto i=begin;i<end;++i)vertices[i].shade=brightness;
    }
};
}
