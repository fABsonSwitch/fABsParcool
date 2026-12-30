#include "../src/PoseJumps.h"
#ifdef PARCOOL_POSE_REFERENCE
#include "../build/pose/PoseData.h"
#endif
#include <cstdio>
#include <cstdlib>
using namespace parcool::pose;
static int n{};
static void check(bool match,int line){
    if (!match) {std::printf("Bar pose failed on line %d\n",line);std::exit(1);}
    ++n;
}
#define CHECK(...) check((__VA_ARGS__),__LINE__)
int main(){
    using Axis=parcool::HangDown::Axis;
    JumpClips clips{};
#ifdef PARCOOL_POSE_REFERENCE
    clips[unsigned(Jump::Bar)]=data::hang_down_along_bar;
    clips[unsigned(Jump::BarAcross)]=data::hang_down_orthogonal;
    clips[unsigned(Jump::BarForward)]=data::back_flip;
    clips[unsigned(Jump::BarBackward)]=data::front_flip;
#else
    Clip mock{};
    for(auto& clip:clips)clip=mock;
#endif
    for(auto axis:{Axis::X,Axis::Z})for(float sign:{-1.f,1.f}){
        JumpStack stack;
        parcool::render::Jumps input{};
        input.barAxis=axis;
        input.ledgeLook=axis==Axis::X ? 0.f:90.f;
        input.movementSpeed=.1f;
        input.ledgeDx=.1f*sign;
        for(int i=0;i<36;++i){
            input.tickTime=float(i);
            input.oldAngle=input.angle;
            input.angle=std::sin(i*.2f);
            input.angularSpeed=sign*.21f;
            stack.step(false,input,0);
            CHECK(stack.count==1 && stack.tracks[0].action==Jump::Bar);
            CHECK(stack.bar.weight==1.f);
            auto sample=stack.compose({},clips,{.partial=.5f});
            CHECK(i<4 || sample.blend==1.f);
            for(auto const& p:sample.parts){
                auto q=p.rotation;
                CHECK(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1)<1.e-4f);
                CHECK(std::isfinite(p.translation.y));
            }
        }
        input.barAxis=Axis::None;
        input.barJump=true;
        stack.step(false,input,0);
        CHECK(stack.count==2);
        CHECK(stack.tracks[1].action==(sign>0?Jump::BarForward:Jump::BarBackward));
        input.barJump=false;
        for(int i=1;i<17;++i){
            stack.step(false,input,0);
            CHECK(stack.count==unsigned(i<7)+unsigned(i<(sign>0?16:14)));
        }
    }
    JumpStack pole;
    parcool::render::Jumps movement{.dy=.12f,.pole={1,0}};
    pole.step(false,movement,0);
    CHECK(pole.count==1 && pole.tracks[0].action==Jump::Pole);
    CHECK(std::abs(pole.tracks[0].facing+90)<.001f);
    for(int i=0;i<10;++i)pole.step(false,movement,0);
    CHECK(std::abs(pole.tracks[0].current-4.56f)<.001f);
    movement.dy=-.12f;
    for(int i=0;i<10;++i)pole.step(false,movement,0);
    CHECK(std::abs(pole.tracks[0].current)<.001f);
    for(int i=0;i<5;++i)pole.step(false,{},0);
    CHECK(!pole.count);
#ifdef PARCOOL_POSE_REFERENCE
    clips[unsigned(Jump::Descent)]=data::slide_down_front;
    clips[unsigned(Jump::DescentSide)]=data::slide_down_side;
    clips[unsigned(Jump::HangBack)]=data::hang_back_to_wall;
#endif
    JumpStack slide;
    parcool::render::Jumps down{.dy=-.2f,.slideDown={0,1}};
    for(int i=0;i<48;++i){
        down.ledgeLook=45.f*float(i/6);
        slide.step(false,down,0);
        CHECK(slide.count==1 && slide.tracks[0].action==Jump::Descent);
        if(i==1){
            CHECK(std::abs(slide.tracks[0].current-.9f)<1.e-5f);
            CHECK(std::abs(slide.slide.side.current-.7f)<1.e-5f);
        }
        if(i==26)CHECK(slide.slide.now.back>.99f);
        auto sample=slide.compose({},clips,{.partial=.75f});
        for(auto const& p:sample.parts){
            auto q=p.rotation;
            CHECK(std::abs(q.w*q.w+q.x*q.x+q.y*q.y+q.z*q.z-1)<1.e-4f);
        }
    }
    for(int i=0;i<5;++i)slide.step(true,{},0);
    CHECK(!slide.count);
    std::printf("PASS %d bar, pole and wall slide pose checks\n",n);
}
