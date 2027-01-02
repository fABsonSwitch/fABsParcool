#pragma once

#include "ZiplineShape.h"
#include <vector>

namespace parcool::zipline {
using Cell = std::array<int,3>;

// A missing sample (chunk boundary or circuit graph update) cannot prove
// power was lost. A positive reading at either endpoint is sufficient.
struct Supply {
    bool known=true,live=false;
    void sample(std::optional<bool> value){
        known=known && value.has_value();
        live=live || value.value_or(false);
    }
    bool resolve(bool prior) const {return live || (!known && prior);}
};

struct Hook {
    Cell cell{};
    // Zero for wood, outward placement normal for iron.
    Cell normal{};
    Point point() const noexcept {
        Point p{};
        for(int i=0;i<3;++i)p[i]=cell[i]+.5-.2*normal[i];
        return p;
    }
};

inline constexpr std::uint32_t undyedRope=5013478;
struct Rope {
    std::optional<Cell> anchor;
    Tension tension{Tension::Standard};
    std::uint32_t color{undyedRope};
};
// The item's own dye wins. Ropes from older versions only have our tag.
inline constexpr std::uint32_t ropeColor(std::optional<std::uint32_t> dye,int stored) noexcept {
    return (dye?*dye:std::uint32_t(stored))&0xffffff;
}

struct Cable {
    Cell first,second;
    Tension tension;
    std::uint32_t color;
    Shape shape;
    Cell firstNormal{},secondNormal{};
    bool powered{};
    bool touches(Cell p) const noexcept { return first==p || second==p; }
};

enum class Result { Pass, Selected, Reset, TensionChanged, TooFar, TooSteep, Missing, Obstructed, Duplicate, Connected };

// Each dimension owns its own connections. The caller owns the rope stack and
// consumes one only on Connected. The server re-reads the first hook on use.
struct Connections {
    std::vector<Cable> lines;

    template<class Lookup,class Blocked>
    Result use(Rope& rope, std::optional<Hook> target, bool secondary, Lookup&& lookup, Blocked&& blocked) {
        if(!target) {
            if(!secondary)return Result::Pass;
            if(rope.anchor) {
                rope.anchor.reset();
                return Result::Reset;
            }
            rope.tension=Tension((int(rope.tension)+1)%4);
            return Result::TensionChanged;
        }
        Cell b=target->cell;
        if(!rope.anchor) {
            rope.anchor=b;
            return Result::Selected;
        }
        Cell a=*rope.anchor;
        if(a==b)return Result::Pass;
        double x=double(a[0])-b[0],z=double(a[2])-b[2],rise=std::abs(double(a[1])-b[1]);
        double horizontal2=x*x+z*z;
        if(horizontal2>36864.)return Result::TooFar;
        if(rise*rise>horizontal2 || rise>97.92)return Result::TooSteep;
        auto hook=lookup(a);
        if(!hook || hook->cell!=a) {
            rope.anchor.reset();
            return Result::Missing;
        }
        auto shape=Shape::create(hook->point(),target->point(),rope.tension);
        if(!shape || shape->conflicts(blocked))return Result::Obstructed;
        for(auto const& link:lines)
            if(link.touches(a) && link.touches(b))return Result::Duplicate;
        lines.push_back({a,b,rope.tension,rope.color,*shape,hook->normal,target->normal});
        rope.anchor.reset();
        return Result::Connected;
    }

    // Shears cost one durability per nonempty operation. ZiplineRopeItem.from
    // transfers only the colour of each removed line to its dropped item.
    std::vector<Rope> detach(Cell p) {
        std::vector<Rope> drops;
        for(auto const& link:lines)
            if(link.touches(p))drops.push_back({{},Tension::Standard,link.color});
        std::erase_if(lines,[p](Cable const& link){return link.touches(p);});
        return drops;
    }
};
} // namespace parcool::zipline
