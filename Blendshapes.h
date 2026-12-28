#pragma once
#include "ArkFace.h"
#include "YuNet.h"

namespace tracking {
struct Blendshapes {
    ml::LearningModelSession session{ml::LearningModel::LoadFromFilePath(
        std::filesystem::absolute("tracking/blendshapes.onnx").wstring())};
    ml::LearningModelBinding binding{session};
    ark::Frame estimate(const float* points) {
        // MediaPipe face_blendshapes_graph.cc, Apache 2.0. Pixel-space XY.
        static constexpr int subset[146]={
            0,   1,   4,   5,   6,   7,   8,   10,  13,  14,  17,  21,  33,  37,  39,
    40,  46,  52,  53,  54,  55,  58,  61,  63,  65,  66,  67,  70,  78,  80,
    81,  82,  84,  87,  88,  91,  93,  95,  103, 105, 107, 109, 127, 132, 133,
    136, 144, 145, 146, 148, 149, 150, 152, 153, 154, 155, 157, 158, 159, 160,
    161, 162, 163, 168, 172, 173, 176, 178, 181, 185, 191, 195, 197, 234, 246,
    249, 251, 263, 267, 269, 270, 276, 282, 283, 284, 285, 288, 291, 293, 295,
    296, 297, 300, 308, 310, 311, 312, 314, 317, 318, 321, 323, 324, 332, 334,
    336, 338, 356, 361, 362, 365, 373, 374, 375, 377, 378, 379, 380, 381, 382,
    384, 385, 386, 387, 388, 389, 390, 397, 398, 400, 402, 405, 409, 415, 454,
    466, 468, 469, 470, 471, 472, 473, 474, 475, 476, 477
        };
        float xy[292];
        for(int i=0;i<146;i++) {
            xy[2*i]=points[3*subset[i]];
            xy[2*i+1]=points[3*subset[i]+1];
        }
        binding.Bind(L"serving_default_input_points:0",ml::TensorFloat::CreateFromArray({1,146,2},xy));
        auto result=session.Evaluate(binding,L"").Outputs();
        auto data=result.Lookup(L"StatefulPartitionedCall:0").as<ml::TensorFloat>().GetAsVectorView();
        float scores[52];
        if(data.GetMany(0,scores)!=52) throw winrt::hresult_invalid_argument();
        ark::Frame frame;
        // Output 0 is neutral. The graph has no tongueOut coefficient.
        for(int i=1;i<52;i++) frame.set(i-1,scores[i]);
        return frame;
    }
};
}
