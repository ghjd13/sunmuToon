#pragma once

#include "Mesh.h"
#include "Shader.h"
#include "Texture.h"
#include "Skeleton.h"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <array>
#include <cfloat>
#include <filesystem>

class GltfModel
{
public:
    explicit GltfModel(const std::filesystem::path& path);
    ~GltfModel();

    GltfModel(const GltfModel&) = delete;
    GltfModel& operator=(const GltfModel&) = delete;

    void draw(const Shader& shader, const glm::mat4& modelMatrix) const;
    Skeleton& getSkeleton();
    glm::vec3 boundsMin{FLT_MAX}, boundsMax{-FLT_MAX};
    enum class EffectMode { Material, Preview, Off };
    struct Tone {
        float shift = 0, toony = 0, shadow = 1;
    };
    struct Settings {
        EffectMode outline = EffectMode::Material;
        EffectMode rim = EffectMode::Material;
        EffectMode matcap = EffectMode::Material;
        float yaw = -26.565f, pitch = 50.f, intensity = 1.f;
        std::array<float, 3> light{1, 1, 1};
        float width = 1, rimGain = 1, matcapGain = 1;
        Tone global;
        std::map<std::string, Tone> materials;
    } settings;

    void updateFace(
        float blinkWeight,
        float mouthWeight,
        float happyWeight
    );

private:
    struct Part
    {
        std::unique_ptr<Mesh> mesh;
        std::shared_ptr<Texture2D> texture;
        // MToon 그림자용 텍스처
        std::shared_ptr<Texture2D> shadeTexture;
        // glTF 노멀맵
        std::shared_ptr<Texture2D> normalTexture;
        float normalScale = 1.0f;

        glm::mat4 transform{1.0f};
        glm::vec4 baseColor{1.0f};

        // Shared material data. Legacy MToon uses different shading thresholds.
        bool hasMToon = false;
        bool legacyMToon = false;
        int cullMode = 0;
        std::shared_ptr<Texture2D> emissionMap;
        glm::vec4 emissionColor{0.f};
        std::string materialKey;
        std::shared_ptr<Texture2D> matcap, rimMask, widthMask;
        glm::vec4 matcapColor{1.f}, rimColor{0.f}, outlineColor{0.f};
        float rimPower = 5.f, rimLift = 0.f, rimLighting = 0.f;
        float outlineWidth = 0.f, outlineLighting = 1.f;
        bool screenOutline = false;

        glm::vec4 mtoonShadeColor{
            0.0f, 0.0f, 0.0f, 1.0f
        };

        float mtoonShadingShift = 0.0f;
        float mtoonShadingToony = 0.9f;

        int nodeIndex = -1;
        int skinIndex = -1;

        // Morph 적용 전의 원본 정점
        std::vector<Vertex> baseVertices;

        // 눈 감기와 입 벌리기의 POSITION 변화량
        std::vector<glm::vec3> blinkDeltas;
        std::vector<glm::vec3> mouthDeltas;
        std::vector<glm::vec3> happyDeltas;

        // glTF 알파 렌더링 모드
        enum class AlphaMode
        {
            Opaque = 0,
            Mask = 1,
            Blend = 2
        };

        AlphaMode alphaMode = AlphaMode::Opaque;
        float alphaCutoff = 0.5f;

        // MToon 투명 렌더링 옵션
        bool transparentWithZWrite = false;
        int renderQueueOffset = 0;
    };

    std::vector<Part> parts;
    std::unique_ptr<Skeleton> skeleton;
    GLuint skinUBO = 0;

    float lastBlinkWeight = -1.0f;
    float lastMouthWeight = -1.0f;
    float lastHappyWeight = -1.0f;
    bool binaryBlink = false, binaryMouth = false, binaryHappy = false;
};
