#pragma once
#include "Webcam.h"
#include "Vmc.h"
#include "Tracking.h"
#include "Broadcast.h"
#include "Live.h"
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
    void choose(bool image=false) {
        wchar_t file[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = glfwGetWin32Window(window);
        dialog.lpstrFilter = image ? L"PNG / JPEG\0*.png;*.jpg;*.jpeg\0" : L"VRM / GLB\0*.vrm;*.glb\0";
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
        broadcast.load();
        fit(camera, *model, width && height ? broadcast.aspect(width,height) : 16.f/9);
        restore(current, model->settings, camera);
        tracking.load();
        if(broadcast.mode==Broadcast::Image) pending=broadcast.image.path;
        glfwSetWindowUserPointer(w, this);
        glfwSetDropCallback(w, [](GLFWwindow* win, int count, const char** paths) {
            if (!count) return;
            auto& viewer = *static_cast<Viewer*>(glfwGetWindowUserPointer(win));
            if(viewer.live.locked) return;
            const std::string name(paths[0]);
            viewer.pending = std::u8string(name.begin(), name.end());
        });
    }
    ~Viewer() {
        tracking.save();
        broadcast.save();
        remember();
        glfwSetDropCallback(window, nullptr);
        glfwSetWindowUserPointer(window, nullptr);
    }
    bool loadPending(float aspect) {
        if(live.locked) pending.clear();
        if (pending.empty()) return false;
        try {
            auto file = fs::absolute(std::exchange(pending, fs::path{})).lexically_normal();
            if(BackgroundImage::supports(file)) {
                broadcast.openImage(file);
                error.clear();
                return false;
            }
            auto ext = file.extension().wstring();
            if (_wcsicmp(ext.c_str(), L".vrm") && _wcsicmp(ext.c_str(), L".glb"))
                throw std::runtime_error("Choose VRM, GLB, PNG, JPG or JPEG");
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
    struct Diagnostics {
        const char* head="Idle";
        bool cameraFace{}, manualFace{}, micOn{};
        int vmcBlends{};
        float micAge=-1;
    } diag;
    void diagnostics() {
        if(!ImGui::CollapsingHeader("Tracking diagnostics")) return;
        ImGui::Text("Head: %s",diag.head);
        ImGui::Text("Face inputs: %s",diag.cameraFace ?
            (diag.vmcBlends?"Webcam + VMC":"Webcam") : (diag.vmcBlends?"VMC":"None"));
        ImGui::Text("ARKit %d/52   Manual %d",int(lastShapes.present.count()),int(manualShapes.present.count()));
        if(diag.manualFace || live.reaction!=LiveControls::Clear)
            ImGui::TextDisabled("Expression hotkey active");
        ImGui::Separator();
        webcam.diagnostics();
        ImGui::Separator();
        vmc.diagnostics();
        ImGui::Separator();
        ImGui::Text("Mic: %s   RMS %.4f",!diag.micOn?"off":!tracking.enabled?"no data":
            tracking.open?"open":"gated",tracking.rms);
        if(diag.micAge>=0) ImGui::Text("Audio age %.0f ms",diag.micAge);
        ImGui::Text("Mouth: %s",tracking.mouthMode==1?"Mic first":
            tracking.mouthMode==2?"Face first":"Max of both");
        ImGui::TextDisabled("Age = time since local input");
    }
    Broadcast broadcast;
    LiveControls live;
    ark::Frame manualShapes;
    ark::Frame lastShapes;
    void expressionPanel() {
        if(!ImGui::CollapsingHeader("ARKit 52")) return;
        int mapped=0;
        for(int i=0;i<ark::Count;i++)
            if(!model->directShapes[i] && (model->mappedShapes[i] || model->fallback(i))) ++mapped;
        ImGui::Text("Input %d   D %d   M %d   - %d",int(lastShapes.present.count()),
            int(model->directShapes.count()),mapped,ark::Count-mapped-int(model->directShapes.count()));
        ImGui::TextDisabled("D direct / M mapped / - missing");
        ImGui::TextDisabled("Check to override. F4 releases.");
        if(ImGui::Button("Clear overrides")) manualShapes={};
        ImGui::BeginChild("##coefficients",{0,230});
        for(int i=0;i<ark::Count;i++) {
            ImGui::PushID(i);
            bool enabled=manualShapes.present[i];
            if(ImGui::Checkbox("##override",&enabled)) {
                manualShapes.present[i]=enabled;
                manualShapes.values[i]=lastShapes.values[i];
            }
            ImGui::SameLine();
            const char* type=model->directShapes[i]?"D":model->mappedShapes[i] || model->fallback(i)?"M":"-";
            ImGui::Text("%s %s",type,ark::names[i].data());
            if(enabled) {
                ImGui::SetNextItemWidth(-1);
                ImGui::SliderFloat("##value",&manualShapes.values[i],0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            } else if(lastShapes.present[i]) ImGui::ProgressBar(lastShapes.values[i],{-1,12});
            else ImGui::TextDisabled("No input");
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    void controls(float aspect) {
        resetPose=false;
        const auto& io = ImGui::GetIO();
        if (editor.shown()) {
            ImGui::SetNextWindowPos({io.DisplaySize.x-16,16}, ImGuiCond_Always, {1,0});
            ImGui::Begin("Camera", nullptr, ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
            live.panel();
            ImGui::Separator();
            if(live.locked) {
                ImGui::TextDisabled("Broadcast locked   F2 to unlock");
                ImGui::End();
                return;
            }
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
                broadcast.panel();
                if(std::exchange(broadcast.restoreImage,false)) pending=broadcast.image.path;
                if(std::exchange(broadcast.chooseImage,false)) choose(true);
                diagnostics();
                tracking.panel();
                expressionPanel();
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
        if (live.locked) return;
        if (editor.shown() && !error.empty()) {
            ImGui::SetNextWindowPos({io.DisplaySize.x*.5f, 16}, ImGuiCond_Always, {.5f,0});
            ImGui::Begin("File error", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar);
            ImGui::TextUnformatted(error.c_str());
            if (ImGui::Button("Dismiss")) error.clear();
            ImGui::End();
        }
        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(ImGuiKey_P,false)) resetPose=true;
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) choose();
        }
        if (io.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) return;
        auto d = io.MouseDelta;
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) camera.orbit(d.x, d.y);
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle))
            camera.pan(d.x, d.y, glm::max(1.f, glm::min(io.DisplaySize.y,io.DisplaySize.x/aspect)));
        if (io.MouseWheel != 0) camera.zoom(io.MouseWheel);
    }
};
}
