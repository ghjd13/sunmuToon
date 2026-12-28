#include "Animator.h"
#include "Vmc.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>


void Animator::update(
    Skeleton& skeleton,
    float deltaTime,
    float targetHeadYaw,
    float targetHeadPitch,
    float targetHeadRoll,
    bool waving, const Motion& motion, const Vmc* vmc,float smoothingMs,bool localHead,
    float adaptiveBeta,bool cameraActive)
{
    float dt = std::clamp(
        deltaTime, 0.0f, 0.05f
    );

    float smooth =
        1.0f - std::exp(-8.0f * dt);

    // 각도 제한
    targetHeadYaw = std::clamp(
        targetHeadYaw, -30.0f, 30.0f
    );

    targetHeadPitch = std::clamp(
        targetHeadPitch, -20.0f, 20.0f
    );

    targetHeadRoll = std::clamp(
        targetHeadRoll, -20.0f, 20.0f
    );

    const float alpha=smoothingMs>0 ? 1.f-std::exp(-1000.f*dt/smoothingMs) : 1.f;
    const bool adaptive=adaptiveBeta>=0 && smoothingMs>0;
    float headAlpha=smoothingMs<0?smooth:alpha;
    glm::vec3 targetHead(targetHeadYaw,targetHeadPitch,targetHeadRoll);
    if(adaptive && cameraActive)
        headAlpha=headFilter.response(targetHead-previousHead,dt,smoothingMs,adaptiveBeta);
    else headFilter={};
    if(dt>0) previousHead=targetHead;
    // 부드러운 움직임
    headYaw +=
        (targetHeadYaw - headYaw) * headAlpha;

    headPitch +=
        (targetHeadPitch - headPitch) * headAlpha;

    headRoll +=
        (targetHeadRoll - headRoll) * headAlpha;

    float targetWave =
        waving ? 1.0f : 0.0f;

    waveBlend +=
        (targetWave - waveBlend) * smooth;

    wavePhase += dt * 3.0f;

    skeleton.resetPose();
    time = std::fmod(time + dt, 628.31853f);
    auto rotate = [&](const char* role, float x, float y, float z) {
        skeleton.setHumanoidRotation(role, glm::quat(glm::radians(glm::vec3(x,y,z))));
    };
    const float breath = motion.idle ? motion.breath * std::sin(time*1.60f) : 0.f;
    const float follow = motion.idle && skeleton.humanoidNodeIndex("chest")>=0 ? motion.follow : 0.f;
    rotate("chest", headPitch*follow - breath*.85f, headYaw*follow, headRoll*follow);
    const float gaze = motion.idle ? motion.gaze : 0.f;
    float horizontal = gaze*(2.7f*std::sin(time*1.3f) + 1.2f*std::sin(time*3.1f));
    float vertical = gaze*1.4f*std::sin(time*.9f);
    for (const char* eye : {"leftEye","rightEye"}) rotate(eye,vertical,horizontal,0);

    // Yaw: Y축 회전
    glm::quat yaw = glm::angleAxis(
        glm::radians(headYaw*(1-follow)),
        glm::vec3(0.0f, 1.0f, 0.0f)
    );

    // Pitch: X축 회전
    glm::quat pitch = glm::angleAxis(
        glm::radians(headPitch*(1-follow)+breath*.6f),
        glm::vec3(1.0f, 0.0f, 0.0f)
    );

    // Roll: Z축 회전
    glm::quat roll = glm::angleAxis(
        glm::radians(headRoll*(1-follow)),
        glm::vec3(0.0f, 0.0f, 1.0f)
    );

    glm::quat headRotation =
        glm::normalize(yaw * pitch * roll);

    // VRM 표준 Humanoid 본 적용
    skeleton.setHumanoidRotation(
        "head", headRotation
    );

    const float drop = motion.idle ? 69.f+breath*.55f : 0.f;
    rotate("rightUpperArm",0,0,drop);
    rotate("leftUpperArm",0,0,glm::mix(-drop,25.f*std::sin(wavePhase),waveBlend));
    if (motion.idle) {
        rotate("rightLowerArm",0,14,3);
        rotate("leftLowerArm",0,-14*(1-waveBlend),-3*(1-waveBlend));
        rotate("rightHand",-38,0,0);
        rotate("leftHand",-38*(1-waveBlend),0,0);
    }

    if(smoothingMs<=0) filtered.clear();
    for(auto& [i,f]:filtered) f.active=false;
    if (vmc) {
        for (const auto& [role,bone] : vmc->bones) {
            if (role=="head" && localHead) continue;
            int i=skeleton.humanoidNodeIndex(role);
            if(i<0) continue;
            auto local=skeleton.offset(i);
            skeleton.setVmcRotation(role,bone.rotation,vmc->normalized);
            if(smoothingMs>0) {
                auto [it,created]=filtered.try_emplace(i);
                auto& f=it->second;
                if(created) f.rotation=f.previous=local;
                auto target=skeleton.offset(i);
                float weight=alpha;
                if(adaptive)
                    weight=f.filter.response(AdaptiveSmoothing::delta(f.previous,target),dt,smoothingMs,adaptiveBeta);
                else f.filter={};
                if(dt>0) f.previous=target;
                f.rotation=glm::normalize(glm::slerp(f.rotation,target,weight));
                f.remaining=smoothingMs*.005f;
                f.active=true;
                skeleton.setOffset(i,f.rotation);
            }
        }
    }
    // Ease expired channels back to the current local pose.
    for(auto& [i,f]:filtered) {
        if(f.active) continue;
        auto target=skeleton.offset(i);
        f.remaining-=dt;
        f.rotation=glm::normalize(glm::slerp(f.rotation,target,alpha));
        f.filter={};
        f.previous=f.rotation;
        skeleton.setOffset(i,f.rotation);
    }
    std::erase_if(filtered,[](const auto& e){return e.second.remaining<=0;});
    skeleton.update();
    skeleton.simulateSprings(dt,motion.springs);
}
