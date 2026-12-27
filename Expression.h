#pragma once
struct Expression { float eyes{},gap{},width{}; };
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
        }
        auto unit=[](float x){ return std::clamp(x,0.f,1.f); };
        weights.blink=unit((.78f-e.eyes/neutral.eyes)/.42f);
        weights.mouth=unit((e.gap-neutral.gap-.015f)/.23f);
        weights.happy=unit((e.width-neutral.width-.035f)/.115f);
        last=now;
    }
    std::optional<FaceWeights> read(Clock::time_point now) const {
        if (samples<6 || now-last>std::chrono::milliseconds(220)) return {};
        return weights;
    }
};
