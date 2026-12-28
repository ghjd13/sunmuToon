#pragma once
#include "FaceAnimator.h"
#include <array>
#include <utility>
#include <string>

struct LiveControls {
    enum Action { Clear, Smile, Blink, Mouth, Neutral, Recenter, Full, Upper, CloseUp, Count };
    bool locked{}, output{}, global{}, conflict{}, outputError{};
    bool spout{};
    bool spoutBridge{};
    std::string spoutAdapter;
    std::string spoutStatus;
    Action reaction=Clear;
    bool calibrate{}, releaseShapes{};
    int preset=-1;
    void trigger(Action a) {
        if(a==Clear) releaseShapes=true;
        if(a==Recenter) calibrate=true;
        else if(a>=Full) { if(!locked) preset=a-Full; }
        else reaction=reaction==a?Clear:a;
    }
    void overrideFace(FaceWeights& f) const {
        if(reaction==Smile) f.happy=1;
        if(reaction==Blink) f.blink=1;
        if(reaction==Mouth) f.mouth=1;
        if(reaction==Neutral) f={};
    }
    void keys();
    void panel();
};

class LiveWindow {
    struct Impl;
    Impl* impl;
public:
    explicit LiveWindow(struct GLFWwindow* editor);
    ~LiveWindow();
    LiveWindow(const LiveWindow&)=delete;
    LiveWindow& operator=(const LiveWindow&)=delete;
    void events(LiveControls& live);
    void present(LiveControls& live,const struct OutputBuffers& frame);
};
