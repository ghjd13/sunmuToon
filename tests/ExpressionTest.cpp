#include "../Expression.h"
#include <cassert>
int main() {
    ExpressionTracker tracker;
    auto t=ExpressionTracker::Clock::now();
    for(int i=0;i<6;i++) tracker.sample({.30f,.01f,.5f},t);
    auto neutral=tracker.read(t);
    assert(neutral && !neutral->blink && !neutral->mouth && !neutral->happy);
    tracker.sample({.05f,.30f,.7f},t);
    auto f=tracker.read(t);
    assert(f && f->blink==1 && f->mouth==1 && f->happy==1);
    assert(!tracker.read(t+std::chrono::milliseconds(221)));
    FaceAnimator a;
    FaceWeights r;
    for(int i=0;i<150;++i) {
        r=a.update(.05f,false,false,false,.6f,&*neutral);
        assert(!r.blink);
    }
    assert(r.mouth==.6f);
    for(int i=0;i<30;++i) r=a.update(.05f,false,false,false,0,&*f);
    assert(r.blink==1 && r.mouth==1 && r.happy==1);
    bool autoBlink=false;
    for(int i=0;i<140;++i) {
        r=a.update(.05f,false,false,false,.4f);
        if(i>30 && r.blink>.5f) autoBlink=true;
    }
    assert(autoBlink && r.mouth==.4f && !r.happy);
    for(int i=0;i<30;++i) r=a.update(.05f,true,true,true,0,&*neutral);
    assert(r.blink==1 && r.mouth==1 && r.happy==1);
}
