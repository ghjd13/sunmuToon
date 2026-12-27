#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>

struct HeadPose {
    float yaw{}, pitch{}, roll{};
    // Eye line defines local axes. Normalize nose displacement against
    // the eye/mouth midline so translations and scale cancel out.
    static bool estimate(const float* p, HeadPose& out) {
        float dx=p[2]-p[0], dy=p[3]-p[1], d=std::hypot(dx,dy);
        if (d<12 || dx<.5f*d) return false;
        float ex=(p[0]+p[2])*.5f, ey=(p[1]+p[3])*.5f;
        float mx=(p[6]+p[8])*.5f-ex, my=(p[7]+p[9])*.5f-ey;
        float nx=p[4]-ex, ny=p[5]-ey;
        float height=(my*dx-mx*dy)/d;
        if (height<.35f*d || height>2*d) return false;
        float v=(ny*dx-nx*dy)/(d*height);
        float u=((nx-.5f*mx)*dx+(ny-.5f*my)*dy)/(d*d);
        if (!(v>-.1f && v<1.2f && std::abs(u)<.85f)) return false;
        out={u*95.f,(v-.55f)*105.f,std::atan2(dy,dx)*57.29578f};
        return true;
    }
};

struct FacePosition {
    using Clock = std::chrono::steady_clock;
    HeadPose current{}, center{};
    Clock::time_point last{};
    bool calibrated{};
    void sample(HeadPose pose, Clock::time_point received) {
        current=pose;
        if (!calibrated) { center=pose; calibrated=true; }
        last=received;
    }
    void apply(float& yaw,float& pitch,float& roll,Clock::time_point now,
               bool flipX,bool flipY) const {
        if (!calibrated || now-last>std::chrono::milliseconds(350)) return;
        auto axis=[](float delta,float limit) {
            return std::copysign(std::clamp(std::abs(delta)-1.f,0.f,limit),delta);
        };
        if (!yaw) yaw=axis(current.yaw-center.yaw,25)*(flipX?-1:1);
        if (!pitch) pitch=axis(current.pitch-center.pitch,15)*(flipY?-1:1);
        if (!roll) roll=axis(current.roll-center.roll,20)*(flipX?1:-1);
    }
};
