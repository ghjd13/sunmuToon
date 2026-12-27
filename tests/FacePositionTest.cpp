#include "../FacePosition.h"
#include <cassert>
using namespace std::chrono_literals;
int main() {
    float points[]={10,10,70,10,40,43,20,70,60,70};
    HeadPose front, moved, turned;
    assert(HeadPose::estimate(points,front));
    for(float& p:points) p=2*p+30;
    assert(HeadPose::estimate(points,moved));
    FacePosition f;
    auto t=FacePosition::Clock::now();
    f.sample(front,t);
    f.sample(moved,t);
    float yaw=0,pitch=0,roll=0;
    auto apply=[&](bool flip=false){f.apply(yaw,pitch,roll,t,flip,flip);};
    apply();
    assert(!yaw && !pitch && !roll);
    points[4]+=48; points[5]+=30;
    assert(HeadPose::estimate(points,turned));
    f.sample(turned,t);
    apply();
    assert(yaw==25 && pitch==15);
    yaw=pitch=0; apply(true);
    assert(yaw==-25 && pitch==-15);
    yaw=-10; pitch=0; apply();
    assert(yaw==-10 && pitch==15);
    yaw=pitch=0;
    f.apply(yaw,pitch,roll,t+351ms,false,false);
    assert(!yaw && !pitch);
    f.calibrated=false;
    f.sample(turned,t); apply();
    assert(!yaw && !pitch);
    float tilt[]={10,10,70,30,29,53,0,73,40,87};
    assert(HeadPose::estimate(tilt,moved) && moved.roll>18 && moved.roll<19);
    float invalid[10]{};
    assert(!HeadPose::estimate(invalid,moved));
}
