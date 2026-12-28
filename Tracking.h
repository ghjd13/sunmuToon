#pragma once
#include "FaceAnimator.h"
#include <algorithm>
#include <cmath>
#include <optional>

struct Tracking {
    bool cameraHead=false, cameraFace=false;
    bool adaptive=true;
    float beta=.055f;
    int mouthMode=0;
    float gain=1.f, gate=.008f, smoothing=100.f;
    float closeGate=.005f, attackMs=25.f, releaseMs=110.f;
    float rms{}, weight{};
    bool open{}, enabled{};
    void updateMic(float sample,bool active,float dt) {
        enabled=active;
        rms=active && std::isfinite(sample) ? std::clamp(sample,0.f,1.f) : 0.f;
        if (!active || !std::isfinite(sample)) {
            open=false;
            weight=0;
            return;
        }
        open=rms>(open ? closeGate : gate);
        float target=open ? std::sqrt(std::clamp((rms-closeGate)*gain/
            (.057f+gate-closeGate),0.f,1.f)) : 0.f;
        float ms=target>weight ? attackMs : releaseMs;
        float alpha=ms>0 ? -std::expm1(-1000.f*std::max(0.f,dt)/ms) : 1.f;
        weight+=(target-weight)*alpha;
        if (!open && weight<.0001f) weight=0.f;
    }
    float mix(std::optional<FaceWeights>& face) const {
        if (face && face->hasMouth) {
            if (mouthMode==1 && enabled) {
                face->mouth=0.f;
                face->arkit.values[ark::jawOpen]=0;
            }
            if (mouthMode==2) return 0.f;
        }
        return weight;
    }
    void panel();
    void load();
    void save() const;
};
