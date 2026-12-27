
#pragma once

#include "Skeleton.h"
struct Vmc;
struct Motion {
    bool idle = true, springs = true;
    float breath = 1.f, gaze = 1.f, follow = .18f;
};

class Animator
{
public:
    void update(
        Skeleton& skeleton,
        float deltaTime,
        float targetHeadYaw,
        float targetHeadPitch,
        float targetHeadRoll,
        bool waving,
        const Motion& motion = {}, const Vmc* vmc = nullptr,
        float smoothingMs=-1.f, bool localHead=false
    );

private:
    struct Filter { glm::quat rotation; float remaining; bool active; };
    std::unordered_map<int,Filter> filtered;
    float headYaw = 0.0f;
    float headPitch = 0.0f;
    float headRoll = 0.0f;

    float waveBlend = 0.0f;
    float wavePhase = 0.0f;
    float time = 0;
};
