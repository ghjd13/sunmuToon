
#pragma once

#include <cgltf.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

class Skeleton
{
public:
    static constexpr std::size_t MaxJoints = 256;

    using Palette =
        std::array<glm::mat4, MaxJoints>;
    static_assert(sizeof(Palette) == MaxJoints * 64, "std140 mat4 stride must be 64 bytes");

    explicit Skeleton(const cgltf_data* data);

    // 매 프레임 자세 초기화
    void resetPose();
    void setVmcRotation(const std::string& role,const glm::quat& q,bool normalized);
    glm::quat offset(int node) const { return glm::normalize(glm::quat_cast(poseOffsets.at(node))); }
    void setOffset(int node,glm::quat q) { poseOffsets.at(node)=glm::mat4_cast(q); }

    // 이름으로 본 회전 지정
    bool setRotation(
        const std::string& boneName,
        const glm::quat& rotation
    );

    // VRM 표준 Humanoid 역할(head, leftUpperArm 등)로 회전 지정
    bool setHumanoidRotation(
        const std::string& role,
        const glm::quat& rotation
    );

    // 매핑되지 않은 본이면 -1
    int humanoidNodeIndex(const std::string& role) const;
    bool isVrm0() const { return legacyVrm; }

    // 전체 본 월드 행렬 갱신
    void update();
    void simulateSprings(float dt, bool enabled);
    void resetSprings();
    size_t springCount() const { return springs.size(); }

    const glm::mat4& worldTransform(
        std::size_t nodeIndex
    ) const;

    // GPU에 보낼 스키닝 행렬 생성
    // Returns the initialized matrix count for this skin.
    std::size_t buildPalette(
        std::size_t skinIndex,
        std::size_t meshNodeIndex,
        Palette& output
    ) const;

private:
    struct Collider {
        int node;
        glm::vec3 offset, tip;
        float radius;
    };
    struct Spring {
        int node, center;
        glm::vec3 axis, gravity;
        float stiffness, drag, radius;
        std::vector<int> colliders;
        glm::vec3 previous{}, current{};
        glm::quat rotation{1,0,0,0};
        bool initialized = false;
    };
    std::vector<Collider> colliders;
    std::vector<Spring> springs;
    float springTime = 0;
    void readSprings(const cgltf_data* data);
    bool legacyVrm = false;
    struct Skin
    {
        std::vector<std::size_t> jointNodes;
        std::vector<glm::mat4> inverseBinds;
    };

    std::vector<glm::mat4> baseLocal;
    std::vector<glm::mat4> poseOffsets;
    std::vector<glm::mat4> worldMatrices;

    std::vector<int> parents;
    std::vector<Skin> skins;

    std::unordered_map<std::string, std::size_t>
        boneNames;

    std::unordered_map<std::string, std::size_t>
        humanoidBones;
};
