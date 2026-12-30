#pragma once

#include "GrappleTarget.h"

#include <vector>

namespace parcool::grapple {

struct Hinge {
    Point start{}, axis{}, outward{};
    double span{}, parameter{};

    Point at(double t) const { return add(start,scale(axis,t)); }
    Point position() const { return at(parameter); }
    double path(double t,Point from,Point to) const {
        auto p=at(t);
        return length(sub(from,p))+length(sub(p,to));
    }

    // Minimize the two segments of rope meeting on this edge. Use the same
    // number of subdivisions and tie direction as RopeState.solveContact.
    void solve(Point from,Point to) {
        double lo=0.,hi=span;
        for (int i=0;i<18;++i) {
            double part=(hi-lo)/3.;
            double a=lo+part,b=hi-part;
            if (path(a,from,to)<path(b,from,to)) hi=b;
            else lo=a;
        }
        parameter=(lo+hi)*.5;
    }

    static Hinge edge(obstacle::Box const& box,int axisIndex,int first,int second) {
        int a=(axisIndex+1)%3,b=(axisIndex+2)%3;
        Hinge result{};
        result.start=box.min;
        result.start[a]=first ? box.max[a] : box.min[a];
        result.start[b]=second ? box.max[b] : box.min[b];
        result.axis[axisIndex]=1.;
        result.span=box.max[axisIndex]-box.min[axisIndex];
        result.outward[a]=first ? 1. : -1.;
        result.outward[b]=second ? 1. : -1.;
        result.outward=unit(result.outward);
        result.start=add(result.start,scale(result.outward,.13));
        return result;
    }
};

struct Rope {
    Point anchor{}, pivot{};
    double total{}, wrapped{};
    std::vector<Hinge> contacts;

    double freeLength() const { return std::max(.6,total-wrapped); }
    void setFree(double d) { total=wrapped+std::max(.6,d); }
    Point before(std::size_t i) const { return i ? contacts[i-1].position() : anchor; }
    Point last() const { return before(contacts.size()); }

    void refresh() {
        wrapped=0.;
        pivot=anchor;
        for (auto const& contact:contacts) {
            auto pos=contact.position();
            wrapped+=length(sub(pivot,pos));
            pivot=pos;
        }
    }
};

// Blocks supplies the first collider, the bounds of a collided block and
// overlap tests in world space. Contact history belongs to the shot, so
// destroying the transient world query object cannot drop a rope bend.
template<class Blocks>
class Geometry {
    Blocks& blocks;

    bool free(Point p) {
        constexpr Point radius{.01,.01,.01};
        return blocks.empty(obstacle::Box{sub(p,radius),add(p,radius)});
    }
    bool supported(Point p,Point outward) {
        return !free(sub(p,scale(outward,.28)));
    }
    bool grow(Hinge& h,bool low) {
        if (h.span>=24.) return false;
        auto next=h.at(low ? -.5 : h.span+.5);
        if (!free(next) || !supported(next,h.outward)) return false;
        if (low) h.start=sub(h.start,h.axis);
        h.span+=1.;
        return true;
    }
    void slide(Rope& rope,Point end) {
        for (int pass=0;pass<2;++pass) {
            for (std::size_t i=0;i<rope.contacts.size();++i) {
                auto& h=rope.contacts[i];
                auto from=rope.before(i);
                auto to=i+1<rope.contacts.size() ? rope.contacts[i+1].position() : end;
                h.solve(from,to);
                for (int n=0;n<6;++n) {
                    bool low=h.parameter<=.001;
                    if (!low && h.parameter<h.span-.001) break;
                    if (!grow(h,low)) break;
                    h.solve(from,to);
                }
            }
        }
    }

    void release(Rope& rope,Point to,bool taut) {
        if (rope.contacts.empty()) return;
        auto const& h=rope.contacts.back();
        auto from=rope.before(rope.contacts.size()-1);
        if (!clear(from,to)) return;
        auto a=sub(from,h.position()),b=sub(to,h.position());
        if (taut && dot(a,a)>1.e-4 && dot(b,b)>1.e-4 &&
            dot(add(unit(a),unit(b)),h.outward)>.35) return;
        rope.contacts.pop_back();
    }

    bool wrap(Rope& rope,Point to) {
        auto from=rope.last();
        auto span=sub(to,from);
        if (dot(span,span)<1.e-4) return false;
        auto hit=blocks(from,to);
        if (!hit) return false;
        auto bounds=blocks.bounds(hit->block);
        if (!bounds || !bounds->valid()) return false;

        // Prefer a completely visible path. When two corners are needed,
        // the first bend must reduce the remaining distance by 0.3 blocks.
        std::optional<Hinge> full,partial;
        double best=std::numeric_limits<double>::max(),fallback=best;
        double direct=length(span);
        for (int axis=0;axis<3;++axis) {
            for (int a=0;a<2;++a) for (int b=0;b<2;++b) {
                auto h=Hinge::edge(*bounds,axis,a,b);
                if (h.span<1.e-4) continue;
                h.solve(from,to);
                auto cost=h.path(h.parameter,from,to);
                if (cost>=best) continue;
                auto p=h.position(),segment=sub(p,from);
                if (dot(segment,segment)<.09 || !free(p) || !clear(from,p)) continue;
                if (clear(p,to)) {
                    best=cost;
                    full=h;
                } else if (cost<fallback && length(sub(p,to))<direct-.3) {
                    fallback=cost;
                    partial=h;
                }
            }
        }
        if (!full && !partial) return false;
        rope.contacts.push_back(full ? *full : *partial);
        return true;
    }

public:
    explicit Geometry(Blocks& world) : blocks(world) {}
    std::optional<Hit> operator()(Point from,Point to) { return blocks(from,to); }

    bool clear(Point from,Point to) {
        auto span=sub(to,from);
        double d=length(span);
        if (d<=.06) return true;
        auto trim=scale(scale(span,1./d),.03);
        return !blocks(add(from,trim),sub(to,trim));
    }

    void update(Rope& rope,Point end,Rules const& cfg,bool first) {
        std::erase_if(rope.contacts,[&](Hinge const& h){return !supported(h.position(),h.outward);});
        slide(rope,end);
        // Java uses the last refresh's wrapped length to test tautness.
        bool taut=rope.freeLength()-length(sub(rope.last(),end))<.25;
        if (first) release(rope,end,taut);
        if (cfg.allowWrapping && taut) {
            int count=0;
            while (int(rope.contacts.size())<cfg.maxBends && count<6 && wrap(rope,end)) ++count;
            if (count) slide(rope,end);
        }
        rope.refresh();
        rope.total=std::max(rope.total,rope.wrapped+std::max(2.5,length(sub(rope.pivot,end))));
    }
};
} // namespace parcool::grapple
