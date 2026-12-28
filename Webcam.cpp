#define NOMINMAX
#include "Webcam.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Capture.h>
#include <winrt/Windows.Media.Capture.Frames.h>
#include "Landmarks.h"
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.MediaProperties.h>
#pragma comment(lib, "windowsapp.lib")

using namespace winrt::Windows::Media::Capture;
using namespace winrt::Windows::Media::Capture::Frames;

using namespace winrt::Windows::Graphics::Imaging;
using namespace std::chrono_literals;

void Webcam::capture(std::stop_token stop) {
    tracking::YuNet detector;
    std::optional<tracking::Landmarks> mesh;
    bool failed=false;
    MediaCaptureInitializationSettings settings;
    settings.StreamingCaptureMode(StreamingCaptureMode::Video);
    settings.MemoryPreference(MediaCaptureMemoryPreference::Cpu);
    settings.SharingMode(MediaCaptureSharingMode::SharedReadOnly);
    MediaCapture camera;
    camera.InitializeAsync(settings).get();
    if (stop.stop_requested()) return;
    MediaFrameSource source{nullptr};
    for (auto entry : camera.FrameSources()) {
        auto info=entry.Value().Info();
        if (info.SourceKind()!=MediaFrameSourceKind::Color) continue;
        if (info.MediaStreamType()==MediaStreamType::VideoPreview) source=entry.Value();
        if (info.MediaStreamType()==MediaStreamType::VideoRecord) {
            source=entry.Value();
            break;
        }
    }
    if (!source) { status="No color camera"; return; }
    auto reader=camera.CreateFrameReaderAsync(source,
        winrt::Windows::Media::MediaProperties::MediaEncodingSubtypes::Bgra8()).get();
    if (reader.StartAsync().get()!=MediaFrameReaderStartStatus::Success) {
        status="Camera busy or unsupported"; return;
    }
    status="Searching";
    auto received=Clock::now();
    while (!stop.stop_requested()) {
        std::this_thread::sleep_for(10ms);
        auto frame=reader.TryAcquireLatestFrame();
        if (!frame) {
            if (Clock::now()-received>3s) { status="Camera lost"; break; }
            continue;
        }
        received=Clock::now();
        auto video=frame.VideoMediaFrame();
        auto bitmap=video ? video.SoftwareBitmap() : nullptr;
        if (!bitmap) { status="Unsupported frame"; break; }
        HeadPose pose;
        bool found=detector.detect(tracking::VideoFrame::CreateWithSoftwareBitmap(bitmap),pose);
        if (!found) {
            status="Searching";
            continue;
        }
        Expression e;
        bool valid=false;
        if (trackExpressions && !failed) {
            try {
                if (!mesh) mesh.emplace();
                valid=mesh->measure(detector,e);
            } catch (const winrt::hresult_error&) { failed=true; }
        }
        std::lock_guard lock(mutex);
        inferenceMs=std::chrono::duration<float,std::milli>(Clock::now()-received).count();
        position.sample(pose,received);
        if (valid && trackExpressions) expressions.sample(e,received);
        status=failed && trackExpressions ? "Pose only (model error)" :
               valid && mesh->unavailable ? "Basic expressions" : "Tracking";
    }
    reader.StopAsync().get();
    camera.Close();
}

void Webcam::panel() {
    bool active=running.load();
    if (active && worker.get_stop_token().stop_requested()) {
        ImGui::TextDisabled("Webcam stopping...");
        return;
    }
    if (ImGui::Checkbox("Webcam",&active)) {
        if (active) {
            position={};
            expressions={};
            status="Starting";
            running=true;
            worker=std::jthread([this](std::stop_token stop){
                try {
                    winrt::init_apartment();
                    try { capture(stop); }
                    catch (const winrt::hresult_access_denied&) { status="Permission denied"; }
                    catch (...) { status="Camera unavailable"; }
                    winrt::uninit_apartment();
                } catch (...) { status="Initialization failed"; }
                if (stop.stop_requested()) status="Off";
                running=false;
            });
        } else worker.request_stop();
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(status.load());
    if (active) {
        ImGui::Checkbox("Flip X",&flipX);
        ImGui::SameLine();
        ImGui::Checkbox("Flip Y",&flipY);
        bool enabled=trackExpressions.load();
        if (ImGui::Checkbox("Expressions",&enabled)) {
            std::lock_guard lock(mutex);
            trackExpressions=enabled;
            expressions={};
        }
        if (enabled) {
            if (auto f=face())
                ImGui::Text("Eyes %.2f / %.2f   Jaw %.2f",
                    std::max(f->blink,f->arkit.values[ark::eyeBlinkLeft]),
                    std::max(f->blink,f->arkit.values[ark::eyeBlinkRight]),
                    std::max(f->mouth,f->arkit.values[ark::jawOpen]));
            else ImGui::TextDisabled("Look forward with eyes open");
        }
    }
    if (active && ImGui::Button("Recenter face")) recenter();
}

void Webcam::recenter() {
    std::lock_guard lock(mutex);
    position.calibrated=false;
    expressions={};
}

std::optional<FaceWeights> Webcam::face() {
    if (!trackExpressions || !running || worker.get_stop_token().stop_requested()) return {};
    std::lock_guard lock(mutex);
    return expressions.read(Clock::now());
}

bool Webcam::apply(float& yaw, float& pitch,float& roll) {
    if (!running || worker.get_stop_token().stop_requested()) return false;
    std::lock_guard lock(mutex);
    auto now=Clock::now();
    if(!position.calibrated || now-position.last>350ms) return false;
    position.apply(yaw,pitch,roll,now,flipX,flipY);
    return true;
}

void Webcam::diagnostics() {
    ImGui::Text("Camera: %s",status.load());
    if (!running || worker.get_stop_token().stop_requested()) return;
    std::lock_guard lock(mutex);
    auto now=Clock::now();
    if(position.calibrated) {
        auto age=std::chrono::duration<float,std::milli>(now-position.last).count();
        ImGui::Text("Pose age %.0f ms   AI %.1f ms",age,inferenceMs);
    }
    if(!trackExpressions) ImGui::TextDisabled("Expressions off");
    else if(expressions.samples<6) ImGui::Text("Calibration %d/6",expressions.samples);
    else {
        auto age=std::chrono::duration<float,std::milli>(now-expressions.last).count();
        ImGui::Text("Face age %.0f ms  %s",age,age>220?"stale":"valid");
    }
}
