#pragma once
#include "Webcam.h"
#include "Vmc.h"
#include "Tracking.h"
#include "Camera.h"
#include "ShaderEditor.h"
#include <utility>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <commdlg.h>
#pragma comment(lib, "Comdlg32.lib")

namespace sunmu {
class Viewer {
    struct Session { Settings settings; Camera camera; };
    std::map<fs::path, Session> sessions;
    fs::path current;
    std::string error;
    GLFWwindow* window;
    static fs::path sessionFile(const fs::path& modelPath) {
        // Keep identically named models in different folders independent.
        std::uint64_t key = 14695981039346656037ull;
        for (auto c : modelPath.generic_u8string()) {
            key ^= c;
            key *= 1099511628211ull;
        }
        return fs::path(".sunmu-presets") / "sessions" / (std::to_string(key)+".json");
    }
    void remember() const noexcept {
        try { save(sessionFile(current), model->settings, &camera); }
        catch (const std::exception& e) { std::cerr << "Session save failed: " << e.what() << '\n'; }
    }
    static void restore(const fs::path& path, Settings& settings, Camera& camera) {
        try {
            auto file = sessionFile(path);
            if (fs::exists(file)) load(file, settings, &camera);
        } catch (const std::exception& e) {
            std::cerr << "Ignoring incompatible session: " << e.what() << '\n';
        }
    }

    static void fit(Camera& camera, GltfModel& model, float aspect) {
        auto& skeleton = model.getSkeleton();
        int node = skeleton.humanoidNodeIndex("head");
        glm::vec3 head{};
        if (node >= 0) head = glm::vec3(skeleton.worldTransform(node)[3]);
        camera.fit(model.boundsMin, model.boundsMax, node >= 0 ? &head : nullptr, aspect,
                   skeleton.isVrm0());
    }
    void choose() {
        wchar_t file[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = glfwGetWin32Window(window);
        dialog.lpstrFilter = L"VRM / GLB\0*.vrm;*.glb\0";
        dialog.lpstrFile = file;
        dialog.nMaxFile = 32768;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&dialog)) pending = file;
        else if (CommDlgExtendedError()) error = "File dialog failed";
    }
public:
    bool resetPose = false;
    fs::path pending;
    std::unique_ptr<GltfModel> model;
    Camera camera;
    Editor editor;

