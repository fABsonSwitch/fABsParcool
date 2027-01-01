#include "../src/ZiplineShape.h"
#include <cassert>
#include <cstdio>
#include <fstream>

using namespace parcool::zipline;
int main() {
    std::ifstream file("build/motion/zipline.txt");
    assert(file);
    for(int row=0;row<4096;++row) {
        Point b,p,mid;
        int kind,grab,blocked;
        double vy,length,advanced,distance;
        float t,speed,slope,parameter;
        assert(file>>kind>>b[0]>>b[1]>>b[2]>>t>>speed>>p[0]>>p[1]>>p[2]>>vy
            >>mid[0]>>mid[1]>>mid[2]>>length>>slope>>parameter>>advanced>>distance>>grab>>blocked);
        assert(kind==row/1024);
        auto s=Shape::create({-20.,65.,11.},b,Tension(kind));
        assert(s);
        auto check=[row](double got,double target,int line) {
            if(std::abs(got-target)<1.e-9)return;
            std::fprintf(stderr,"row %d line %d: %.14g expected %.14g\n",row,line,got,target);
            std::abort();
        };
        for(int i=0;i<3;++i)check(s->position(t)[i],mid[i],__LINE__);
        check(s->length(),length,__LINE__);
        check(s->slope(t),slope,__LINE__);
        check(s->parameter(p),parameter,__LINE__);
        check(s->advance(t,speed),advanced,__LINE__);
        check(s->distanceSquared(p,std::clamp(.7/(.7+std::abs(vy)),.4,1.)),distance,__LINE__);
        check(s->canGrab(sub(p,{0.,1.8*1.11,0.}),1.8,.6,vy),grab,__LINE__);
        check(s->conflicts([p](Point center,double radius){
            for(int i=0;i<3;++i) {
                double cell=std::floor(p[i]);
                if(cell>=center[i]+radius || cell+1.<=center[i]-radius)return false;
            }
            return true;
        }),blocked,__LINE__);
    }
    assert(!Shape::create({},{0.,10.,0.},Tension::Standard));
    assert(!Shape::create({},{193.,0.,0.},Tension::Straight));
    assert(!Shape::create({},{5.,98.,0.},Tension::Loose));
    auto flat=Shape::create({},{10.,0.,0.},Tension::Standard);
    assert(flat);
    Point forward{1.,0.,0.};
    Ride rider{.5f,0.};
    rider.advance(*flat,forward,forward,true,false,.08,1.);
    assert(std::abs(rider.speed-.05)<1.e-9 && std::abs(rider.t-.505)<1.e-6);
    rider.advance(*flat,forward,{},false,true,.08,1.);
    assert(std::abs(rider.speed-.04)<1.e-9 && std::abs(rider.acceleration+.01)<1.e-6);
    auto steep=Shape::create({},{10.,10.,0.},Tension::Straight);
    assert(steep);
    rider.advance(*steep,forward,{},false,false,.08,1.);
    assert(rider.speed<0.);
    std::puts("4096 ParCool cable samples matched. Bounds, powered motion, drag and downhill reversal passed.");
}
