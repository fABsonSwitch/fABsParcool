#include "../src/CableReplay.h"
#include <iostream>
#include <cassert>
using namespace parcool;
int main(){
    replay::Lines frame;
    frame.dimension=-1;
    zipline::Hook a{{-123,66,8},{}},b{{3,84,10},{-1,0,0}};
    for(int i=0;i<4;++i){
        auto type=zipline::Tension(i);
        auto shape=zipline::Shape::create(a.point(),b.point(),type);
        assert(shape);
        zipline::Cable cable{a.cell,b.cell,type,0xb02e26,*shape,a.normal,b.normal,i==2};
        frame.lines.emplace_back(cable);
        frame.lines.back().light(2,.65f);
    }
    auto bytes=replay::encode(frame);
    auto decoded=replay::readLines(bytes);
    assert(decoded && decoded->dimension==-1 && decoded->lines.size()==4);
    for(auto i=0;i<4;++i){
        auto const& left=frame.lines[i];
        auto const& right=decoded->lines[i];
        assert(left.color==right.color && left.powered==right.powered);
        assert(left.vertices.size()==right.vertices.size());
        for(size_t j=0;j<left.vertices.size();++j){
            assert(left.vertices[j].pos==right.vertices[j].pos);
            assert(std::abs(left.vertices[j].shade-right.vertices[j].shade)<.002f);
        }
    }
    assert(bytes==replay::encode(*decoded));
    replay::Swing s{-1,.5f,1.f,{{1,2,3},{4,5,6}},{{3,4,5},{4,5,6},{5,6,7}}};
    auto raw=replay::encode(s);
    auto swing=replay::readSwing(raw);
    assert(swing && swing->a==s.a && swing->b==s.b);
    std::vector<replay::Point> line;
    replay::interpolate(*swing,.5f,line);
    assert(line.size()==3 && line.front()==replay::Point({2,3,4}));
    // First person moves only the near end to the hand. Other cameras keep it.
    auto before=line;
    assert(!replay::holdInView(line,{2,3,8},{2.3,2.8,4}) && line==before);
    replay::Point eye{2,3.2,4},hand{2.3,2.8,4.5};
    assert(replay::holdInView(line,eye,hand));
    assert(grapple::length(grapple::sub(line.front(),hand))<1.e-12 && line.back()==before.back());
    auto middle=grapple::sub(line[1],before[1]),shift=grapple::sub(hand,before[0]);
    assert(grapple::length(grapple::sub(middle,grapple::scale(shift,.5)))<1.e-12);
    std::vector<replay::Point> tiny{{2,3,4}};
    assert(!replay::holdInView(tiny,eye,hand));
    for(size_t i=0;i<raw.size();++i)assert(!replay::readSwing(replay::View(raw).first(i)));
    s.b[0][1]=std::numeric_limits<double>::quiet_NaN();
    assert(!replay::readSwing(replay::encode(s)));
    s.b[0][1]=1234567;
    assert(!replay::readSwing(replay::encode(s)));
    assert(!replay::readLines(replay::Bytes(16385)));
    bytes.push_back(0);
    assert(!replay::readLines(bytes));
    for(size_t i=0;i<bytes.size();++i){
        auto corrupt=bytes;
        corrupt[i]^=255;
        auto read=replay::readLines(corrupt);
        if(read)assert(replay::encode(*read).size()<=replay::limit);
    }
    std::cout<<"Cable replay geometry, tint, light, power, interpolation and invalid input checks passed\n";
}