    Viewer(GLFWwindow* w, const std::filesystem::path& path)
        : current(fs::absolute(path).lexically_normal()), window(w),
          model(std::make_unique<GltfModel>(path)), editor(w, path, model->settings) {
        int width, height;
        glfwGetFramebufferSize(w, &width, &height);
        fit(camera, *model, width && height ? float(width)/height : 16.f/9);
        restore(current, model->settings, camera);
        tracking.load();
        glfwSetWindowUserPointer(w, this);
        glfwSetDropCallback(w, [](GLFWwindow* win, int count, const char** paths) {
            if (!count) return;
            auto& viewer = *static_cast<Viewer*>(glfwGetWindowUserPointer(win));
            const std::string name(paths[0]);
            viewer.pending = std::u8string(name.begin(), name.end());
        });
    }
    ~Viewer() {
        tracking.save();
        remember();
        glfwSetDropCallback(window, nullptr);
        glfwSetWindowUserPointer(window, nullptr);
    }
    bool loadPending(float aspect) {
        if (pending.empty()) return false;
        try {
            auto file = fs::absolute(std::exchange(pending, fs::path{})).lexically_normal();
            auto ext = file.extension().wstring();
            if (_wcsicmp(ext.c_str(), L".vrm") && _wcsicmp(ext.c_str(), L".glb"))
                throw std::runtime_error("Choose a VRM or GLB file");
            auto next = std::make_unique<GltfModel>(file);
            Camera nextCamera;
            fit(nextCamera, *next, aspect);
            remember();
            sessions[current] = {model->settings, camera};
            auto original = next->settings;
            if (auto it = sessions.find(file); it != sessions.end()) {
                auto& saved = it->second;
                auto materials = original.materials;
                for (auto& [name, tone] : materials)
                    if (saved.settings.materials.contains(name)) tone = saved.settings.materials.at(name);
                next->settings = saved.settings;
                next->settings.materials = std::move(materials);
                nextCamera = saved.camera;
            } else restore(file,next->settings,nextCamera);
            editor.setModel(file, original);
            model.swap(next);
            current.swap(file);
            camera = nextCamera;
            error.clear();
            return true;
        } catch (const std::exception& e) {
            std::cerr << "Model open failed: " << e.what() << '\n';
            error = std::string("Open failed: ") + e.what();
            return false;
        }
    }
    Webcam webcam;
    Vmc vmc;
    Tracking tracking;
    void controls(float aspect) {
        resetPose=false;
        const auto& io = ImGui::GetIO();
        if (editor.shown()) {
            ImGui::SetNextWindowPos({io.DisplaySize.x-16,16}, ImGuiCond_Always, {1,0});
            ImGui::Begin("Camera", nullptr, ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
            if (ImGui::Button("Open model")) choose();
            ImGui::SameLine();
            ImGui::TextDisabled("or drop VRM / GLB");
            ImGui::Separator();
            if (ImGui::Button("1  Full")) camera.preset(0, aspect);
            ImGui::SameLine();
            if (ImGui::Button("2  Upper")) camera.preset(1, aspect);
            ImGui::SameLine();
            if (ImGui::Button("3  Face")) camera.preset(2, aspect);
            ImGui::TextDisabled("Left drag   Orbit    |   Wheel   Zoom");
            ImGui::TextDisabled("Right or middle drag   Pan");
            webcam.panel();
            vmc.panel();
            const float nextY = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() + 12;
            ImGui::End();
            ImGui::SetNextWindowPos({io.DisplaySize.x-16,nextY}, ImGuiCond_Always, {1,0});
            const bool compact = io.DisplaySize.y-nextY < 535;
            ImGui::SetNextWindowSize({290, glm::clamp(io.DisplaySize.y-nextY-16, 80.f, compact?520.f:333.f)});
            if (ImGui::Begin("Render settings", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
            {
                tracking.panel();
                editor.quality(model->settings.look);
                if (compact) {
                    ImGui::SeparatorText("MOTION");
                    resetPose=editor.motion(*model);
                }
            }
            ImGui::End();
            if (!compact) {
                ImGui::SetNextWindowPos({io.DisplaySize.x-16,nextY+341}, ImGuiCond_Always, {1,0});
                ImGui::SetNextWindowSize({290,194});
                if (ImGui::Begin("Motion",nullptr,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove))
                    resetPose=editor.motion(*model);
                ImGui::End();
            }
        }
        if (!error.empty()) {
            ImGui::SetNextWindowPos({io.DisplaySize.x*.5f, 16}, ImGuiCond_Always, {.5f,0});
            ImGui::Begin("Model error", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
            ImGui::TextUnformatted(error.c_str());
            if (ImGui::Button("Dismiss")) error.clear();
            ImGui::End();
        }
        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(ImGuiKey_P,false)) resetPose=true;
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) choose();
            if (ImGui::IsKeyPressed(ImGuiKey_1, false)) camera.preset(0, aspect);
            if (ImGui::IsKeyPressed(ImGuiKey_2, false)) camera.preset(1, aspect);
            if (ImGui::IsKeyPressed(ImGuiKey_3, false)) camera.preset(2, aspect);
        }
        if (io.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) return;
        auto d = io.MouseDelta;
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) camera.orbit(d.x, d.y);
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle))
            camera.pan(d.x, d.y, glm::max(1.f, io.DisplaySize.y));
        if (io.MouseWheel != 0) camera.zoom(io.MouseWheel);
    }
};
}
