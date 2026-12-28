
#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <vector>
#include <cstdint>
#include "ArkFace.h"


struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 texCoord;
    glm::vec2 eyeCoord{0.f};

    // GPU 스키닝용
    glm::uvec4 joints{ 0 };
    glm::vec4 weights{ 0.0f };
};


class Mesh
{
public:
    Mesh(
        const std::vector<Vertex>& vertices,
        const std::vector<std::uint32_t>& indices
    );

    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void draw() const;
    bool addShape(ark::Mask keys,const std::vector<glm::vec3>& deltas,bool binary);
    void blendShapes(const ark::Weights& values);

    void uploadMorphs(const std::vector<glm::vec3>& blink,
                      const std::vector<glm::vec3>& mouth,
                      const std::vector<glm::vec3>& happy);

private:
    struct Change { std::size_t vertex; glm::vec3 delta; };
    struct Shape {
        ark::Mask keys;
        bool binary{};
        float weight{};
        std::vector<Change> changes;
    };
    std::vector<Shape> shapes;
    std::vector<glm::vec3> combined;
    GLuint expressionBuffer{};
    GLuint morphBuffers[3]{};
    GLuint VAO = 0;
    GLuint VBO = 0;
    GLuint EBO = 0;

    GLsizei indexCount = 0;

    std::size_t vertexCount = 0;
};
