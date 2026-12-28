#pragma once
#include <glm/gtc/quaternion.hpp>
#include <cmath>

// One Euro response for angular signals. Filter signed velocity before
// taking its magnitude so alternating jitter does not look like a fast turn.
struct AdaptiveSmoothing {
    glm::vec3 velocity{0};

    static float lowPass(float hz,float dt) {
        const float x=6.283185307f*hz*dt;
        return x/(1.f+x);
    }
    float response(glm::vec3 deltaDegrees,float dt,float ms,float beta) {
        if(ms<=0) { velocity={}; return 1.f; }
        if(dt<=0) return 0.f;
        velocity=glm::mix(velocity,deltaDegrees/dt,lowPass(1.f,dt));
        const float cutoff=85.f/ms+beta*glm::length(velocity);
        return lowPass(cutoff,dt);
    }
    static glm::vec3 delta(glm::quat previous,glm::quat current) {
        auto q=glm::normalize(current*glm::conjugate(previous));
        if(q.w<0) q=-q;
        glm::vec3 axis(q.x,q.y,q.z);
        float length=glm::length(axis);
        if(length<1e-7f) return glm::vec3(0);
        return axis*(glm::degrees(2.f*std::atan2(length,q.w))/length);
    }
};
