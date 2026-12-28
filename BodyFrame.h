#pragma once
#include "FacePosition.h"
#include <array>
namespace tracking {
// Coordinates use the same 640-square, letterboxed frame as YuNet.
struct Point { float x{},y{},z{},score{}; };
struct BodyFrame {
    std::array<Point,33> pose{};
    std::array<std::array<Point,21>,2> hands{};
    bool found{}, handError{}, seated{};
    float ms{};
    FacePosition::Clock::time_point captured{};
    bool fresh(FacePosition::Clock::time_point now) const {
        return found && now-captured<std::chrono::milliseconds(350);
    }
};

}
