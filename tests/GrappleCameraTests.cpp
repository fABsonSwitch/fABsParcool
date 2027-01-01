#include "../src/GrappleCamera.h"
#include <fstream>
#include <iostream>

int main(){
    std::ifstream input("build/motion/camera.txt");
    parcool::grapple::CameraMotion camera;
    for(int i=0;i<3072;++i){
        int phase;
        double x,z,px,pz,lx,lz;
        float t,fov,roll,expectedFov,expectedBank;
        if(!(input>>phase>>x>>z>>px>>pz>>lx>>lz>>t>>fov>>roll>>expectedFov>>expectedBank))return 2;
        if(i%3==0)camera.advance(phase<46,phase>=46 && phase<62,{x,1,z},{px,7,pz},{lx,0,lz});
        auto value=1.13f*camera.fovScale(t,fov);
        auto bank=3.5f+camera.rollDegrees(t,roll);
        if(!(std::abs(value-expectedFov)<1.e-6f && std::abs(bank-expectedBank)<2.e-6f)){
            std::cerr<<"Frame "<<i<<" fov "<<value<<" vs "<<expectedFov<<" bank "<<bank<<" vs "<<expectedBank<<"\n";
            return 1;
        }
    }
    if(camera.visible())return 3;
    std::cout<<"PASS 3072 ParCool camera samples including motion, bank, momentum, zero sliders and release\n";
}
