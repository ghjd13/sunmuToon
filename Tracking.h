#pragma once
#include "FaceAnimator.h"
#include <algorithm>
#include <cmath>
#include <optional>

struct Tracking {
    bool cameraHead=false, cameraFace=false;
    int mouthMode=0;
    float gain=1.f, gate=.008f, smoothing=100.f;
    float rms{}, weight{};
    bool open{}, enabled{};
    void updateMic(float sample,bool active) {
        enabled=active;
        rms=active && std::isfinite(sample) ? std::clamp(sample,0.f,1.f) : 0.f;
        open=rms>gate;
        weight=open ? std::sqrt(std::clamp((rms-gate)*gain/.057f,0.f,1.f)) : 0.f;
    }
    float mix(std::optional<FaceWeights>& face) const {
        if (face && face->hasMouth) {
            if (mouthMode==1 && enabled) face->mouth=0.f;
            if (mouthMode==2) return 0.f;
        }
        return weight;
    }
    void panel();
    void load();
    void save() const;
};
