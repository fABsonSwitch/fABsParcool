#pragma once
#include "ZiplineStorage.h"
#include "ZiplineMesh.h"
#include <cstring>

namespace parcool::replay {
using grapple::Point;
using Bytes = std::vector<std::uint8_t>;
using View = std::span<std::uint8_t const>;
inline constexpr std::size_t limit=16384;

// Windows x64, v1. No disk paths, actor addresses, or simulation objects.
template<class T> void put(Bytes& out,T v) {
    static_assert(std::is_arithmetic_v<T>);
    auto n=out.size();
    out.resize(n+sizeof v);
    std::memcpy(out.data()+n,&v,sizeof v);
}
template<class T> bool take(View& data,T& v) {
    static_assert(std::is_arithmetic_v<T>);
    if(data.size()<sizeof v)return false;
    std::memcpy(&v,data.data(),sizeof v);
    data=data.subspan(sizeof v);
    return true;
}
struct Lines {
    int dimension{};
    std::vector<zipline::Mesh> lines;
};

// Reuse the save reader's endpoint, tension and length checks. Include
// power and per-segment light, which the world save normally recalculates.
inline Bytes encode(Lines const& frame) {
    Bytes out;
    put(out,frame.dimension);
    for(auto const& item:frame.lines){
        auto const& c=item.source;
        auto text=zipline::serialize(zipline::Connections{{c}});
        if(out.size()+3+text.size()+item.samples.size()>limit)break;
        put(out,std::uint16_t(text.size()));
        out.insert(out.end(),text.begin(),text.end());
        put(out,std::uint8_t(item.powered));
        for(std::size_t i=0;i<item.samples.size();++i){
            auto s=item.vertices[i*24+(i?6:0)].shade;
            put(out,std::uint8_t(std::round(std::clamp(s,0.f,1.f)*255)));
        }
    }
    return out;
}
inline std::optional<Lines> readLines(View data) {
    Lines out;
    if(data.size()>limit || !take(data,out.dimension))return {};
    while(!data.empty()){
        std::uint16_t size{};
        if(!take(data,size) || size>176 || data.size()<size)return {};
        auto text=std::string(reinterpret_cast<char const*>(data.data()),size);
        if(!text.starts_with("PCZ1 1\n"))return {};
        auto graph=zipline::deserialize(std::move(text));
        if(!graph || graph->lines.size()!=1)return {};
        data=data.subspan(size);
        std::uint8_t powered{};
        if(!take(data,powered) || powered>1)return {};
        auto& c=graph->lines.front();
        c.powered=bool(powered);
        if(!(c.shape.length()>0 && c.shape.length()<320))return {};
        auto n=std::max(2,int(std::ceil(c.shape.length())));
        if(data.size()<std::size_t(n))return {};
        auto& line=out.lines.emplace_back(c);
        for(int i=0;i<n;++i)line.light(i,data[i]/255.f);
        data=data.subspan(n);
    }
    return out;
}

// Two samples of the same cast bound one game tick. Seek and export
// can interpolate them without consulting a previous frame or actor.
struct Swing {
    int dimension{};
    float hand{},tip{};
    std::vector<Point> a,b;
};
inline Bytes encode(Swing const& s) {
    Bytes out;
    if(s.a.size()<2 || s.b.size()<2 || s.a.size()+s.b.size()>(limit-16)/24)return out;
    put(out,s.dimension);
    put(out,s.hand);
    put(out,s.tip);
    for(auto const* points:{&s.a,&s.b}){
        put(out,std::uint16_t(points->size()));
        for(auto p:*points)for(double x:p)put(out,x);
    }
    return out;
}
inline std::optional<Swing> readSwing(View data) {
    Swing s;
    if(data.size()>limit || !take(data,s.dimension) || !take(data,s.hand) || !take(data,s.tip)
        || !(s.hand>=0 && s.hand<=1 && s.tip>=0 && s.tip<=1))return {};
    for(auto* points:{&s.a,&s.b}){
        std::uint16_t count{};
        if(!take(data,count) || count<2 || count>data.size()/24)return {};
        points->resize(count);
        Point prev{};
        double length=0;
        for(auto& p:*points) {
            for(auto& x:p)if(!take(data,x) || !(std::abs(x)<31000000.))return {};
            if(&p!=points->data())length+=grapple::length(grapple::sub(p,prev));
            if(length>512.)return {};
            prev=p;
        }
    }
    if(!data.empty() || grapple::length(grapple::sub(s.a.front(),s.b.front()))>64)return {};
    return s;
}
inline void interpolate(Swing const& s,float alpha,std::vector<Point>& result) {
    auto n=std::max(s.a.size(),s.b.size());
    result.resize(n);
    for(std::size_t i=0;i<n;++i){
        auto at=[&](auto const& p){
            auto k=double(i)*(p.size()-1)/(n-1);
            auto j=std::size_t(k);
            return grapple::add(p[j],grapple::scale(grapple::sub(p[std::min(j+1,p.size()-1)],p[j]),k-j));
        };
        auto a=at(s.a), b=at(s.b);
        result[i]=grapple::add(a,grapple::scale(grapple::sub(b,a),alpha));
    }
}

// Recordings start the rope at the shoulder. Seen through the caster's own
// eyes it starts at the held hook, as in live play, and still ends at the grip.
inline bool holdInView(std::vector<Point>& path,Point eye,Point hand) {
    if(path.size()<2 || !(grapple::length(grapple::sub(path.front(),eye))<1.))return false;
    auto shift=grapple::sub(hand,path.front());
    for(std::size_t i=0;i<path.size();++i)
        path[i]=grapple::add(path[i],grapple::scale(shift,1.-double(i)/double(path.size()-1)));
    return true;
}
}
