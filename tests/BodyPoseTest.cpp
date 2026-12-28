#define NOMINMAX
#include "../BodyPose.h"
#include "../BodyRig.h"
#include <winrt/Windows.Storage.h>
#include <iostream>
#include <cassert>
int main(int argc,char** argv) {
    winrt::init_apartment();
    try {
        tracking::YuNet net;
        tracking::BodyPose pose;
        pose.hand.emplace("tracking/handpose.onnx");
        assert(!pose.infer(net.pixels).found);
        using namespace winrt::Windows;
        auto file=Storage::StorageFile::GetFileFromPathAsync(std::filesystem::absolute("x64/pose.jpg").wstring()).get();
        auto decoder=Graphics::Imaging::BitmapDecoder::CreateAsync(file.OpenReadAsync().get()).get();
        auto bitmap=decoder.GetSoftwareBitmapAsync(tracking::BitmapPixelFormat::Bgra8,
            Graphics::Imaging::BitmapAlphaMode::Ignore).get();
        HeadPose head;
        net.detect(tracking::VideoFrame::CreateWithSoftwareBitmap(bitmap),head);
        auto f=pose.infer(net.pixels);
        // Simulate a landscape camera with the lower body outside the frame.
        for(float zoom:{2.f,3.f,4.f,5.f}) {
            std::vector<float> view(net.pixels.size());
            for(int y=140;y<500;++y) for(int x=0;x<640;++x)
                for(int c=0;c<3;++c)
                    view[c*net.area+y*640+x]=net.pixels[c*net.area+int(306+(y-320)/zoom)*640+int(320+(x-320)/zoom)];
            auto upper=pose.infer(view);
            std::cout<<"zoom "<<zoom<<" found "<<upper.found<<" close "<<upper.seated<<std::endl;
            if(!upper.found || upper.pose[11].x<=upper.pose[12].x) return 7;
        }
        for(int i=11;i<21;++i) std::cout<<i<<" "<<f.pose[i].x<<" "<<f.pose[i].y<<" "<<f.pose[i].score<<"\n";
        std::cout<<"hands "<<f.hands[0][0].score<<" "<<f.hands[1][0].score<<std::endl;
        if(!f.found || f.handError) return 1;
        for(int i=11;i<=16;++i) assert(f.pose[i].score>.5f);
        for(auto& hand:f.hands) for(auto& p:hand) assert(p.score>=.5f);
        for(int i=1;i<argc;++i) {
            cgltf_data* data=nullptr;
            cgltf_options opts{};
            if(cgltf_parse_file(&opts,argv[i],&data)!=cgltf_result_success) return 3;
            if(cgltf_load_buffers(&opts,data,argv[i])!=cgltf_result_success) return 4;
            Skeleton rig(data);
            cgltf_free(data);
            tracking::BodyRig result;
            result.apply(rig,f,false);
            rig.update();
            std::cout<<"Photo to rig: "<<result.arms<<" arms, "<<result.wrists<<" wrists, "
                     <<result.fingers<<" finger joints\n";
            if(result.arms!=2 || result.wrists!=2 || result.fingers<6) return 5;
            for(auto name:{"leftHand","rightHand","leftIndexDistal","rightIndexDistal"}) {
                auto n=rig.humanoidNodeIndex(name);
                if(n<0 || !std::isfinite(rig.worldTransform(n)[3].x)) return 6;
            }
        }
        auto now=FacePosition::Clock::now();
        f.captured=now;
        assert(f.fresh(now) && !f.fresh(now+std::chrono::milliseconds(350)));
    } catch(winrt::hresult_error const& e) {
        std::cerr<<winrt::to_string(e.message()); return 2;
    }
}
