// Opt-in local camera + mic smoke test. No raw data is written.
#include "../Webcam.h"
#include "../MicrophoneInput.h"
#include "../Tracking.h"
#include <imgui.h>
#include <iostream>
#include <string_view>
using namespace std::chrono_literals;

int main(int argc,char** argv) {
    if(argc!=2 || std::string_view(argv[1])!="--check-devices") return 2;
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.DisplaySize={640,480};
    io.ConfigInputTrickleEventQueue=false;
    unsigned char* pixels;
    int width,height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    bool ok=true;
    for(int pass=1;pass<=2;++pass) {
        Webcam cam;
        MicrophoneInput mic;
        Tracking tracking;
        auto panel=[&](bool down) {
            io.AddMousePosEvent(15,15);
            io.AddMouseButtonEvent(0,down);
            ImGui::NewFrame();
            ImGui::SetNextWindowPos({0,0});
            ImGui::SetNextWindowSize({500,400});
            ImGui::Begin("Devices",nullptr,ImGuiWindowFlags_NoTitleBar);
            cam.panel();
            ImGui::End();
            ImGui::EndFrame();
        };
        panel(false);panel(false);panel(true);panel(false);
        bool started=mic.start();
        int samples=0,heads=0,faces=0,voices=0;
        float peak=0;
        for(int i=0;i<120;++i) {
            std::this_thread::sleep_for(50ms);
            float yaw=0,pitch=0,roll=0;
            heads+=cam.apply(yaw,pitch,roll);
            auto face=cam.face();
            faces+=face.has_value();
            float age=mic.ageMs();
            tracking.updateMic(mic.getRms(),started && age>=0 && age<350,.05f);
            samples+=tracking.enabled;
            voices+=tracking.open;
            peak=std::max(peak,tracking.rms);
        }
        mic.stop();
        std::cout<<"Pass "<<pass<<" polls 120 head "<<heads<<" expressions "<<faces
            <<" mic "<<samples<<" gate "<<voices<<" peak "<<peak<<" stopped "<<(mic.ageMs()<0)<<std::endl;
        ok=ok && heads && faces && samples && mic.ageMs()<0;
    }
    ImGui::DestroyContext();
    return ok?0:1;
}
