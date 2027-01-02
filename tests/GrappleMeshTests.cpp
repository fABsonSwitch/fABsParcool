#include "../src/GrappleMesh.h"
#include <cassert>
#include <cstdio>

using namespace parcool::grapple;
int main(){
    Point zero{},forward{0,0,1},up{0,1,0};
    assert(faceNormal(zero,up,forward)[0]==1.);
    assert(faceNormal(zero,zero,forward)==up);
    assert(faceNormal(zero,scale(forward,1.e-4),scale(up,1.e-4))[0]<-.999);
    assert(length(sub(handOrigin(zero,forward,up),{-.3,-.28,.45}))<1.e-8);
    assert(length(sub(shoulderOrigin(zero,forward),{-.22,1.4,.1}))<1.e-8);
    RopeMotion motion;
    for(int i=0;i<120;++i){
        motion.update({.25,1.,.2},up);
        assert(length(motion.offset)<=.08000001 && motion.offset[1]==0.);
    }
    RopeMesh mesh;
    std::array<Point,3> path{zero,scale(forward,.6),scale(forward,1.2)};
    mesh.build(path,.5f,1.f);
    assert(mesh.cable.size()==72 && mesh.tip.size()==66);
    assert(std::abs(mesh.cable[0].pos[0]+.04)<1.e-7);
    assert(std::abs(mesh.cable[0].pos[1]+.04)<1.e-7);
    assert(mesh.cable[26].v==1.f && mesh.cable[48].v==0.f);
    assert(std::abs(mesh.tip.front().pos[2]-.7)<1.e-7);
    Lens camera{zero,forward};
    Point right{-1,0,0};
    auto center=camera.project({0,0,4},right,up,1.,1.);
    auto assisted=camera.project({-1,1,4},right,up,1.,1.);
    assert(center[0]==.5f && center[1]==.5f && assisted[0]==.625f && assisted[1]==.375f);
    assert(camera.project({0,0,-4},right,up,1.,1.)[0]<0);
    path={scale(forward,3),scale(forward,-1),scale(forward,4)};
    mesh.build(path,1,1,&camera);
    assert(!mesh.cable.empty() && !mesh.tip.empty());
    for(auto const& v:mesh.cable)assert(v.pos[2]>=1.25-1.e-8);
    path={zero,forward,zero};
    mesh.build(path,1,1,&camera);
    assert(mesh.cable.empty() && mesh.tip.empty());
    mesh.first={};
    for(int i=-500;i<=500;++i){
        auto dir=unit({0.,1.,i*.01});
        path={zero,scale(dir,.55),add(dir,{.01,0,0})};
        auto last=mesh.first.side;
        mesh.build(path);
        assert(i==-500 || dot(last,mesh.first.side)>.999);
        for(auto const* batch:{&mesh.cable,&mesh.tip}){
            assert(batch->size()%3==0);
            for(std::size_t k=0;k<batch->size();k+=3){
                auto n=faceNormal((*batch)[k].pos,(*batch)[k+1].pos,(*batch)[k+2].pos);
                assert(std::abs(dot(n,n)-1.)<1.e-8);
            }
        }
        for(auto const& v:mesh.cable) {
            assert(std::isfinite(dot(v.pos,v.pos)));
            assert(0<=v.v && v.v<=1 && 0<=v.u && v.u<=1);
            assert(v.shade>0 && v.shade<=1);
        }
    }
    path={zero,zero,zero};
    mesh.build(path);
    assert(mesh.cable.empty() && mesh.tip.empty());
    std::puts("Rope origins, damping, texture seams, shaft, 1001 vertical transitions and zero-length span passed");
}
