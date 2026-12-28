
#pragma once

#include "Skeleton.h"
#include "AdaptiveSmoothing.h"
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
        float smoothingMs=-1.f, bool localHead=false,
        float adaptiveBeta=-1.f, bool cameraActive=false
    );

private:
    struct Filter {
        glm::quat rotation{1,0,0,0}, previous{1,0,0,0};
        float remaining{};
        bool active{};
        AdaptiveSmoothing filter;
    };
    std::unordered_map<int,Filter> filtered;
    AdaptiveSmoothing headFilter;
    glm::vec3 previousHead{};
    float headYaw = 0.0f;
    float headPitch = 0.0f;
    float headRoll = 0.0f;

    float waveBlend = 0.0f;
    float wavePhase = 0.0f;
    float time = 0;
};
