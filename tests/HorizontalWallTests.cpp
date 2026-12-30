#include "../src/HorizontalWall.h"
#include "../src/PoseJumps.h"
#include <cstdio>
#include <cstdlib>

using namespace parcool;
int checks{};
#define REQUIRE(expr) do { ++checks; if (!(expr)) { std::printf("Failed line %d\n", __LINE__); std::exit(1); } } while (false)
bool near(double a,double b){return std::abs(a-b)<1.e-6;}

struct Test {
    Input input;
    Motion motion;
    HorizontalWall action;
    SuperSprint sprint{true};
    Wall::Frame frame{};
    int samples{};
    Test(){
        frame.direction={-1,0};
        frame.velocity={.1,-.2,.25};
    }
    bool tick(bool held=true, bool leave=false, bool allow=true){
        action.step(input,motion,sprint,held,leave,allow,[this]{++samples;return frame;});
        return action.doing;
    }
};

int main(int argc, char** argv){
    Test t;
    REQUIRE(!t.tick() && !t.tick() && t.samples==0);
    REQUIRE(t.tick() && !t.action.mirrored && near(t.action.yaw,0));
    REQUIRE(t.motion.stamina==1997 && t.action.doingTick==0);
    // At jump tick 3 the client can still be rising at .248 while the
    // integrated host has already advanced to .165.
    REQUIRE(near(t.action.effect.vertical(.165),.165));
    REQUIRE(near(t.action.effect.vertical(-.078),0));
    REQUIRE(near(t.action.x,.0375) && near(t.action.z,.25) && near(t.action.y,0));
    for(int i=1;i<=44;++i){
        t.frame.velocity[1]=(i==2 || i==20)?.3:-.2;
        REQUIRE(t.tick() && t.action.doingTick==i);
        REQUIRE(near(t.action.y,i==2?.3:i<=20?0:i>=40?-.2:-.01*(i-20)));
    }
    REQUIRE(t.motion.stamina==2000-45*3);
    t.frame.yaw=60;
    REQUIRE(t.tick());
    t.frame.direction={1,0};
    REQUIRE(!t.tick());
    t.frame.yaw=0;
    REQUIRE(!t.tick() && !t.tick() && t.tick() && t.action.mirrored);
    REQUIRE(near(t.action.x,.1625) && near(t.action.yaw,0));
    REQUIRE(!t.tick(false));
    t.frame.yaw=45;
    REQUIRE(!t.tick() && !t.tick() && !t.tick());
    t.frame.yaw=44;
    t.frame.friction=.98f;
    REQUIRE(t.tick() && near(t.action.y,-.2));
    t.frame.friction=.9f;
    REQUIRE(t.tick() && near(t.action.y,0));
    t.frame.direction={};
    REQUIRE(!t.tick());
    Test gates;
    gates.input.onGround=true;
    for (int i=0;i<4;++i) REQUIRE(!gates.tick());
    gates.input.onGround=false;
    gates.input.flying=true;
    REQUIRE(!gates.tick());
    gates.input.flying=false;
    gates.sprint.doing=false;
    REQUIRE(!gates.tick());
    gates.sprint.doing=true;
    REQUIRE(!gates.tick(true,false,false) && !gates.samples);
    gates.input.useStamina=false;
    REQUIRE(!gates.tick(true,true) && !gates.tick() && gates.tick());
    REQUIRE(gates.motion.stamina==2000);
    gates.input.inFluid=true;
    REQUIRE(!gates.tick());
    using namespace pose;
    REQUIRE(near(horizontalProgress({.12f,9.f,.16f},.15f),.2));
    REQUIRE(near(horizontalProgress({9,0,1},.1f),.1/.454));
    JumpStack stack;
    render::Jumps events{.horizontalWall=true,.horizontalMirror=true,.horizontalYaw=90,.horizontalDistance=.2f};
    for(int i=0;i<9;++i) stack.step(false,events,0);
    REQUIRE(stack.count==1 && stack.tracks[0].mirror && near(stack.tracks[0].weight(0),1));
    REQUIRE(near(stack.tracks[0].current,6.72) && near(stack.tracks[0].facing,90));
    events.horizontalYaw=45;
    stack.step(false,events,0);
    REQUIRE(near(stack.tracks[0].facing,45));
    for(int i=1;i<=7;++i){
        stack.step(false,{},0);
        REQUIRE(stack.count==(i<7?1u:0u));
    }
    std::printf("PASS %d horizontal movement and pose checks\n",checks);
    if (argc<2) return 0;
    std::FILE* stream{};
    REQUIRE(fopen_s(&stream,argv[1],"r")==0);
    int dx,dz,yaw,tick,start,mirror,rows=0;
    float friction;
    double vy,x,y,z;
    while (std::fscanf(stream,"%d,%d,%d,%f,%lf,%d,%d,%d,%lf,%lf,%lf",&dx,&dz,&yaw,&friction,&vy,&tick,&start,&mirror,&x,&y,&z)==11){
        Test q;
        q.frame.direction={dx,dz};
        q.frame.yaw=float(yaw);
        q.frame.friction=friction;
        q.frame.velocity[1]=vy;
        q.tick();q.tick();
        for(int i=0;i<=tick;++i)q.tick();
        REQUIRE(q.action.doing==bool(start));
        if(start){
            REQUIRE(q.action.mirrored==bool(mirror));
            REQUIRE(near(q.action.x,x) && near(q.action.y,y) && near(q.action.z,z));
        }
        ++rows;
    }
    REQUIRE(std::feof(stream) && rows>0);
    std::fclose(stream);
    std::printf("PASS %d reference cases\n",rows);
}
