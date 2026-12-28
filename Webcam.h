#pragma once
#include <atomic>
#include <thread>
#include <mutex>
#include "FacePosition.h"
#include "Expression.h"

class Webcam {
    using Clock = FacePosition::Clock;
    std::mutex mutex;
    float inferenceMs{};
    FacePosition position;
    ExpressionTracker expressions;
    std::atomic<bool> trackExpressions{true};
    bool flipX=true, flipY=false;
    std::atomic<const char*> status{"Off"};
    std::atomic<bool> running{};
    std::jthread worker;
    void capture(std::stop_token stop);
public:
    void panel();
    void diagnostics();
    void recenter();
    std::optional<FaceWeights> face();
    bool apply(float& yaw, float& pitch,float& roll);
};
