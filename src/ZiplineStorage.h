#pragma once

#include "ZiplineConnections.h"
#include <set>
#include <sstream>
#include <locale>
#include <string_view>

namespace parcool::zipline {
inline constexpr std::size_t maxConnections=16384;
inline constexpr Cell normals[]={{},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}};
struct HookProbe {
    std::optional<Hook> hook;
    Cell face{};
    bool missing{};
    bool detached(Cell expected) const noexcept {
        return missing || (hook && hook->normal!=expected);
    }
};

// Missing orientation data is inconclusive. Keep existing connections until
// the host sees a real replacement or a confirmed change of iron hook face.
inline HookProbe probeHook(Cell c,std::string_view name,std::string_view face) {
    if(name.empty() || name=="minecraft:unknown" || name=="minecraft:info_update" ||
       name=="minecraft:info_update2")return {};
    bool wood=name=="parcool:wooden_zipline_hook";
    if(!wood && name!="parcool:iron_zipline_hook")return {{},{},true};
    constexpr std::string_view faces[]{"down","up","north","south","west","east"};
    for(int i=0;i<6;++i)if(face==faces[i])
        return {Hook{c,wood?Cell{}:normals[i+1]},normals[i+1]};
    if(wood)return {Hook{c,{}}};
    return {};
}
inline constexpr bool validCell(Cell p) {
    return p[0]>=-30000000 && p[0]<=30000000 && p[2]>=-30000000 && p[2]<=30000000
        && p[1]>=-32768 && p[1]<=32767;
}
inline std::string serialize(Connections const& world) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"PCZ1 "<<world.lines.size()<<'\n';
    auto endpoint=[&](Cell p,Cell n){
        out<<p[0]<<' '<<p[1]<<' '<<p[2]<<' '<<(std::find(std::begin(normals),std::end(normals),n)-normals)<<' ';
    };
    for(auto const& line:world.lines) {
        endpoint(line.first,line.firstNormal);
        endpoint(line.second,line.secondNormal);
        out<<int(line.tension)<<' '<<line.color<<'\n';
    }
    return out.str();
}

// Decode into a new graph. Leave unknown versions and incomplete saves untouched.
inline std::optional<Connections> deserialize(std::string bytes) {
    if(bytes.size()>maxConnections*112+64)return {};
    std::istringstream in(std::move(bytes));
    in.imbue(std::locale::classic());
    std::string version;
    std::size_t count{};
    if(!(in>>version>>count) || version!="PCZ1" || count>maxConnections)return {};
    Connections world;
    std::set<std::pair<Cell,Cell>> pairs;
    auto endpoint=[&](Hook& hook){
        int face{};
        auto& p=hook.cell;
        if(!(in>>p[0]>>p[1]>>p[2]>>face) || !validCell(p) || face<0 || face>6)return false;
        hook.normal=normals[face];
        return true;
    };
    for(std::size_t i=0;i<count;++i) {
        Hook a,b;
        int type{},color{};
        if(!endpoint(a) || !endpoint(b) || !(in>>type>>color) ||
           type<0 || type>3 || color<0 || color>0xffffff || a.cell==b.cell)return {};
        double dx=a.cell[0]-b.cell[0],dy=a.cell[1]-b.cell[1],dz=a.cell[2]-b.cell[2];
        if(dx*dx+dz*dz>36864. || dy*dy>dx*dx+dz*dz || std::abs(dy)>97.92)return {};
        if(!pairs.emplace(std::min(a.cell,b.cell),std::max(a.cell,b.cell)).second)return {};
        auto shape=Shape::create(a.point(),b.point(),Tension(type));
        if(!shape)return {};
        world.lines.push_back({a.cell,b.cell,Tension(type),std::uint32_t(color),*shape,a.normal,b.normal});
    }
    in>>std::ws;
    if(!in.eof())return {};
    return world;
}
}
