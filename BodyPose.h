#pragma once
#include "YuNet.h"
#include <array>
#include <optional>

#include "BodyFrame.h"
namespace tracking {
struct Crop {
    float x=320,y=320,size=640,c=1,s=0;
    Point map(float u,float v,float z,float score) const {
        return {x+size*(c*u-s*v),y+size*(s*u+c*v),size*z,score};
    }
};
struct LandmarkNet {
    ml::LearningModel model;
    ml::LearningModelSession session;
    ml::LearningModelBinding binding;
    explicit LandmarkNet(const char* file):
        model(ml::LearningModel::LoadFromFilePath(std::filesystem::absolute(file).wstring())),
        session(model), binding(session) {}
    bool run(const std::vector<float>& pixels,Crop crop,bool hand,Point* points) {
        int n=hand?224:256;
        std::vector<float> rgb(n*n*3);
        for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
            Point p=crop.map((x+.5f)/n-.5f,(y+.5f)/n-.5f,0,0);
            if(p.x<0 || p.y<0 || p.x>=640 || p.y>=640) continue;
            for(int k=0;k<3;++k)
                rgb[(y*n+x)*3+k]=pixels[(2-k)*YuNet::area+int(p.y)*640+int(p.x)]/255.f;
        }
        binding.Bind(model.InputFeatures().GetAt(0).Name(),ml::TensorFloat::CreateFromArray({1,n,n,3},rgb));
        auto out=session.Evaluate(binding,L"").Outputs();
        float score=out.Lookup(L"Identity_1").as<ml::TensorFloat>().GetAsVectorView().GetAt(0);
        if(!(score>=.5f)) return false;
        float raw[195]{};
        auto values=out.Lookup(L"Identity").as<ml::TensorFloat>().GetAsVectorView();
        if(values.GetMany(0,raw)<(hand?63u:165u)) return false;
        for(int i=0;i<(hand?21:33);++i) {
            float* a=raw+i*(hand?3:5);
            float conf=hand?score:1.f/(1.f+std::exp(-std::min(a[3],a[4])));
            auto p=crop.map(a[0]/n-.5f,a[1]/n-.5f,a[2]/n,conf);
            if(p.x>=0 && p.x<640 && p.y>=0 && p.y<640 && std::isfinite(p.z)) points[i]=p;
        }
        return true;
    }
};
struct BodyPose {
    LandmarkNet body{"tracking/pose.onnx"};
    std::optional<LandmarkNet> hand;
    bool failed{};
    int framing{};
    BodyFrame infer(const std::vector<float>& pixels) {
        BodyFrame f;
        auto& p=f.pose;
        // Leave room below the shoulders for an out-of-frame lower body.
        // Keep the last successful framing first to avoid double inference.
        auto detect=[&](int mode) {
            p={};
            float size=mode==1?960.f:1450.f;
            Crop roi=mode?Crop{320,320+size*.22f,size}:Crop{};
            if(!body.run(pixels,roi,false,p.data())) return false;
            return p[11].score>=.5f && p[12].score>=.5f &&
                p[11].x-p[12].x>=10; // Front-facing view, reject inverted sides.
        };
        int tries=0;
        while(!detect(framing)) {
            framing=(framing+1)%3;
            if(++tries==3) return f;
        }
        f.seated=framing!=0;
        f.found=true;
        float span=std::hypot(p[11].x-p[12].x,p[11].y-p[12].y);
        for(int i=0;i<2 && !failed;++i) {
            auto w=p[15+i],a=p[17+i],b=p[19+i];
            if(w.score<.5f || a.score<.3f || b.score<.3f) continue;
            float dx=(a.x+b.x)*.5f-w.x,dy=(a.y+b.y)*.5f-w.y;
            float len=std::hypot(dx,dy);
            if(len<2) continue;
            Crop region{w.x+.65f*dx,w.y+.65f*dy,std::clamp(std::max(span*.6f,len*3.f),32.f,640.f),-dy/len,dx/len};
            try {
                if(!hand) hand.emplace("tracking/handpose.onnx");
                hand->run(pixels,region,true,f.hands[i].data());
            } catch(const winrt::hresult_error&) { failed=true; }
        }
        f.handError=failed;
        return f;
    }
};
}
