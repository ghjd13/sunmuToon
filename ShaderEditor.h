#pragma once
#include "GltfModel.h"
#include "Camera.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <cmath>

namespace sunmu {
using Settings = GltfModel::Settings;
using Tone = GltfModel::Tone;
using Mode = GltfModel::EffectMode;
using Json = nlohmann::json;
namespace fs = std::filesystem;

inline Json encode(const Tone& t) {
    return {{"shift", t.shift}, {"toony", t.toony}, {"shadow", t.shadow},
            {"role",int(t.role)},{"strength",t.strength},{"line",t.line},{"mask",t.mask}};
}

inline void save(const fs::path& file, const Settings& s, const Camera* camera = nullptr) {
    const auto& l = s.look;
    const auto& m = s.motion;
    Json j = {{"version", 3}, {"yaw", s.yaw}, {"pitch", s.pitch},
        {"motion",{{"idle",m.idle},{"springs",m.springs},{"breath",m.breath},
                   {"gaze",m.gaze},{"follow",m.follow}}},
        {"style",{{"enabled",s.styled},{"face",s.face},{"skin",s.skin},
                  {"hair",s.hair},{"eye",s.eye},{"sparkle",s.sparkle}}},
        {"look", {{"msaa", l.msaa}, {"ambientColor", l.ambientColor},
                  {"ambient", l.ambient}, {"exposure", l.exposure}, {"contrast", l.contrast},
                  {"saturation", l.saturation}, {"highlights", l.highlights}}},
        {"light", s.light}, {"intensity", s.intensity}, {"global", encode(s.global)},
        {"outline", int(s.outline)}, {"rim", int(s.rim)}, {"matcap", int(s.matcap)},
        {"width", s.width}, {"rimGain", s.rimGain}, {"matcapGain", s.matcapGain},
        {"materials", Json::object()}};
    if (camera) j["camera"] = camera->state();
    for (const auto& [name, tone] : s.materials)
        j["materials"][name] = encode(tone);
    fs::create_directories(file.parent_path());
    auto tmp = file;
    tmp += ".tmp";
    std::ofstream out(tmp);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << j.dump(2);
    out.close();
    fs::rename(tmp, file);
}

inline void load(const fs::path& file, Settings& current, Camera* camera = nullptr) {
    std::ifstream in(file);
    const Json j = Json::parse(in);
    auto number = [](const Json& v, float lo, float hi) {
        float x = v.get<float>();
        if (!v.is_number() || !std::isfinite(x) || x < lo || x > hi)
            throw std::runtime_error("Invalid preset value");
        return x;
    };
    auto mode = [&](const Json& v) {
        if (!v.is_number_integer()) throw std::runtime_error("Invalid effect mode");
        return Mode(int(number(v, 0, 2)));
    };
    auto tone = [&](const Json& t) {
        return Tone{number(t.at("shift"), -1, 1), number(t.at("toony"), -1, 1),
                    number(t.at("shadow"), 0, 1)};
    };
    if ((j.at("version") != 1 && j.at("version") != 2 && j.at("version") != 3) ||
        j.at("materials").size() != current.materials.size())
        throw std::runtime_error("Incompatible preset");
    Settings s;
    if (j.at("version")==3) {
        const auto& m=j.at("motion");
        s.motion={m.at("idle").get<bool>(),m.at("springs").get<bool>(),
                  number(m.at("breath"),0,2),number(m.at("gaze"),0,2),number(m.at("follow"),0,.5f)};
        const auto& style=j.at("style");
        s.styled=style.at("enabled").get<bool>();
        s.face=number(style.at("face"),0,1);
        s.skin=number(style.at("skin"),0,1);
        s.hair=number(style.at("hair"),0,1);
        s.eye=number(style.at("eye"),0,1);
        s.sparkle=number(style.at("sparkle"),0,1);
    } else {
        s.styled=false;
        s.motion.idle=s.motion.springs=false;
    }
    if (j.at("version") == 1) {
        s.look = GltfModel::Look::original();
    } else {
        const auto& src = j.at("look");
        auto& l = s.look;
        l.msaa = src.at("msaa").get<bool>();
        for (size_t i = 0; i < 3; ++i)
            l.ambientColor[i] = number(src.at("ambientColor").at(i), 0, 1);
        l.ambient = number(src.at("ambient"), 0, 1);
        l.exposure = number(src.at("exposure"), -3, 3);
        l.contrast = number(src.at("contrast"), .5f, 1.5f);
        l.saturation = number(src.at("saturation"), 0, 2);
        l.highlights = number(src.at("highlights"), 0, .95f);
    }
    s.yaw = number(j.at("yaw"), -180, 180);
    s.pitch = number(j.at("pitch"), -89, 89);
    s.intensity = number(j.at("intensity"), 0, 3);
    for (size_t i = 0; i < 3; ++i) s.light[i] = number(j.at("light").at(i), 0, 1);
    s.global = tone(j.at("global"));
    s.outline = mode(j.at("outline"));
    s.rim = mode(j.at("rim"));
    s.matcap = mode(j.at("matcap"));
    s.width = number(j.at("width"), .1f, 4);
    s.rimGain = number(j.at("rimGain"), 0, 4);
    s.matcapGain = number(j.at("matcapGain"), 0, 4);
    for (const auto& [key, previous] : current.materials) {
        const auto& src=j.at("materials").at(key);
        auto t=tone(src);
        t.role=previous.role;
        if(j.at("version")==3) {
            if(!src.at("role").is_number_integer()) throw std::runtime_error("Bad role");
            t.role=GltfModel::Role(int(number(src.at("role"),0,5)));
            t.strength=number(src.at("strength"),0,1);
            t.line=number(src.at("line"),0,2);
            t.mask=src.at("mask").get<bool>();
        }
        s.materials[key]=t;
    }
    if (camera) camera->restore(j.at("camera").get<Camera::State>());
    current = std::move(s);
}

class Editor {
    Settings defaults;
    fs::path directory;
    int slot = 0;
    std::string selected, status;
    bool visible = true;
    GLint samples = 0;

