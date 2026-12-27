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

    GLFWwindow* window = nullptr;
    for (int requested : {4, 2, 0}) {
        glfwWindowHint(GLFW_SAMPLES, requested);
        window = glfwCreateWindow(1280, 720, "sunmuToon", nullptr, nullptr);
        if (window) break;
    }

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
            int width, height;
            glfwGetFramebufferSize(window, &width, &height);
            if (!width || !height) {
                glfwWaitEvents();
                lastTime = static_cast<float>(glfwGetTime());
                continue;
            }
            const float aspect = float(width) / height;
            if (viewer.loadPending(aspect)) {
                animator = Animator{};
                faceAnimator = FaceAnimator{};
                lastTime = static_cast<float>(glfwGetTime());
            }
            auto& model = *viewer.model;
            auto& settings = model.settings;
            editor.frame(model);
            viewer.controls(aspect);
            if (viewer.resetPose) {
                animator = Animator{};
                faceAnimator = FaceAnimator{};
                model.getSkeleton().resetSprings();
            }


            // Delta Time
            float now = static_cast<float>(glfwGetTime());
            float deltaTime = glm::min(now - lastTime, 0.1f);
            lastTime = now;


            input.update(window, settings, deltaTime, microphone, microphoneEnabled);
            auto& tracking=viewer.tracking;
            tracking.updateMic(microphone.getRms(),microphoneEnabled && microphone.receiving());
            bool manualHead=input.yaw || input.pitch || input.roll;
            bool cameraHead=viewer.webcam.apply(input.yaw, input.pitch, input.roll);
            viewer.vmc.poll(glfwGetTime());
            bool localHead=manualHead || (tracking.cameraHead && cameraHead);
            if(!localHead && viewer.vmc.bones.contains("head"))
                input.yaw=input.pitch=input.roll=0.f;
            animator.update(model.getSkeleton(), deltaTime, input.yaw, input.pitch, input.roll,
                            input.wave, settings.motion, &viewer.vmc, tracking.smoothing, localHead);
            auto tracked=viewer.webcam.face();
            if(!tracking.cameraFace || !tracked) viewer.vmc.merge(tracked);
            float micWeight=tracking.mix(tracked);
            const FaceWeights face = faceAnimator.update(deltaTime, input.blink, input.mouth,
                input.happy, micWeight,
                tracked ? &*tracked : nullptr);
            model.updateFace(face.blink, face.mouth, face.happy);
            renderer.draw(model, camera, width, height);
            editor.render();
            glfwSwapBuffers(window);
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
