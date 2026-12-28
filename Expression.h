#pragma once
#include "ArkFace.h"
struct Expression { float eyes{},gap{},width{}; ark::Frame arkit; };
#include <algorithm>
#include <chrono>
#include <optional>
#include "FaceAnimator.h"

struct ExpressionTracker {
    using Clock=std::chrono::steady_clock;
    Expression neutral{};
    int samples{};
    FaceWeights weights{};
    Clock::time_point last{};

    void sample(Expression e, Clock::time_point now) {
        if (samples<6) {
            if(e.eyes<.10f) return;
            float k=1.f/++samples;
            neutral.eyes+=(e.eyes-neutral.eyes)*k;
            neutral.width+=(e.width-neutral.width)*k;
            neutral.gap+=(e.gap-neutral.gap)*k;
            for(int i=0;i<ark::Count;i++)
                neutral.arkit.values[i]+=(e.arkit.values[i]-neutral.arkit.values[i])*k;
        }
        auto unit=[](float x){ return std::clamp(x,0.f,1.f); };
        weights.blink=unit((.78f-e.eyes/neutral.eyes)/.42f);
        weights.mouth=unit((e.gap-neutral.gap-.015f)/.23f);
        weights.happy=unit((e.width-neutral.width-.035f)/.115f);
        weights.arkit={};
        if(e.arkit.present.any()) {
            for(int i=0;i<ark::Count;i++) if(e.arkit.present[i]) {
                float base=std::min(.8f,neutral.arkit.values[i]);
                weights.arkit.set(i,(e.arkit.values[i]-base-.015f)/(1.f-base-.015f));
            }
            // Legacy weights are reserved for manual input, mic and fallback.
            weights.blink=weights.mouth=weights.happy=0;
        }
        last=now;
    }
    std::optional<FaceWeights> read(Clock::time_point now) const {
        if (samples<6 || now-last>std::chrono::milliseconds(220)) return {};
        return weights;
    }
};
