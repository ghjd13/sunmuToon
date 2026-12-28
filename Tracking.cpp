#include "Tracking.h"
#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {
constexpr auto path=".sunmu-presets/tracking.json";
}
void Tracking::load() {
    std::ifstream file(path);
    if (!file) return;
    try {
        auto j=nlohmann::json::parse(file);
        Tracking t;
        t.cameraHead=j.value("cameraHead",false);
        t.cameraFace=j.value("cameraFace",false);
        t.adaptive=j.value("adaptive",true);
        t.beta=std::clamp(j.value("beta",.055f),0.f,.2f);
        t.mouthMode=std::clamp(j.value("mouthMode",0),0,2);
        t.gain=std::clamp(j.value("gain",1.f),.1f,5.f);
        t.gate=std::clamp(j.value("gate",.008f),0.f,.1f);
        t.closeGate=std::clamp(j.value("closeGate",t.gate*.625f),0.f,t.gate);
        t.attackMs=std::clamp(j.value("attackMs",25.f),0.f,200.f);
        t.releaseMs=std::clamp(j.value("releaseMs",110.f),0.f,500.f);
        t.smoothing=std::clamp(j.value("smoothing",100.f),0.f,300.f);
        *this=t;
    } catch(const std::exception& e) { std::cerr<<"Tracking load failed: "<<e.what()<<'\n'; }
}
void Tracking::save() const {
    try {
        std::filesystem::create_directories(".sunmu-presets");
        std::ofstream out;
        out.exceptions(std::ios::failbit|std::ios::badbit);
        out.open(path);
        out<<nlohmann::json{{"cameraHead",cameraHead},{"cameraFace",cameraFace},
            {"adaptive",adaptive},{"beta",beta},
            {"mouthMode",mouthMode},{"gain",gain},{"gate",gate},{"closeGate",closeGate},
            {"attackMs",attackMs},{"releaseMs",releaseMs},{"smoothing",smoothing}}.dump(2);
        out.close();
    } catch(const std::exception& e) { std::cerr<<"Tracking save failed: "<<e.what()<<'\n'; }
}
void Tracking::panel() {
    if(!ImGui::CollapsingHeader("Tracking & audio")) return;
    ImGui::TextDisabled("VMC first unless checked");
    ImGui::Checkbox("Prefer webcam head",&cameraHead);
    ImGui::Checkbox("Prefer webcam face",&cameraFace);
    ImGui::PushItemWidth(140);
    ImGui::Combo("Mouth",&mouthMode,"Max of both\0Mic first\0Face first\0");
    ImGui::SliderFloat("Smoothing",&smoothing,0,300,"%.0f ms",ImGuiSliderFlags_AlwaysClamp);
    ImGui::BeginDisabled(smoothing<=0);
    ImGui::Checkbox("Adaptive (One Euro)",&adaptive);
    if(adaptive) {
        ImGui::SliderFloat("Response",&beta,0,.2f,"%.3f",ImGuiSliderFlags_AlwaysClamp);
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Higher values follow fast turns more closely.");
    }
    ImGui::EndDisabled();
    ImGui::SliderFloat("Mic gain",&gain,.1f,5.f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Gate open",&gate,0,.1f,"%.4f",ImGuiSliderFlags_AlwaysClamp);
    closeGate=std::min(closeGate,gate);
    ImGui::SliderFloat("Gate close",&closeGate,0,gate,"%.4f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Mic attack",&attackMs,0,200,"%.0f ms",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Mic release",&releaseMs,0,500,"%.0f ms",ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopItemWidth();
    ImGui::Text("M  Mic %s   RMS %.4f",!enabled?"off":open?"open":"gated",rms);
    ImGui::ProgressBar(weight,ImVec2(-1,0),"Mic mouth");
    if(ImGui::Button("Reset tracking settings")) *this=Tracking{};
}
