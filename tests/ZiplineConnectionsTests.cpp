#include "../src/ZiplineStorage.h"
#include "../src/ZiplineMesh.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace parcool::zipline;

int main() {
    // The item's dye wins over our old tag, and black is a real colour.
    assert(ropeColor({},undyedRope)==0x4c7fe6 && ropeColor({},0xff00cc)==0xff00cc);
    assert(ropeColor(0xb02e26,0xff00cc)==0xb02e26 && ropeColor(0,0xff00cc)==0);
    assert(ropeColor(0xffb02e26,undyedRope)==0xb02e26);
    Connections world;
    Rope rope;
    Hook a{{0,80,0},{1,0,0}}, b{{192,80,0},{-1,0,0}}, c{{30,86,10}};
    for(auto name:{"","minecraft:unknown","minecraft:info_update","minecraft:info_update2"}) {
        auto probe=probeHook(a.cell,name,{});
        assert(!probe.hook && !probe.detached(a.normal));
    }
    for(auto name:{"minecraft:air","minecraft:stone"})assert(probeHook(a.cell,name,{}).detached(a.normal));
    for(auto face:{"","unsupported"}) {
        auto iron=probeHook(a.cell,"parcool:iron_zipline_hook",face);
        auto wood=probeHook(c.cell,"parcool:wooden_zipline_hook",face);
        assert(!iron.hook && !iron.detached(a.normal));
        assert(wood.hook && !wood.detached({}) && wood.face==Cell{} && wood.hook->point()==c.point());
    }
    int side=0;
    for(auto face:{"down","up","north","south","west","east"}) {
        auto normal=normals[++side];
        auto iron=probeHook(a.cell,"parcool:iron_zipline_hook",face);
        auto wood=probeHook(c.cell,"parcool:wooden_zipline_hook",face);
        assert(iron.hook && iron.face==normal && !iron.detached(normal) && iron.detached({}));
        assert(wood.hook && wood.face==normal && !wood.detached({}) && wood.detached(normal));
        assert(iron.detached(a.normal)==(normal!=a.normal));
    }
    bool missing=false, obstruction=false;
    int samples=0;
    auto use=[&](std::optional<Hook> next,bool crouch=false) {
        return world.use(rope,next,crouch,[&](Cell p)->std::optional<Hook> {
            if(missing)return {};
            assert(p==a.cell || p==b.cell || p==c.cell);
            return p==a.cell?a:p==b.cell?b:c;
        },[&](Point,double radius){assert(radius==.2);++samples;return obstruction;});
    };
    assert(use({})==Result::Pass);
    for(auto tension:{Tension::Loose,Tension::VeryLoose,Tension::Straight,Tension::Standard}) {
        assert(use({},true)==Result::TensionChanged && rope.tension==tension);
    }
    assert(use(a,true)==Result::Selected);
    assert(use(a)==Result::Pass && rope.anchor==a.cell);
    assert(use(Hook{{192,80,1}})==Result::TooFar);
    assert(use(Hook{{std::numeric_limits<int>::min(),80,0}})==Result::TooFar);
    assert(use(Hook{{0,81,0}})==Result::TooSteep);
    assert(use(Hook{{96,177,0}})==Result::TooSteep);
    assert(use(Hook{{110,178,0}})==Result::TooSteep);
    assert(samples==0 && rope.anchor==a.cell);
    obstruction=true;
    assert(use(b)==Result::Obstructed && rope.anchor==a.cell && samples==1);
    obstruction=false;
    assert(use(b)==Result::Connected && !rope.anchor && samples==191);
    assert(std::abs(world.lines.at(0).shape.length()-192.4)<1e-9);
    assert(use(b)==Result::Selected);
    assert(use(a)==Result::Duplicate && rope.anchor==b.cell);
    assert(use({},true)==Result::Reset && !rope.anchor);
    assert(use(a)==Result::Selected);
    missing=true;
    assert(use(c)==Result::Missing && !rope.anchor);
    missing=false;
    assert(use({},true)==Result::TensionChanged);
    rope.color=0xff00cc;
    assert(use(a)==Result::Selected && use(c)==Result::Connected);
    assert(use(b)==Result::Selected && use(c)==Result::Connected);
    assert(world.lines.size()==3 && world.lines[1].tension==Tension::Loose);
    auto saved=serialize(world);
    auto loaded=deserialize(saved);
    assert(loaded && loaded->lines[0].color==undyedRope && loaded->lines[1].color==0xff00cc);
    assert(loaded && serialize(*loaded)==saved);
    for(std::size_t i=0;i<3;++i) {
        auto const& restored=loaded->lines[i];
        auto const& original=world.lines[i];
        for(float t:{0.f,.1f,.5f,.9f,1.f})
            assert(restored.shape.position(t)==original.shape.position(t));
    }
    assert(!deserialize(saved+"garbage"));
    assert(!deserialize(saved.substr(0,saved.size()/2)));
    for(auto bad:{"PCZ2 0","PCZ1 16385","PCZ1 1 0 0 0 7 1 0 0 0 1 0",
                  "PCZ1 1 0 0 0 0 193 0 0 0 1 0","PCZ1 1 0 0 0 0 0 2 0 0 0 0",
                  "PCZ1 1 0 0 0 0 2 0 0 0 4 0","PCZ1 1 0 0 0 0 1 0 0 0 0 -1",
                  "PCZ1 2 0 0 0 0 2 0 0 0 1 0 2 0 0 0 0 0 0 0 1 0"})
        assert(!deserialize(bad));
    assert(deserialize(serialize(Connections{}))->lines.empty());
    std::puts("Zipline storage round-trip, shape reconstruction and corrupt input checks passed.");
    for(auto line:loaded->lines) {
        for(bool power:{false,true}) {
            line.powered=power;
            Mesh mesh(line);
            auto count=std::size_t(std::max(2.,std::ceil(line.shape.length())));
            assert(mesh.vertices.size()==count*24+12 && mesh.samples.size()==count);
            for(std::size_t j=0;j<count;++j) {
                mesh.light(j,.25f);
                auto t=float(j)/float(count);
                auto ring=section(line.shape,t);
                for(auto v:ring)
                    assert(std::abs(parcool::grapple::length(sub(v,line.shape.position(t)))-.09375)<1.e-6);
            }
            for(auto const& v:mesh.vertices) {
                assert(v.u>=0 && v.u<=1 && v.v>=(power?.5f:0.f) && v.v<=(power?1.f:.5f));
                assert(v.shade==(power?1.f:.25f));
            }
        }
    }
    std::puts("Cable radius, segment counts, caps, powered UVs and light ranges passed.");
    auto drops=world.detach(a.cell);
    assert(drops.size()==2 && drops[0].color==5013478 && drops[1].color==rope.color);
    assert(drops[1].tension==Tension::Standard && !drops[1].anchor);
    assert(world.detach(a.cell).empty() && world.lines.size()==1);
    assert(world.detach(c.cell).size()==1 && world.lines.empty());
    assert(use(a)==Result::Selected && use(Hook{{97,177,0}})==Result::Connected);
    std::puts("Rope selection, limits, iron offsets, obstacles, reverse duplicates and multicut passed.");
}
