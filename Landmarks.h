#pragma once
#include "YuNet.h"
#include "Expression.h"
#include "Blendshapes.h"

namespace tracking {
struct Landmarks {
    std::optional<Blendshapes> blend;
    bool unavailable=false;
    ml::LearningModelSession session{ml::LearningModel::LoadFromFilePath(
        std::filesystem::absolute("tracking/landmarks.onnx").wstring())};
    ml::LearningModelBinding binding{session};
    std::vector<float> rgb=std::vector<float>(256*256*3);

    bool measure(const YuNet& face, Expression& out) {
        if (!(face.crop>24 && face.crop<2000)) return false;
        for(int y=0;y<256;++y) for(int x=0;x<256;++x) {
            int u=int(face.cx+(x-127.5f)*face.crop/256);
            int v=int(face.cy+(y-127.5f)*face.crop/256);
            for(int c=0;c<3;++c)
                rgb[(y*256+x)*3+c]=(u>=0 && u<640 && v>=0 && v<640)
                    ? face.pixels[(2-c)*face.area+v*640+u]/255.f : 0.f;
        }
        binding.Bind(L"input_12",ml::TensorFloat::CreateFromArray({1,256,256,3},rgb));
        auto outputs=session.Evaluate(binding,L"").Outputs();
        auto presence=outputs.Lookup(L"Identity_1").as<ml::TensorFloat>().GetAsVectorView();
        if (!(presence.GetAt(0)>0)) return false;
        float p[1434];
        auto values=outputs.Lookup(L"Identity").as<ml::TensorFloat>().GetAsVectorView();
        if(values.GetMany(0,p)!=1434) return false;
        if(!unavailable) {
            try {
                if(!blend) blend.emplace();
                out.arkit=blend->estimate(p);
            } catch(const winrt::hresult_error&) { unavailable=true; }
        }
        auto d=[&](int a,int b) {
            return std::hypot(p[3*a]-p[3*b],p[3*a+1]-p[3*b+1]);
        };
        float span=d(33,263), left=d(33,133), right=d(362,263);
        if (!(span>30 && left>6 && right>6)) return false;
        out.eyes=.25f*((d(159,145)+d(158,153))/left+(d(386,374)+d(385,380))/right);
        out.gap=d(13,14)/span;
        out.width=d(61,291)/span;
        return out.eyes<1 && out.gap<1 && out.width<1.5f;
    }
};
}
