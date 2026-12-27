#pragma once
#include "FacePosition.h"
#include <filesystem>
#include <vector>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.AI.MachineLearning.h>
#pragma comment(lib,"windowsapp.lib")

namespace tracking {
namespace ml=winrt::Windows::AI::MachineLearning;
using winrt::Windows::Media::VideoFrame;
using winrt::Windows::Graphics::Imaging::BitmapPixelFormat;
struct YuNet {
    float cx{},cy{},crop{};
    static constexpr int side=640, area=side*side;
    ml::LearningModelSession session{ml::LearningModel::LoadFromFilePath(
        std::filesystem::absolute("tracking/yunet.onnx").wstring())};
    ml::LearningModelBinding binding{session};
    std::vector<float> pixels=std::vector<float>(3*area);
    VideoFrame resized{nullptr};
    winrt::Windows::Storage::Streams::Buffer bytes{4*area};

    bool detect(VideoFrame const& frame, HeadPose& result) {
        auto src=frame.SoftwareBitmap();
        int w=src.PixelWidth(), h=src.PixelHeight();
        int size=std::max(w,h);
        w=w*side/size; h=h*side/size;
        if (!resized || resized.SoftwareBitmap().PixelWidth()!=w ||
            resized.SoftwareBitmap().PixelHeight()!=h) {
            resized=VideoFrame(BitmapPixelFormat::Bgra8,w,h);
            std::fill(pixels.begin(),pixels.end(),0.f);
        }
        frame.CopyToAsync(resized).get();
        resized.SoftwareBitmap().CopyToBuffer(bytes);
        auto data=bytes.data();
        for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
            int i=(y+(side-h)/2)*side+x+(side-w)/2;
            for(int c=0;c<3;++c) pixels[i+c*area]=data[4*(y*w+x)+c];
        }
        binding.Bind(L"input",ml::TensorFloat::CreateFromArray({1,3,side,side},pixels));
        auto outputs=session.Evaluate(binding,L"").Outputs();
        float best=0;
        for(int stride : {8,16,32}) {
            auto read=[&](std::wstring key){
                auto values=outputs.Lookup(key+std::to_wstring(stride)).as<ml::TensorFloat>().GetAsVectorView();
                std::vector<float> v(values.Size());
                values.GetMany(0,v);
                return v;
            };
            auto cls=read(L"cls_"), obj=read(L"obj_"), kps=read(L"kps_"), box=read(L"bbox_");
            for(size_t i=0;i<cls.size();++i) {
                float score=cls[i]*obj[i];
                if (score<.49f) continue;
                float rank=score*stride*stride*std::exp(box[4*i+2]+box[4*i+3]);
                if (rank<=best) continue;
                float points[10];
                // Grid origin cancels in relative landmark geometry.
                for(int j=0;j<10;++j) points[j]=kps[i*10+j]*stride;
                if (HeadPose::estimate(points,result)) {
                    best=rank;
                    cx=(float(i%(side/stride))+box[4*i])*stride;
                    cy=(float(i/(side/stride))+box[4*i+1])*stride;
                    crop=1.45f*stride*std::exp(std::max(box[4*i+2],box[4*i+3]));
                }
            }
        }
        return best>0;
    }
};
}
