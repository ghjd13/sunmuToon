#pragma once
#include "GltfModel.h"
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
    return {{"shift", t.shift}, {"toony", t.toony}, {"shadow", t.shadow}};
}

inline void save(const fs::path& file, const Settings& s) {
    Json j = {{"version", 1}, {"yaw", s.yaw}, {"pitch", s.pitch},
        {"light", s.light}, {"intensity", s.intensity}, {"global", encode(s.global)},
        {"outline", int(s.outline)}, {"rim", int(s.rim)}, {"matcap", int(s.matcap)},
        {"width", s.width}, {"rimGain", s.rimGain}, {"matcapGain", s.matcapGain},
        {"materials", Json::object()}};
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

inline void load(const fs::path& file, Settings& current) {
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
    if (j.at("version") != 1 || j.at("materials").size() != current.materials.size())
        throw std::runtime_error("Incompatible preset");
    Settings s;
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
    for (const auto& [key, unused] : current.materials)
        s.materials[key] = tone(j.at("materials").at(key));
    current = std::move(s);
}

class Editor {
    Settings defaults;
    fs::path directory;
    int slot = 0;
    std::string selected, status;
    bool visible = true;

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
    void frame(Settings& s) {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) visible = !visible;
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
                    toneControls(s.materials.at(selected));
                    if (ImGui::SmallButton("Reset material")) s.materials.at(selected) = {};
                    ImGui::PopID();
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
    void render() {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
};
}
