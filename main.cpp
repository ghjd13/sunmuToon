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

    GLFWwindow* window = glfwCreateWindow(
        1280, 720, "sunmuToon", nullptr, nullptr
    );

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

    int result = 0;

    try
    {
        GLint maxBlockBytes = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &maxBlockBytes);
        constexpr GLint paletteBytes = sizeof(Skeleton::Palette);
        if (maxBlockBytes < paletteBytes)
            throw std::runtime_error("Skinning requires " + std::to_string(paletteBytes) +
                " UBO bytes, GPU supports " + std::to_string(maxBlockBytes));

        Shader shader(
            "shaders/basic.vert",
            "shaders/basic.frag"
        );
        const GLuint block = glGetUniformBlockIndex(shader.ID, "SkinMatrices");
        if (block == GL_INVALID_INDEX)
            throw std::runtime_error("SkinMatrices uniform block not found");
        GLint blockBytes = 0;
        glGetActiveUniformBlockiv(shader.ID, block, GL_UNIFORM_BLOCK_DATA_SIZE, &blockBytes);
        if (blockBytes != paletteBytes)
            throw std::runtime_error("SkinMatrices size mismatch: shader " +
                std::to_string(blockBytes) + ", CPU " + std::to_string(paletteBytes));
        glUniformBlockBinding(shader.ID, block, 0);
        std::cout << "Skinning: " << Skeleton::MaxJoints << " joints, UBO "
                  << blockBytes << " bytes, GPU limit " << maxBlockBytes << " bytes\n";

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

        // M키의 중복 입력을 방지
        bool previousMPressed = false;


        float lastTime = static_cast<float>(glfwGetTime());

        using Mode = GltfModel::EffectMode;
        auto keyState = [&](int key) {
            return ImGui::GetIO().WantCaptureKeyboard ? GLFW_RELEASE : glfwGetKey(window, key);
        };
        bool prevO = false, prevRim = false, prevC = false;
        auto pressed = [&](int key, bool& previous) {
            bool down = keyState(key) == GLFW_PRESS;
            bool trigger = down && !previous;
            previous = down;
            return trigger;
        };
        auto cycle = [](Mode& mode, const char* label) {
            mode = mode == Mode::Material ? Mode::Preview :
                   mode == Mode::Preview ? Mode::Off : Mode::Material;
            std::cout << label << (mode == Mode::Preview ? " preview" :
                mode == Mode::Off ? " off" : " material") << '\n';
        };
        std::cout << "O: Outline / F: Rim / C: MatCap (material, preview, off)\n";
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
            float& lightYawDegrees = settings.yaw;
            float& lightPitchDegrees = settings.pitch;
            editor.frame(settings);
            viewer.controls(aspect);


            // Delta Time
            float now = static_cast<float>(glfwGetTime());
            float deltaTime = glm::min(now - lastTime, 0.1f);
            lastTime = now;


            // ===== 방향광 키보드 조작 =====

            const float lightSpeed = 75.0f;

            // J / L : 광원 좌우 회전
            if (keyState(GLFW_KEY_J) == GLFW_PRESS)
                lightYawDegrees -= lightSpeed * deltaTime;

            if (keyState(GLFW_KEY_L) == GLFW_PRESS)
                lightYawDegrees += lightSpeed * deltaTime;

            // I / K : 광원 상하 회전
            if (keyState(GLFW_KEY_I) == GLFW_PRESS)
                lightPitchDegrees += lightSpeed * deltaTime;

            if (keyState(GLFW_KEY_K) == GLFW_PRESS)
                lightPitchDegrees -= lightSpeed * deltaTime;

            // 극단적인 수직 방향 제한
            lightPitchDegrees = glm::clamp(
                lightPitchDegrees, -89.0f, 89.0f
            );

            // R : 기본 광원 방향으로 초기화
            if (keyState(GLFW_KEY_R) == GLFW_PRESS)
            {
                lightYawDegrees = -26.565f;
                lightPitchDegrees = 50.0f;
            }


            // ===== 마이크 ON / OFF =====

            const bool mPressed =
                keyState(GLFW_KEY_M) == GLFW_PRESS;

            // M키를 새로 누른 순간에만 실행
            if (mPressed && !previousMPressed)
            {
                if (microphoneEnabled)
                {
                    // 마이크 캡처까지 완전히 중지
                    microphone.stop();
                    microphoneEnabled = false;

                    std::cout << "Microphone OFF\n";
                }
                else
                {
                    microphoneEnabled = microphone.start();

                    if (microphoneEnabled)
                    {
                        std::cout << "Microphone ON\n";
                    }
                    else
                    {
                        std::cerr
                            << "Failed to start microphone\n";
                    }
                }
            }

            previousMPressed = mPressed;


            // X=Pitch(상하), Y=Yaw(좌우), Z=Roll(기울기)
            glm::vec3 targetHeadDegrees(0.0f);

            if (keyState(GLFW_KEY_LEFT) == GLFW_PRESS)
                targetHeadDegrees.y += 25.0f;
            if (keyState(GLFW_KEY_RIGHT) == GLFW_PRESS)
                targetHeadDegrees.y -= 25.0f;
            if (keyState(GLFW_KEY_UP) == GLFW_PRESS)
                targetHeadDegrees.x += 15.0f;
            if (keyState(GLFW_KEY_DOWN) == GLFW_PRESS)
                targetHeadDegrees.x -= 15.0f;
            if (keyState(GLFW_KEY_Q) == GLFW_PRESS)
                targetHeadDegrees.z += 12.0f;
            if (keyState(GLFW_KEY_E) == GLFW_PRESS)
                targetHeadDegrees.z -= 12.0f;

            const bool waving =
                keyState(GLFW_KEY_SPACE) == GLFW_PRESS;

            animator.update(
                model.getSkeleton(),
                deltaTime,
                targetHeadDegrees.y,  // Yaw
                targetHeadDegrees.x,  // Pitch
                targetHeadDegrees.z,  // Roll
                waving
            );

            // ===== 얼굴 애니메이션 =====

            const bool blinkPressed =
                keyState(GLFW_KEY_B) == GLFW_PRESS;

            const bool mouthPressed =
                keyState(GLFW_KEY_A) == GLFW_PRESS;

            const bool happyPressed =
                keyState(GLFW_KEY_H) == GLFW_PRESS;


            // 마이크가 꺼져 있으면 음량은 0
            const float micMouthWeight =
                microphoneEnabled
                ? microphone.getMouthWeight()
                : 0.0f;

            // 자동 깜빡임 + 키보드 + 마이크 입력 처리
            const FaceWeights face = faceAnimator.update(
                deltaTime,
                blinkPressed,
                mouthPressed,
                happyPressed,
                micMouthWeight
            );

            // 기존 Morph Target 갱신
            model.updateFace(
                face.blink,
                face.mouth,
                face.happy
            );

            if (keyState(GLFW_KEY_ESCAPE)
                == GLFW_PRESS)
            {
                glfwSetWindowShouldClose(window, true);
            }

            lightYawDegrees = std::remainder(lightYawDegrees, 360.f);
            glViewport(0, 0, width, height);

            glClearColor(0.12f, 0.15f, 0.22f, 1.0f);
            glClear(
                GL_COLOR_BUFFER_BIT |
                GL_DEPTH_BUFFER_BIT
            );

            shader.use();

            // 키보드 입력 테스트 중에는 모델 자체의 자동 회전을 끕니다.
            glm::mat4 modelMatrix(1.0f);

            shader.setMat4(
                "view",
                camera.getViewMatrix()
            );


            // ===== 방향광 벡터 계산 =====

            const float yaw =
                glm::radians(lightYawDegrees);

            const float pitch =
                glm::radians(lightPitchDegrees);

            glm::vec3 lightDir(
                std::cos(pitch) * std::sin(yaw),
                std::sin(pitch),
                std::cos(pitch) * std::cos(yaw)
            );

            // 기존 Shader::setVec4() 재사용
            shader.setVec4(
                "lightDirection",
                glm::vec4(glm::normalize(lightDir), 0.0f)
            );

            if (pressed(GLFW_KEY_O, prevO) && !ImGui::GetIO().KeyCtrl) cycle(settings.outline, "Outline");
            if (pressed(GLFW_KEY_F, prevRim)) cycle(settings.rim, "Rim");
            if (pressed(GLFW_KEY_C, prevC)) cycle(settings.matcap, "MatCap");


            shader.setMat4(
                "projection",
                camera.getProjectionMatrix(aspect)
            );

            // Animator가 Skeleton에 적용한 자세를 렌더링
            model.draw(shader, modelMatrix);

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
