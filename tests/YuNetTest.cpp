#include "../Landmarks.h"
#include <winrt/Windows.Storage.h>
#include <iostream>
int main() {
    winrt::init_apartment();
    try {
        tracking::YuNet net;
        HeadPose pose;
        tracking::Landmarks mesh;
        tracking::VideoFrame frame(tracking::BitmapPixelFormat::Bgra8,1280,720);
        if(net.detect(frame,pose)) return 1;
        std::cout<<"Blank frame OK\n";
        auto path=std::filesystem::absolute("x64/astronaut.png");
        if (std::filesystem::exists(path)) {
            using namespace winrt::Windows;
            auto file=Storage::StorageFile::GetFileFromPathAsync(path.wstring()).get();
            auto decoder=Graphics::Imaging::BitmapDecoder::CreateAsync(file.OpenReadAsync().get()).get();
            auto bitmap=decoder.GetSoftwareBitmapAsync(tracking::BitmapPixelFormat::Bgra8,
                Graphics::Imaging::BitmapAlphaMode::Ignore).get();
            auto photo=tracking::VideoFrame::CreateWithSoftwareBitmap(bitmap);
            for(int i=0;i<3;++i) if(!net.detect(photo,pose)) return 3;
            Expression e;
            if(!mesh.measure(net,e)) return 4;
            if(mesh.unavailable) { tracking::Blendshapes check; return 5; }
            std::cout<<"Camera channels "<<e.arkit.present.count()<<" smile "<<e.arkit.values[ark::mouthSmileLeft]<<"\n";
            if(e.arkit.present.count()!=51 || e.arkit.present[ark::tongueOut]) return 6;
            std::cout<<"Expression "<<e.eyes<<" "<<e.gap<<" "<<e.width<<"\n";
            std::cout<<"Face OK "<<pose.yaw<<" "<<pose.pitch<<" "<<pose.roll<<"\n";
        }
    } catch(winrt::hresult_error const& e) {
        std::cerr<<winrt::to_string(e.message()); return 2;
    }
}
