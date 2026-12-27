#pragma once
#include "Camera.h"
#include "GltfModel.h"
#include <cmath>
#include <iostream>

class Renderer {
    Shader shader;
public:
    Renderer() : shader("shaders/basic.vert", "shaders/basic.frag") {
        GLint maxBlockBytes = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &maxBlockBytes);
        constexpr GLint paletteBytes = sizeof(Skeleton::Palette);
        if (maxBlockBytes < paletteBytes)
            throw std::runtime_error("Skinning requires " + std::to_string(paletteBytes) +
                " UBO bytes, GPU supports " + std::to_string(maxBlockBytes));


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
    }

    void draw(GltfModel& model, const Camera& camera, int width, int height) const {
        const auto& settings = model.settings;
        const float aspect = float(width) / height;
        glViewport(0, 0, width, height);
        glClearColor(.12f, .15f, .22f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        shader.use();
        shader.setMat4("view", camera.getViewMatrix());
        shader.setMat4("projection", camera.getProjectionMatrix(aspect));
        const float yaw = glm::radians(settings.yaw);
        const float pitch = glm::radians(settings.pitch);
        glm::vec3 light(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                        std::cos(pitch) * std::cos(yaw));
        shader.setVec4("lightDirection", glm::vec4(glm::normalize(light), 0.f));
        if (settings.look.msaa) glEnable(GL_MULTISAMPLE);
        else glDisable(GL_MULTISAMPLE);
        model.draw(shader, glm::mat4(1.f));
    }
};
