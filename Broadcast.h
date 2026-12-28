#pragma once
#include "BackgroundImage.h"
#include <imgui.h>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <algorithm>

struct Broadcast {
    enum Mode { Studio, Green, Blue, Magenta, Custom, Image, Transparent };
    struct Layout {
        int fit=0;
        float zoom=1,x=0,y=0,brightness=1;
    } layout;
    int resolution=0;
    glm::ivec2 frozenSize{};
    void lockSize(bool locked,int w,int h) {
        if(!locked) frozenSize={};
        else if(!frozenSize.x) frozenSize=size(w,h);
    }
    bool capture=false;
    std::string captureStatus;
    glm::ivec2 size(int w,int h) const {
        if(frozenSize.x) return frozenSize;
        switch(resolution) {
            case 1: return {1280,720};
            case 2: return {1920,1080};
            case 3: return {720,1280};
            case 4: return {1080,1920};
            default: return {w,h};
        }
    }
    float aspect(int w,int h) const {
        auto s=size(w,h);
        return float(s.x)/s.y;
    }
    glm::vec4 transform(float aspect) const {
        float r=aspect*image.height/image.width;
        glm::vec2 scale(1);
        if(layout.fit==0) scale={glm::min(1.f,r),glm::min(1.f,1.f/r)};
        if(layout.fit==1) scale={glm::max(1.f,r),glm::max(1.f,1.f/r)};
        return {scale/layout.zoom,layout.x,layout.y};
    }
    BackgroundImage image;
    bool chooseImage=false, restoreImage=false;
    void openImage(const std::filesystem::path& path) {
        image.open(path);
        mode=Image;
    }
    int mode=Studio;
    float custom[3]{.12f,.15f,.22f};
    static constexpr auto file=".sunmu-presets/broadcast.json";

    glm::vec3 color() const {
        switch(mode) {
            case Green: return {0,1,0};
            case Blue: return {0,0,1};
            case Magenta: return {1,0,1};
            case Custom: return {custom[0],custom[1],custom[2]};
            default: return {.12f,.15f,.22f};
        }
    }
    void panel() {
        if(!ImGui::CollapsingHeader("Broadcast")) return;
        ImGui::PushID("broadcast");
        ImGui::SetNextItemWidth(150);
        ImGui::Combo("Output",&resolution,"Window\0" "1280 x 720\0" "1920 x 1080\0" "720 x 1280\0" "1080 x 1920\0");
        if(ImGui::Button("Save PNG")) capture=true;
        ImGui::SameLine();
        ImGui::TextDisabled("Output without UI");
        if(!captureStatus.empty()) ImGui::TextWrapped("%s",captureStatus.c_str());
        ImGui::SetNextItemWidth(150);
        if(ImGui::Combo("Background",&mode,"Studio\0Green\0Blue\0Magenta\0Custom\0Image\0Transparent\0") &&
           mode==Image && !image.texture && !image.path.empty()) restoreImage=true;
        if(mode==Transparent) {
            ImGui::TextDisabled("Checkerboard is preview only");
            ImGui::PopID();
            return;
        }
        if(ImGui::Button("Open image")) chooseImage=true;
        ImGui::SameLine();
        ImGui::TextDisabled("or drop PNG / JPG");
        if(mode==Image) {
            if(image.texture) {
                const auto name=image.path.filename().u8string();
                ImGui::Text("%d x %d",image.width,image.height);
                ImGui::TextWrapped("%s",reinterpret_cast<const char*>(name.c_str()));
                ImGui::PushItemWidth(145);
                ImGui::Combo("Fit",&layout.fit,"Cover\0Contain\0Stretch\0");
                auto slider=[](const char* name,float& v,float a,float b){
                    ImGui::SliderFloat(name,&v,a,b,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                };
                slider("Zoom",layout.zoom,.25f,4);
                slider("Move X",layout.x,-1,1);
                slider("Move Y",layout.y,-1,1);
                slider("Brightness",layout.brightness,0,2);
                ImGui::PopItemWidth();
                if(ImGui::Button("Reset image")) layout={};
            } else ImGui::TextDisabled("No image loaded");
            ImGui::PopID();
            return;
        }
        if(mode==Custom) {
            ImGui::SetNextItemWidth(210);
            ImGui::ColorEdit3("RGB",custom,ImGuiColorEditFlags_Uint8|ImGuiColorEditFlags_NoOptions);
        }
        auto c=color();
        ImGui::ColorButton("##swatch",{c.x,c.y,c.z,1},ImGuiColorEditFlags_NoTooltip);
        ImGui::SameLine();
        ImGui::Text("#%02X%02X%02X",int(std::round(c.x*255)),int(std::round(c.y*255)),int(std::round(c.z*255)));
        ImGui::SameLine();
        ImGui::TextDisabled("F1  Toggle UI");
        ImGui::PopID();
    }
    void load(const std::filesystem::path& path=file) {
        std::ifstream in(path);
        if(!in) return;
        try {
            auto j=nlohmann::json::parse(in);
            Broadcast next;
            next.mode=j.at("mode").get<int>();
            if(next.mode<Studio || next.mode>Transparent) return;
            next.resolution=std::clamp(j.value("resolution",0),0,4);
            next.layout.fit=std::clamp(j.value("fit",0),0,2);
            next.layout.zoom=std::clamp(j.value("zoom",1.f),.25f,4.f);
            next.layout.x=std::clamp(j.value("x",0.f),-1.f,1.f);
            next.layout.y=std::clamp(j.value("y",0.f),-1.f,1.f);
            next.layout.brightness=std::clamp(j.value("brightness",1.f),0.f,2.f);
            const auto& rgb=j.at("rgb");
            if(!rgb.is_array() || rgb.size()!=3) return;
            for(int i=0;i<3;++i) {
                float v=rgb.at(i).get<float>();
                if(!(v>=0 && v<=1)) return;
                next.custom[i]=v;
            }
            auto name=j.value("image",std::string{});
            next.image.path=std::u8string(name.begin(),name.end());
            *this=std::move(next);
        } catch(const std::exception& e) { std::cerr<<"Broadcast load failed: "<<e.what()<<'\n'; }
    }
    void save(const std::filesystem::path& path=file) const {
        try {
            if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
            std::ofstream out;
            out.exceptions(std::ios::failbit|std::ios::badbit);
            out.open(path);
            auto name=image.path.u8string();
            out<<nlohmann::json{{"mode",mode},{"image",std::string(name.begin(),name.end())},
                {"resolution",resolution},{"fit",layout.fit},{"zoom",layout.zoom},
                {"x",layout.x},{"y",layout.y},{"brightness",layout.brightness},
                {"rgb",{custom[0],custom[1],custom[2]}}}.dump(2);
            out.close();
        } catch(const std::exception& e) { std::cerr<<"Broadcast save failed: "<<e.what()<<'\n'; }
    }
};
