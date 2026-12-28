#pragma once
#include <array>
#include <bitset>
#include <string_view>
#include <string>
#include <algorithm>
#include <cmath>
#include <cctype>

namespace ark {
enum Key {
    browDownLeft,
    browDownRight,
    browInnerUp,
    browOuterUpLeft,
    browOuterUpRight,
    cheekPuff,
    cheekSquintLeft,
    cheekSquintRight,
    eyeBlinkLeft,
    eyeBlinkRight,
    eyeLookDownLeft,
    eyeLookDownRight,
    eyeLookInLeft,
    eyeLookInRight,
    eyeLookOutLeft,
    eyeLookOutRight,
    eyeLookUpLeft,
    eyeLookUpRight,
    eyeSquintLeft,
    eyeSquintRight,
    eyeWideLeft,
    eyeWideRight,
    jawForward,
    jawLeft,
    jawOpen,
    jawRight,
    mouthClose,
    mouthDimpleLeft,
    mouthDimpleRight,
    mouthFrownLeft,
    mouthFrownRight,
    mouthFunnel,
    mouthLeft,
    mouthLowerDownLeft,
    mouthLowerDownRight,
    mouthPressLeft,
    mouthPressRight,
    mouthPucker,
    mouthRight,
    mouthRollLower,
    mouthRollUpper,
    mouthShrugLower,
    mouthShrugUpper,
    mouthSmileLeft,
    mouthSmileRight,
    mouthStretchLeft,
    mouthStretchRight,
    mouthUpperUpLeft,
    mouthUpperUpRight,
    noseSneerLeft,
    noseSneerRight,
    tongueOut,
    Count
};
static_assert(Count==52);
inline constexpr std::array<std::string_view,Count> names{
    "browDownLeft",
    "browDownRight",
    "browInnerUp",
    "browOuterUpLeft",
    "browOuterUpRight",
    "cheekPuff",
    "cheekSquintLeft",
    "cheekSquintRight",
    "eyeBlinkLeft",
    "eyeBlinkRight",
    "eyeLookDownLeft",
    "eyeLookDownRight",
    "eyeLookInLeft",
    "eyeLookInRight",
    "eyeLookOutLeft",
    "eyeLookOutRight",
    "eyeLookUpLeft",
    "eyeLookUpRight",
    "eyeSquintLeft",
    "eyeSquintRight",
    "eyeWideLeft",
    "eyeWideRight",
    "jawForward",
    "jawLeft",
    "jawOpen",
    "jawRight",
    "mouthClose",
    "mouthDimpleLeft",
    "mouthDimpleRight",
    "mouthFrownLeft",
    "mouthFrownRight",
    "mouthFunnel",
    "mouthLeft",
    "mouthLowerDownLeft",
    "mouthLowerDownRight",
    "mouthPressLeft",
    "mouthPressRight",
    "mouthPucker",
    "mouthRight",
    "mouthRollLower",
    "mouthRollUpper",
    "mouthShrugLower",
    "mouthShrugUpper",
    "mouthSmileLeft",
    "mouthSmileRight",
    "mouthStretchLeft",
    "mouthStretchRight",
    "mouthUpperUpLeft",
    "mouthUpperUpRight",
    "noseSneerLeft",
    "noseSneerRight",
    "tongueOut"
};
using Weights=std::array<float,Count>;
using Mask=std::bitset<Count>;
inline std::string normalize(std::string_view name) {
    std::string s;
    for(unsigned char c:name) if(c!='_' && c!='-' && c!=' ') s+=char(std::tolower(c));
    return s;
}
inline int index(std::string_view name) {
    static const auto lower=[]{
        std::array<std::string,Count> result;
        for(int i=0;i<Count;i++) result[i]=normalize(names[i]);
        return result;
    }();
    auto key=normalize(name);
    for(int i=0;i<Count;i++) if(lower[i]==key) return i;
    return -1;
}
struct Frame {
    Weights values{};
    Mask present{};
    void clear(Key key) { values[key]=0; present.reset(key); }
    void set(int key,float v) {
        if(key<0 || key>=Count || !std::isfinite(v)) return;
        values[key]=std::clamp(v,0.f,1.f);
        present.set(key);
    }
};
}