    static void slider(const char* label, float& value, float lo, float hi) {
        ImGui::SliderFloat(label, &value, lo, hi, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    static void toneControls(Tone& t) {
        slider("Shift", t.shift, -1, 1);
        slider("Toony", t.toony, -1, 1);
        slider("Shadow", t.shadow, 0, 1);
    }
    static void effect(const char* label, Mode& mode, const char* gain, float& value, float lo) {
        int i = int(mode);
        if (ImGui::Combo(label, &i, "VRM original\0Preview\0Off\0")) mode = Mode(i);
        ImGui::BeginDisabled(mode == Mode::Off);
        slider(gain, value, lo, 4);
        ImGui::EndDisabled();
    }
public:
    bool shown() const { return visible; }
    void setModel(const std::filesystem::path& path, const Settings& initial) {
        defaults = initial;
        directory = fs::path(".sunmu-presets") / path.filename();
        selected = defaults.materials.empty() ? "" : defaults.materials.begin()->first;
        status.clear();
        slot = 0;
    }
    Editor(GLFWwindow* window, const std::filesystem::path& path, const Settings& initial) {
        setModel(path, initial);
        glGetIntegerv(GL_MAX_SAMPLES, &samples);
        samples=glm::min(samples,4);
        std::cout << "Framebuffer samples: " << samples << '\n';
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 10;
        style.FrameRounding = 5;
        style.WindowPadding = {16, 14};
        style.FramePadding = {7, 5};
        style.ItemSpacing = {8, 7};
        style.Colors[ImGuiCol_WindowBg] = {.055f,.075f,.115f,.97f};
        style.Colors[ImGuiCol_SliderGrab] = {.32f,.85f,.78f,1};
        style.Colors[ImGuiCol_SliderGrabActive] = {.62f,1,.9f,1};
        if (!ImGui_ImplGlfw_InitForOpenGL(window, true) || !ImGui_ImplOpenGL3_Init("#version 330")) {
            if (ImGui::GetIO().BackendPlatformUserData) ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            throw std::runtime_error("ImGui initialization failed");
        }
    }
    ~Editor() {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }
    void beginFrame() {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) visible = !visible;
    }
    void frame(GltfModel& model) {
        auto& s=model.settings;
        if (!visible) return;
        auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({16,16}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({std::min(362.f, size.x-32), std::min(610.f, size.y-32)}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("SunmuToon   /   Shader studio    [F1]", &visible)) {
            ImGui::SetNextItemWidth(100);
            if (ImGui::Combo("##slot", &slot, "Slot 1\0Slot 2\0Slot 3\0")) status.clear();
            auto file = directory / (std::to_string(slot+1) + ".json");
            ImGui::SameLine();
            try {
                if (ImGui::Button("Save")) { save(file, s); status = "Saved"; }
                ImGui::SameLine();
                if (ImGui::Button("Load")) { load(file, s); status = "Loaded"; }
            } catch (const std::exception& e) {
                status = "Preset error - see console";
                std::cerr << file << ": " << e.what() << '\n';
            }
            ImGui::SameLine();
            if (ImGui::Button("Reset all")) { s = defaults; status = "VRM defaults"; }
            ImGui::TextDisabled("%s", status.empty() ? "Save replaces the selected slot" : status.c_str());
            ImGui::SeparatorText("LIGHT");
            slider("Yaw", s.yaw, -180, 180);
            slider("Pitch", s.pitch, -89, 89);
            ImGui::ColorEdit3("Tint", s.light.data(), ImGuiColorEditFlags_NoInputs);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(118);
            slider("Intensity", s.intensity, 0, 3);
            ImGui::SeparatorText("SHADING");
            if (ImGui::BeginTabBar("Tone")) {
                if (ImGui::BeginTabItem("Global")) {
                    ImGui::PushID("global");
                    toneControls(s.global);
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
                if (!selected.empty() && ImGui::BeginTabItem("Material")) {
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::BeginCombo("##part", selected.c_str())) {
                        for (const auto& [name, unused] : s.materials)
                            if (ImGui::Selectable(name.c_str(), selected == name)) selected = name;
                        ImGui::EndCombo();
                    }
                    ImGui::PushID(selected.c_str());
                    auto& t=s.materials.at(selected);
                    int role=int(t.role);
                    if (ImGui::Combo("Role",&role,"Base\0Face\0Skin\0Hair\0Iris\0Brow / lip\0"))
                        t.role=GltfModel::Role(role);
                    slider("Style mix",t.strength,0,1);
                    slider("Line scale",t.line,0,2);
                    if (t.role==GltfModel::Role::Face || t.role==GltfModel::Role::Hair) {
                        if (model.masks.contains(selected))
                            ImGui::Checkbox("Use mask", &t.mask);
                        else ImGui::TextDisabled("Optional mask: %s.png",selected.substr(0,selected.find(' ')).c_str());
                    }
                    toneControls(t);
                    if (ImGui::SmallButton("Reset material")) t = defaults.materials.at(selected);
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Character")) {
                    ImGui::Checkbox("Character shading",&s.styled);
                    ImGui::BeginDisabled(!s.styled);
                    slider("Face",s.face,0,1);
                    slider("Skin",s.skin,0,1);
                    slider("Hair shine",s.hair,0,1);
                    slider("Iris depth",s.eye,0,1);
                    slider("Eye glint",s.sparkle,0,1);
                    ImGui::EndDisabled();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::SeparatorText("EFFECTS");
            effect("Outline  O", s.outline, "Width", s.width, .1f);
            effect("Rim  F", s.rim, "Rim gain", s.rimGain, 0);
            effect("MatCap  C", s.matcap, "Cap gain", s.matcapGain, 0);
        }
        ImGui::End();
    }
    void quality(GltfModel::Look& look) {
        const auto& io = ImGui::GetIO();
        const float fps = io.Framerate;
        ImGui::TextColored({.42f,.91f,.83f,1.f}, "%.1f FPS    %.2f ms / frame",
                           fps, fps > 0 ? 1000.f / fps : 0.f);
        if (samples > 1) {
            ImGui::Checkbox("MSAA", &look.msaa);
            ImGui::SameLine();
            ImGui::TextDisabled("%dx available", samples);
        } else ImGui::TextDisabled("MSAA unavailable");
        ImGui::SeparatorText("AMBIENT LIGHT");
        ImGui::ColorEdit3("##ambientColor", look.ambientColor.data(), ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(134);
        slider("Strength", look.ambient, 0, 1);
        ImGui::SeparatorText("COLOR");
        ImGui::PushItemWidth(153);
        slider("Exposure EV", look.exposure, -3, 3);
        slider("Contrast", look.contrast, .5f, 1.5f);
        slider("Saturation", look.saturation, 0, 2);
        slider("Highlights", look.highlights, 0, .95f);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Higher values soften bright areas.");
        ImGui::PopItemWidth();
        if (ImGui::Button("Original", {110,0})) look = GltfModel::Look::original();
        ImGui::SameLine();
        if (ImGui::Button("Defaults", {110,0})) look = {};
    }
    bool motion(GltfModel& model) {
        auto& m=model.settings.motion;
        ImGui::Checkbox("Idle",&m.idle);
        ImGui::SameLine();
        auto count=model.getSkeleton().springCount();
        ImGui::BeginDisabled(!count);
        ImGui::Checkbox("Springs",&m.springs);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%zu joints",count);
        ImGui::BeginDisabled(!m.idle);
        ImGui::PushItemWidth(145);
        slider("Breathing",m.breath,0,2);
        slider("Gaze",m.gaze,0,2);
        slider("Follow",m.follow,0,.5f);
        ImGui::PopItemWidth();
        ImGui::EndDisabled();
        return ImGui::Button("Reset pose   P");
    }
    void render() {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
};
}
