#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Shader.h"
#include "Camera.h"
#include "GltfModel.h"
#include "Animator.h"
#include "FaceAnimator.h"
#include "MicrophoneInput.h"

#include <iostream>
#include "Viewer.h"
#include "Renderer.h"
#include "Input.h"
#include "SpoutOutput.h"
#include <exception>
#include <cmath>
#include <string>

int main(int argc, char** argv)
{
    if (!glfwInit()) {
        std::cerr << "GLFW initialization failed\n";
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1280,720,"sunmuToon",nullptr,nullptr);

    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    glfwSwapInterval(1);
    glEnable(GL_DEPTH_TEST);
    // basic.frag performs the final sRGB conversion.
    glDisable(GL_FRAMEBUFFER_SRGB);

    int result = 0;

    try
    {
        Renderer renderer;
        std::string modelPath =
            (argc > 1)
            ? argv[1]
            : "models/test.vrm";

        std::cout << "Loading model: "
            << modelPath << '\n';

        sunmu::Viewer viewer(window, modelPath);
        LiveWindow outputWindow(window);
        SpoutOutput spout;
        auto& live=viewer.live;
        glm::ivec2 lastSize{1280,720};
        auto& camera = viewer.camera;
        auto& editor = viewer.editor;
        Animator animator;
        FaceAnimator faceAnimator;


        // ===== 마이크 초기화 =====
        MicrophoneInput microphone;

        // 기본 마이크 사용 시작
        bool microphoneEnabled = microphone.start();

        if (microphoneEnabled)
        {
            std::cout << "Microphone capture started\n";
        }
        else
        {
            std::cerr
                << "Microphone initialization failed. "
                << "Manual A-key lip sync is still available.\n";
        }

        Input input;
        float lastTime = static_cast<float>(glfwGetTime());
        while (!glfwWindowShouldClose(window))
        {
            glfwPollEvents();
            outputWindow.events(live);
            int width, height;
            glfwGetFramebufferSize(window, &width, &height);
            bool minimized=!width || !height || glfwGetWindowAttrib(window,GLFW_ICONIFIED);
            if (minimized && !live.output && !live.global && !live.spout) {
                glfwWaitEvents();
                lastTime = static_cast<float>(glfwGetTime());
                continue;
            }
            if(minimized) { width=lastSize.x; height=lastSize.y; }
            else lastSize={width,height};
            editor.beginFrame();
            live.keys();
            const float aspect = viewer.broadcast.aspect(width,height);
            if (viewer.loadPending(aspect)) {
                viewer.manualShapes={};
                animator = Animator{};
                faceAnimator = FaceAnimator{};
                lastTime = static_cast<float>(glfwGetTime());
            }
            auto& model = *viewer.model;
            auto& settings = model.settings;
            viewer.controls(aspect);
            viewer.broadcast.lockSize(live.locked,width,height);
            if(!live.locked) editor.frame(model);
            if(std::exchange(live.calibrate,false)) viewer.webcam.recenter();
            int preset=std::exchange(live.preset,-1);
            if(!live.locked && preset>=0) camera.preset(preset,aspect);
            if (viewer.resetPose) {
                animator = Animator{};
                faceAnimator = FaceAnimator{};
                model.getSkeleton().resetSprings();
            }


            // Delta Time
            float now = static_cast<float>(glfwGetTime());
            float deltaTime = glm::min(now - lastTime, 0.1f);
            lastTime = now;


            input.update(window, settings, deltaTime, microphone, microphoneEnabled,live.locked);
            auto& tracking=viewer.tracking;
            auto& diag=viewer.diag;
            diag.micOn=microphoneEnabled;
            diag.micAge=microphone.ageMs();
            tracking.updateMic(microphone.getRms(),microphoneEnabled && diag.micAge>=0 && diag.micAge<350,deltaTime);
            bool manualHead=input.yaw || input.pitch || input.roll;
            bool cameraHead=viewer.webcam.apply(input.yaw, input.pitch, input.roll);
            viewer.vmc.poll(glfwGetTime());
            bool localHead=manualHead || (tracking.cameraHead && cameraHead);
            bool vmcHead=!localHead && viewer.vmc.bones.contains("head");
            if(vmcHead)
                input.yaw=input.pitch=input.roll=0.f;
            animator.update(model.getSkeleton(), deltaTime, input.yaw, input.pitch, input.roll,
                            input.wave, settings.motion, &viewer.vmc, tracking.smoothing, localHead,
                            tracking.adaptive?tracking.beta:-1.f, cameraHead && !manualHead && !vmcHead);
            auto tracked=viewer.webcam.face();
            diag.head=manualHead?"Manual":vmcHead?"VMC":cameraHead?"Webcam":"Idle";
            diag.cameraFace=tracked.has_value();
            diag.manualFace=input.blink || input.mouth || input.happy;
            diag.vmcBlends=viewer.vmc.merge(tracked,tracking.cameraFace);
            viewer.lastShapes=tracked?tracked->arkit:ark::Frame{};
            float micWeight=tracking.mix(tracked);
            FaceWeights face = faceAnimator.update(deltaTime, input.blink, input.mouth,
                input.happy, micWeight,
                tracked ? &*tracked : nullptr);
            if(std::exchange(live.releaseShapes,false)) viewer.manualShapes={};
            for(int i=0;i<ark::Count;i++) if(viewer.manualShapes.present[i]) {
                if(i==ark::eyeBlinkLeft || i==ark::eyeBlinkRight) face.blink=0;
                if(i==ark::jawOpen) face.mouth=0;
                if(i==ark::mouthSmileLeft || i==ark::mouthSmileRight) face.happy=0;
                face.arkit.set(i,viewer.manualShapes.values[i]);
            }
            live.overrideFace(face);
            model.updateFace(face);
            renderer.draw(model,camera,width,height,viewer.broadcast);
            if(live.spout) {
                spout.highPerformance=live.spoutBridge;
                const auto& frame=*renderer.output;
                if(spout.send(frame.outputTexture,frame.size.x,frame.size.y)) {
                    if(live.spoutStatus.empty()) {
                        live.spoutStatus=spout.name()+(spout.cpu()?" (CPU)":" (GPU)");
                        live.spoutAdapter=spout.adapter();
                    }
                } else {
                    live.spout=false;
                    live.spoutStatus="Send failed - retry";
                }
            } else spout.stop();
            outputWindow.present(live,*renderer.output);
            editor.render();
            if(minimized) glfwWaitEventsTimeout(1.0/60);
            else glfwSwapBuffers(window);
        }

        // GPU 객체는 여기서 해제됨
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        result = -1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();

    return result;
}
