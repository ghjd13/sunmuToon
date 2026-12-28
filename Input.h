#pragma once
#include "GltfModel.h"
#include "MicrophoneInput.h"
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <cmath>
#include <iostream>

struct Input {
    float yaw{}, pitch{}, roll{};
    bool blink{}, mouth{}, happy{}, wave{};

    void update(GLFWwindow* window, GltfModel::Settings& s, float dt,
                MicrophoneInput& mic, bool& enabled, bool locked=false) {
        *this = {};
        if (ImGui::GetIO().WantCaptureKeyboard) return;
        auto down = [](ImGuiKey key){ return ImGui::IsKeyDown(key); };
        auto edge = [](ImGuiKey key){ return ImGui::IsKeyPressed(key, false); };
        auto cycle = [](GltfModel::EffectMode& value) {
            using Mode = GltfModel::EffectMode;
            value = value==Mode::Material ? Mode::Preview :
                    value==Mode::Preview ? Mode::Off : Mode::Material;
        };
        if (!locked && edge(ImGuiKey_Escape)) glfwSetWindowShouldClose(window, true);
        if (edge(ImGuiKey_M)) {
            if (enabled) { mic.stop(); enabled=false; }
            else enabled=mic.start();
            std::cout << (enabled ? "Microphone ON\n" : "Microphone OFF\n");
        }
        if (!locked && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyAlt) {
            if (edge(ImGuiKey_O)) cycle(s.outline);
            if (edge(ImGuiKey_F)) cycle(s.rim);
            if (edge(ImGuiKey_C)) cycle(s.matcap);
            s.yaw=std::remainder(s.yaw+75.f*dt*(down(ImGuiKey_L)-down(ImGuiKey_J)),360.f);
            s.pitch=glm::clamp(s.pitch+75.f*dt*(down(ImGuiKey_I)-down(ImGuiKey_K)),-89.f,89.f);
            if (down(ImGuiKey_R)) { s.yaw=-26.565f; s.pitch=50.f; }
        }
        yaw=25.f*(down(ImGuiKey_LeftArrow)-down(ImGuiKey_RightArrow));
        pitch=15.f*(down(ImGuiKey_UpArrow)-down(ImGuiKey_DownArrow));
        roll=12.f*(down(ImGuiKey_Q)-down(ImGuiKey_E));
        blink=down(ImGuiKey_B);
        mouth=down(ImGuiKey_A);
        happy=down(ImGuiKey_H);
        wave=down(ImGuiKey_Space);
    }
};
