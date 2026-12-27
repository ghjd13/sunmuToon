#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <array>
#include <stdexcept>

class Camera {
    glm::vec3 center{}, extent{}, head{}, target{};
    bool anchorUpperBody = false;
    float scale = 1, distance = 2, yaw = 0, pitch = 0;
    static constexpr float fov = 45.f;
    glm::vec3 direction() const {
        return {std::sin(yaw)*std::cos(pitch), std::sin(pitch), std::cos(yaw)*std::cos(pitch)};
    }
public:
    using State = std::array<float,6>;
    State state() const { return {target.x,target.y,target.z,distance,yaw,pitch}; }
    void restore(const State& saved) {
        for (float v : saved)
            if (!std::isfinite(v)) throw std::runtime_error("Invalid camera value");
        if (saved[3] <= 0 || saved[3] > scale*100.f || std::abs(saved[5]) > 1.52f)
            throw std::runtime_error("Invalid camera range");
        target = {saved[0],saved[1],saved[2]};
        distance = saved[3];
        yaw = saved[4];
        pitch = saved[5];
    }
    void fit(glm::vec3 lo, glm::vec3 hi, const glm::vec3* headBone, float aspect,
             bool legacyVrm = false) {
        anchorUpperBody = legacyVrm && headBone;
        center = (hi + lo) * .5f;
        extent = hi - lo;
        scale = glm::max(.001f, glm::max(extent.x, glm::max(extent.y, extent.z)));
        head = headBone ? *headBone + glm::vec3(0, .045f * extent.y, 0)
                        : center + glm::vec3(0, .39f * extent.y, 0);
        preset(0, aspect);
    }
    void preset(int index, float aspect) {
        yaw = pitch = 0;
        target = center;
        float height = glm::max(extent.y, extent.x / aspect) * 1.12f;
        float depth = extent.z * .5f;
        if (index == 1) {
            // A long tail can move the bounding-box center behind the torso.
            if (anchorUpperBody) target.z = head.z;
            target.y += extent.y * .24f;
            height = extent.y * .60f * glm::max(1.f, .9f/aspect);
            depth = extent.y * .06f;
        } else if (index == 2) {
            target = head;
            height = extent.y * .285f * glm::max(1.f, .95f/aspect);
            if (anchorUpperBody)
                height = glm::max(height, 2.15f * (center.y + extent.y*.5f - head.y));
            depth = extent.y * .055f;
        }
        distance = glm::max(scale * .05f, depth + height / (2.f * std::tan(glm::radians(fov*.5f))));
    }
    void orbit(float dx, float dy) {
        yaw -= dx * .007f;
        pitch = glm::clamp(pitch + dy * .007f, -1.52f, 1.52f);
    }
    void pan(float dx, float dy, float pixels) {
        auto right = glm::normalize(glm::cross(glm::vec3(0,1,0), direction()));
        auto up = glm::cross(direction(), right);
        target += (dy*up - dx*right) * (2.f*distance*std::tan(glm::radians(fov*.5f))/pixels);
    }
    void zoom(float steps) {
        distance = glm::clamp(distance * std::exp(-.14f*steps), scale*.025f, scale*50.f);
    }
    glm::mat4 getViewMatrix() const {
        return glm::lookAt(target + direction()*distance, target, glm::vec3(0,1,0));
    }
    glm::mat4 getProjectionMatrix(float aspect) const {
        return glm::perspective(glm::radians(fov), aspect, scale*.001f, scale*100.f);
    }
};
