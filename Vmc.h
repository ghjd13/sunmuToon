#pragma once
#include "FaceAnimator.h"
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

struct Vmc {
    struct Bone { glm::quat rotation; double until; };
    std::unordered_map<std::string,Bone> bones;
    bool normalized=false;
    int port=39539;
    Vmc()=default;
    Vmc(const Vmc&)=delete;
    Vmc& operator=(const Vmc&)=delete;
    ~Vmc();
    bool start();
    void stop();
    void poll(double now);
    void panel();
    void decode(std::string_view data,double now,int depth=0);
    void merge(std::optional<FaceWeights>& face) const;
private:
    struct Channel { float value{}; double until{}; bool pending{}; float next{}; double pendingUntil{}; };
    std::array<Channel,10> channels{};
    std::uintptr_t socketId=~std::uintptr_t{};
    const char* error=nullptr;
    double time{};
};
