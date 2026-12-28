#include <cgltf.h>

#include "GltfModel.h"

#include <glm/gtc/type_ptr.hpp>

#include <nlohmann/json.hpp>
#include <cstring>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <cctype>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace
{
    GltfModel::Role inferRole(std::string name) {
        using R = GltfModel::Role;
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        auto has = [&](const char* token){ return name.find(token) != std::string::npos; };
        if (has("brow") || has("lash") || has("mouth") || has("eyeline")) return R::Detail;
        if (has("eyewhite") || has("highlight") || has("glass")) return R::Base;
        if (has("iris") || has("_eye") || has("瞳")) return R::Iris;
        if (has("hair") || has("髪")) return R::Hair;
        if (has("face") || has("顔")) return R::Face;
        if (has("body") || has("skin") || has("肌")) return R::Skin;
        return R::Base;
    }
    std::shared_ptr<Texture2D> loadImage(
        const cgltf_image* image,
        const std::filesystem::path& modelPath)
    {
        if (!image)
            return nullptr;

        // GLB 내부 이미지
        if (image->buffer_view)
        {
            const cgltf_buffer_view* view =
                image->buffer_view;

            const auto* bytes =
                static_cast<const unsigned char*>(
                    view->buffer->data
                    ) + view->offset;

            return std::make_shared<Texture2D>(
                bytes, view->size
            );
        }

        // 외부 이미지 파일
        if (image->uri)
        {
            std::string uri = image->uri;

            // Data URI는 아직 미지원
            if (uri.rfind("data:", 0) == 0) {
                std::cerr
                    << "Data URI image not supported yet\n";
                return nullptr;
            }

            std::filesystem::path imagePath =
                std::filesystem::path(modelPath)
                .parent_path() / uri;

            return std::make_shared<Texture2D>(
                imagePath.string()
            );
        }

        return nullptr;
    }
}

GltfModel::GltfModel(const std::filesystem::path& path)
{
    cgltf_options options{};
    cgltf_data* rawData = nullptr;

    // GLFW supplies UTF-8 paths, including Korean folder names.
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length <= 0) throw std::runtime_error("Cannot open model");
    std::vector<char> bytes(static_cast<size_t>(length));
    input.seekg(0);
    if (!input.read(bytes.data(), length)) throw std::runtime_error("Cannot read model");
    cgltf_result result = cgltf_parse(&options, bytes.data(), bytes.size(), &rawData);

    if (result != cgltf_result_success)
        throw std::runtime_error("glTF parse failed");

    std::unique_ptr<cgltf_data, decltype(&cgltf_free)>
        data(rawData, &cgltf_free);

    // Embedded VRM/GLB buffers need no conversion to the Windows ANSI code page.
    std::string externalPath;
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
        if (data->buffers[i].uri) {
            externalPath = path.string();
            break;
        }
    }
    result = cgltf_load_buffers(&options, data.get(), externalPath.c_str());

    if (result != cgltf_result_success)
        throw std::runtime_error("Buffer load failed");
    if (cgltf_validate(data.get()) != cgltf_result_success)
        throw std::runtime_error("Invalid model data");

    skeleton = std::make_unique<Skeleton>(data.get());

    std::cout << "Skeleton data initialized\n";


    // ===== Morph Target 정보 검사 =====

    std::cout << "\n===== Morph Target Information =====\n";

    for (cgltf_size m = 0; m < data->meshes_count; ++m)
    {
        const cgltf_mesh& mesh = data->meshes[m];

        std::cout << "Mesh " << m << ": "
            << (mesh.name ? mesh.name : "Unnamed")
            << '\n';

        for (cgltf_size p = 0;
            p < mesh.primitives_count; ++p)
        {
            const cgltf_primitive& primitive =
                mesh.primitives[p];

            std::cout << "  Primitive " << p
                << " | Morph Targets: "
                << primitive.targets_count
                << '\n';

            // 첫 번째 Morph Target의 POSITION 데이터 확인
            if (primitive.targets_count > 0)
            {
                const cgltf_morph_target& target =
                    primitive.targets[0];

                for (cgltf_size a = 0;
                    a < target.attributes_count; ++a)
                {
                    const cgltf_attribute& attribute =
                        target.attributes[a];

                    if (attribute.type ==
                        cgltf_attribute_type_position &&
                        attribute.data)
                    {
                        std::cout
                            << "    Target 0 POSITION count: "
                            << attribute.data->count << '\n';
                    }
                }
            }
        }
    }

    std::cout << "\n===== VRM Expressions =====\n";

    for (cgltf_size e = 0;
        e < data->data_extensions_count; ++e)
    {
        const cgltf_extension& extension =
            data->data_extensions[e];

        if (!extension.name || !extension.data)
            continue;

        if (std::strcmp(extension.name, "VRMC_vrm") != 0)
            continue;

        auto vrm = nlohmann::json::parse(
            extension.data, nullptr, false
        );

        if (!vrm.is_object())
        {
            std::cout << "Invalid VRM expression JSON\n";
            continue;
        }

        auto expressions = vrm.find("expressions");

        if (expressions == vrm.end() ||
            !expressions->is_object())
        {
            std::cout << "No expressions found\n";
            continue;
        }

        for (const char* groupName : { "preset", "custom" })
        {
            auto group = expressions->find(groupName);

            if (group == expressions->end() ||
                !group->is_object())
                continue;

            for (auto it = group->begin();
                it != group->end(); ++it)
            {
                if (!it.value().is_object())
                    continue;

                const auto& expression = it.value();

                auto countBinds = [&](const char* name)
                    {
                        auto found = expression.find(name);

                        return (found != expression.end() &&
                            found->is_array())
                            ? found->size()
                            : std::size_t{ 0 };
                    };

                std::cout
                    << "  " << groupName << "/" << it.key()
                    << " | Morph: "
                    << countBinds("morphTargetBinds")
                    << " | Material: "
                    << countBinds("materialColorBinds")
                    << " | UV: "
                    << countBinds("textureTransformBinds")
                    << '\n';

                // 표정별 Morph Target 연결 정보 확인
                auto morphBinds = expression.find("morphTargetBinds");

                if (morphBinds != expression.end() &&
                    morphBinds->is_array())
                {
                    for (const auto& bind : *morphBinds)
                    {
                        if (!bind.is_object() ||
                            !bind.contains("node") ||
                            !bind.contains("index") ||
                            !bind["node"].is_number_integer() ||
                            !bind["index"].is_number_integer())
                        {
                            continue;
                        }

                        int nodeIndex = bind["node"].get<int>();
                        int targetIndex = bind["index"].get<int>();

                        float weight = 1.0f;
                        if (bind.contains("weight") &&
                            bind["weight"].is_number())
                        {
                            weight = bind["weight"].get<float>();
                        }

                        if (nodeIndex < 0 ||
                            static_cast<cgltf_size>(nodeIndex) >=
                            data->nodes_count)
                        {
                            std::cout << "    Invalid node\n";
                            continue;
                        }

                        const cgltf_node& targetNode =
                            data->nodes[nodeIndex];

                        std::cout
                            << "    Node: " << nodeIndex
                            << " | Target: " << targetIndex
                            << " | Weight: " << weight
                            << " | Mesh: "
                            << (targetNode.mesh && targetNode.mesh->name
                                ? targetNode.mesh->name
                                : "Unnamed")
                            << '\n';
                    }
                }

            }
        }
    }

    std::cout << "===============================\n";


    std::cout << "\n===== Model Information =====\n";

    std::cout << "Nodes: "
        << data->nodes_count << '\n';

    std::cout << "Meshes: "
        << data->meshes_count << '\n';

    std::cout << "Materials: "
        << data->materials_count << '\n';

    std::cout << "Textures: "
        << data->textures_count << '\n';

    std::cout << "Skins: "
        << data->skins_count << '\n';

    // 스켈레톤 정보 출력
    for (cgltf_size i = 0; i < data->skins_count; ++i)
    {
        const cgltf_skin& skin = data->skins[i];

        std::cout << "Skin " << i
            << " - Joint Count: "
            << skin.joints_count << '\n';

        for (cgltf_size j = 0; j < skin.joints_count; ++j)
        {
            const cgltf_node* joint = skin.joints[j];

            if (!joint)
                continue;

            std::cout << "  Joint " << j << ": "
                << (joint->name ? joint->name : "Unnamed")
                << '\n';
        }
    }

    std::cout << "=============================\n";

    // 동일한 이미지를 여러 번 로드하지 않음
    std::unordered_map<
        const cgltf_image*,
        std::shared_ptr<Texture2D>
    > textureCache;

    // VRM 0.x stores one property record per glTF material, not per primitive.
    using Json = nlohmann::json;
    Json legacyMaterials = Json::array();
    Json legacyExpressions = Json::array();
    if (skeleton->isVrm0()) {
        for (cgltf_size i = 0; i < data->data_extensions_count; ++i) {
            const auto& ext = data->data_extensions[i];
            if (!ext.name || !ext.data || std::strcmp(ext.name, "VRM") != 0) continue;
            auto root = Json::parse(ext.data);
            if (root.contains("materialProperties") && root["materialProperties"].is_array())
                legacyMaterials = std::move(root["materialProperties"]);
            auto master = root.find("blendShapeMaster");
            if (master != root.end() && master->is_object()) {
                auto groups = master->find("blendShapeGroups");
                if (groups != master->end() && groups->is_array())
                    legacyExpressions = std::move(*groups);
            }
            break;
        }
    }

    auto applyLegacy = [&](Part& part, size_t index, const cgltf_material& material) {
        if (index >= legacyMaterials.size()) return;
        const auto& props = legacyMaterials[index];
        if (!props.is_object() || props.value("shader", "") != "VRM/MToon") return;
        const Json empty = Json::object();
        auto group = [&](const char* key) -> const Json& {
            auto it = props.find(key);
            return it != props.end() && it->is_object() ? *it : empty;
        };
        const auto& floats = group("floatProperties");
        const auto& vectors = group("vectorProperties");
        const auto& maps = group("textureProperties");
        auto color = [&](const char* key, glm::vec4 base) {
            auto it = vectors.find(key);
            if (it == vectors.end() || !it->is_array()) return base;
            for (int i = 0; i < 4 && i < static_cast<int>(it->size()); ++i)
                if ((*it)[i].is_number()) base[i] = (*it)[i].get<float>();
            return base;
        };
        auto map = [&](const char* key) -> std::shared_ptr<Texture2D> {
            const auto id = maps.value(key, -1LL);
            if (id < 0 || static_cast<size_t>(id) >= data->textures_count) return {};
            auto image = data->textures[id].image;
            if (!image) return {};
            auto& cached = textureCache[image];
            if (!cached) cached = loadImage(image, path);
            return cached;
        };

        part.hasMToon = part.legacyMToon = true;
        part.materialKey = std::to_string(index) + "  " +
            props.value("name", material.name ? material.name : "Unnamed");
        settings.materials.try_emplace(part.materialKey);
        part.baseColor = color("_Color", part.baseColor);
        if (auto main = map("_MainTex")) part.texture = main;
        if (auto normal = map("_BumpMap")) part.normalTexture = normal;
        part.normalScale = floats.value("_BumpScale", part.normalScale);
        part.shadeTexture = map("_ShadeTexture");
        part.mtoonShadeColor = color("_ShadeColor", glm::vec4(1.f));
        part.mtoonShadingShift = floats.value("_ShadeShift", 0.f);
        part.mtoonShadingToony = floats.value("_ShadeToony", .9f);
        part.rimColor = color("_RimColor", glm::vec4(0.f));
        part.rimMask = map("_RimTexture");
        part.rimLift = floats.value("_RimLift", 0.f);
        part.rimPower = floats.value("_RimFresnelPower", 5.f);
        part.rimLighting = floats.value("_RimLightingMix", 0.f);
        part.matcap = map("_SphereAdd");
        part.emissionMap = map("_EmissionMap");
        part.emissionColor = color("_EmissionColor", glm::vec4(0.f));

        const int widthMode = floats.value("_OutlineWidthMode", 0);
        part.screenOutline = widthMode == 2;
        if (widthMode == 1 || part.screenOutline)
            part.outlineWidth = floats.value("_OutlineWidth", 0.f) *
                (part.screenOutline ? .005f : .01f);
        part.widthMask = map("_OutlineWidthTexture");
        part.outlineColor = color("_OutlineColor", glm::vec4(0.f));
        part.outlineLighting = floats.value("_OutlineColorMode", 0) == 0 ?
            0.f : floats.value("_OutlineLightingMix", 1.f);
        part.cullMode = floats.value("_CullMode", 2);
        const int blend = floats.value("_BlendMode", 0);
        part.alphaMode = blend == 1 ? Part::AlphaMode::Mask :
            (blend == 2 || blend == 3) ? Part::AlphaMode::Blend : Part::AlphaMode::Opaque;
        part.alphaCutoff = floats.value("_Cutoff", .5f);
        part.transparentWithZWrite = floats.value("_ZWrite", blend == 3 ? 1 : 0) != 0;
        part.renderQueueOffset = props.value("renderQueue", 3000);
    };


    // Normalize both VRM versions to node-local expression bindings.

    struct MorphBinding
    {
        int node = -1;
        int index = -1;
        float weight = 1.0f;
    };

    std::unordered_map<
        std::string,
        std::vector<MorphBinding>
    > expressionBindings;
    std::unordered_map<std::string,bool> binary;

    for (const auto& group : legacyExpressions) {
        if (!group.is_object() || !group.contains("presetName") ||
            !group["presetName"].is_string() || !group.contains("binds") ||
            !group["binds"].is_array()) continue;
        const auto preset = group["presetName"].get<std::string>();
        std::string name=preset=="a"?"aa":preset=="joy"?"happy":preset;
        if(preset=="unknown" || preset.empty()) name=group.value("name",std::string{});
        if(preset=="blink_l") name="blinkLeft";
        if(preset=="blink_r") name="blinkRight";
        if(preset=="u") name="ou";
        if(preset=="o") name="oh";
        if (group.contains("isBinary") && group["isBinary"] == true) {
            binary[name]=true;
            if (preset == "a") binaryMouth = true;
            if (preset == "blink") binaryBlink = true;
            if (preset == "joy") binaryHappy = true;
        }
        for (const auto& bind : group["binds"]) {
            if (!bind.is_object() || !bind.contains("mesh") || !bind.contains("index") ||
                !bind["mesh"].is_number_integer() || !bind["index"].is_number_integer() ||
                !bind.contains("weight") || !bind["weight"].is_number()) continue;
            const auto mesh = bind["mesh"].get<std::int64_t>();
            const auto target = bind["index"].get<std::int64_t>();
            if (mesh < 0 || static_cast<cgltf_size>(mesh) >= data->meshes_count ||
                target < 0 || target > 2147483647) continue;
            const float weight = glm::clamp(bind["weight"].get<float>() / 100.f, 0.f, 1.f);
            if (weight == 0.f) continue;
            // VRM 0.x references a mesh, which can be instanced by multiple nodes.
            for (cgltf_size n = 0; n < data->nodes_count; ++n) {
                if (data->nodes[n].mesh == &data->meshes[mesh])
                    expressionBindings[name].push_back({
                        static_cast<int>(n), static_cast<int>(target), weight });
            }
        }
    }

    for (cgltf_size e = 0;
        e < data->data_extensions_count; ++e)
    {
        const cgltf_extension& extension =
            data->data_extensions[e];

        if (!extension.name || !extension.data)
            continue;

        if (std::strcmp(extension.name, "VRMC_vrm") != 0)
            continue;

        auto root = nlohmann::json::parse(
            extension.data, nullptr, false
        );

        if (!root.is_object())
            throw std::runtime_error(
                "Invalid VRM 1.0 extension JSON"
            );

        auto expressions = root.find("expressions");

        if (expressions == root.end() ||
            !expressions->is_object())
            break;

        for(const char* group:{"preset","custom"}) {
          auto preset=expressions->find(group);
          if(preset==expressions->end() || !preset->is_object()) continue;
          for(auto expression=preset->begin();expression!=preset->end();++expression) {
            if(!expression->is_object()) continue;
            const auto& name=expression.key();
            binary[name]=expression->value("isBinary",false);
            if(name=="blink") binaryBlink=binary[name];
            if(name=="aa") binaryMouth=binary[name];
            if(name=="happy") binaryHappy=binary[name];

            auto binds =
                expression->find("morphTargetBinds");

            if (binds == expression->end() ||
                !binds->is_array())
                continue;

            for (const auto& bind : *binds)
            {
                if (!bind.is_object())
                    continue;

                auto node = bind.find("node");
                auto index = bind.find("index");

                if (node == bind.end() ||
                    index == bind.end() ||
                    !node->is_number_integer() ||
                    !index->is_number_integer())
                    continue;

                const auto nodeValue =
                    node->get<std::int64_t>();

                const auto targetValue =
                    index->get<std::int64_t>();

                if (nodeValue < 0 ||
                    static_cast<std::uint64_t>(nodeValue) >=
                    data->nodes_count ||
                    targetValue < 0 ||
                    targetValue > 2147483647)
                    continue;

                float weight = 1.0f;

                auto weightField = bind.find("weight");

                if (weightField != bind.end() &&
                    weightField->is_number())
                {
                    weight = weightField->get<float>();
                }

                expressionBindings[name].push_back({
                    static_cast<int>(nodeValue),
                    static_cast<int>(targetValue),
                    glm::clamp(weight, 0.0f, 1.0f)
                    });
            }
          }
        }
        break;
    }

    // Some exporters only publish mesh.extras.targetNames.
    for(cgltf_size n=0;n<data->nodes_count;n++) {
        const auto* mesh=data->nodes[n].mesh;
        if(!mesh) continue;
        for(cgltf_size i=0;i<mesh->target_names_count;i++) {
            if(!mesh->target_names[i]) continue;
            auto& targets=expressionBindings[mesh->target_names[i]];
            if(std::none_of(targets.begin(),targets.end(),[&](const auto& b){return b.node==int(n);}))
                targets.push_back({int(n),int(i),1.f});
        }
    }
    auto bindFaceShapes=[&](int node,const cgltf_primitive& primitive) {
        std::map<std::string,std::string> available;
        for(auto& [name,bindings]:expressionBindings)
            for(auto& b:bindings) if(b.node==node && size_t(b.index)<primitive.targets_count)
                available[ark::normalize(name)]=name;
        std::map<std::string,ark::Mask> result;
        for(int i=0;i<ark::Count;i++) {
            auto it=available.find(ark::normalize(ark::names[i]));
            if(it!=available.end()) result[it->second].set(i);
        }
        auto alias=[&](std::initializer_list<int> indices,std::initializer_list<const char*> choices) {
            for(auto name:choices) {
                auto it=available.find(ark::normalize(name));
                if(it==available.end()) continue;
                for(int i:indices) if(!available.contains(ark::normalize(ark::names[i])))
                    result[it->second].set(i);
                break;
            }
        };
        using namespace ark;
        alias({eyeBlinkLeft},{"blinkLeft","Fcl_EYE_Close_L"});
        alias({eyeBlinkRight},{"blinkRight","Fcl_EYE_Close_R"});
        alias({eyeWideLeft,eyeWideRight},{"Fcl_EYE_Surprised","Eye_Suprise"});
        alias({eyeSquintLeft},{"Fcl_EYE_Joy_L"});
        alias({eyeSquintRight},{"Fcl_EYE_Joy_R"});
        alias({browDownLeft,browDownRight},{"Fcl_BRW_Angry","Eyebrow_Angry"});
        alias({browInnerUp},{"Fcl_BRW_Sorrow","Eyebrow_Sad"});
        alias({browOuterUpLeft,browOuterUpRight},{"Fcl_BRW_Surprised","Eyebrow_Up"});
        alias({mouthSmileLeft,mouthSmileRight},{"Fcl_MTH_Up","Mouth_Smile_3"});
        alias({mouthFrownLeft,mouthFrownRight},{"Fcl_MTH_Down","Mouth_Grumpy_1"});
        alias({mouthPucker},{"ou","Fcl_MTH_U"});
        alias({mouthFunnel},{"oh","Fcl_MTH_O"});
        alias({mouthStretchLeft,mouthStretchRight},{"Fcl_MTH_Large"});
        alias({mouthClose},{"Fcl_MTH_Close"});
        return result;
    };

    // 실제로 읽힌 매핑 개수 확인
    for (const char* name : { "blink", "aa", "happy" })
    {
        std::cout
            << "Expression " << name
            << " bindings: "
            << expressionBindings[name].size()
            << '\n';
    }



    for (cgltf_size n = 0; n < data->nodes_count; ++n)
    {
        const cgltf_node& node = data->nodes[n];

        if (!node.mesh)
            continue;

        const auto& transform = skeleton->worldTransform(n);

        for (cgltf_size p = 0;
            p < node.mesh->primitives_count;
            ++p)
        {
            const cgltf_primitive& primitive =
                node.mesh->primitives[p];

            if (primitive.type !=
                cgltf_primitive_type_triangles)
                continue;


            const cgltf_accessor* joints =
                cgltf_find_accessor(
                    &primitive,
                    cgltf_attribute_type_joints,
                    0
                );

            const cgltf_accessor* weights =
                cgltf_find_accessor(
                    &primitive,
                    cgltf_attribute_type_weights,
                    0
                );

            std::cout << "\n--- Skinning Info ---\n";

            std::cout << "Skinned Node: "
                << (node.skin ? "Yes" : "No") << '\n';

            std::cout << "JOINTS_0 Count: "
                << (joints ? joints->count : 0) << '\n';

            std::cout << "WEIGHTS_0 Count: "
                << (weights ? weights->count : 0) << '\n';

            if (node.skin) {
                std::cout << "Skin Joint Count: "
                    << node.skin->joints_count << '\n';

                std::cout << "Inverse Bind Matrices: "
                    << (node.skin->inverse_bind_matrices
                        ? "Present" : "Not specified")
                    << '\n';
            }


            const cgltf_accessor* pos =
                cgltf_find_accessor(
                    &primitive,
                    cgltf_attribute_type_position,
                    0
                );

            const cgltf_accessor* normal =
                cgltf_find_accessor(
                    &primitive,
                    cgltf_attribute_type_normal,
                    0
                );

            int uvSet = 0;

            if (primitive.material &&
                primitive.material
                ->has_pbr_metallic_roughness)
            {
                uvSet = primitive.material
                    ->pbr_metallic_roughness
                    .base_color_texture.texcoord;
            }

            const cgltf_accessor* uv =
                cgltf_find_accessor(
                    &primitive,
                    cgltf_attribute_type_texcoord,
                    uvSet
                );

            if (!pos || pos->type != cgltf_type_vec3)
                continue;

            std::vector<Vertex> vertices;
            std::vector<std::uint32_t> indices;

            vertices.reserve(pos->count);

            for (cgltf_size i = 0;
                i < pos->count;
                ++i)
            {
                Vertex v{};

                float position[3]{};
                float normalData[3]{ 0.0f, 1.0f, 0.0f };
                float uvData[2]{};

                if (!cgltf_accessor_read_float(
                    pos, i, position, 3))
                    throw std::runtime_error(
                        "Invalid position accessor"
                    );

                if (normal && i < normal->count) {
                    if (!cgltf_accessor_read_float(
                        normal, i, normalData, 3))
                        throw std::runtime_error(
                            "Invalid normal accessor"
                        );
                }

                if (uv && i < uv->count) {
                    if (!cgltf_accessor_read_float(
                        uv, i, uvData, 2))
                        throw std::runtime_error(
                            "Invalid UV accessor"
                        );
                }

                v.position = glm::vec3(
                    position[0],
                    position[1],
                    position[2]
                );

                v.normal = glm::vec3(
                    normalData[0],
                    normalData[1],
                    normalData[2]
                );

                v.texCoord = glm::vec2(
                    uvData[0],
                    uvData[1]
                );


                // 정점별 본 인덱스와 가중치 읽기
                if (node.skin && joints && weights)
                {
                    if (joints->count != pos->count ||
                        weights->count != pos->count)
                    {
                        throw std::runtime_error(
                            "Skin attribute count mismatch"
                        );
                    }

                    cgltf_uint jointData[4]{};
                    cgltf_float weightData[4]{};

                    if (!cgltf_accessor_read_uint(
                        joints, i, jointData, 4))
                    {
                        throw std::runtime_error(
                            "Failed to read joint indices"
                        );
                    }

                    if (!cgltf_accessor_read_float(
                        weights, i, weightData, 4))
                    {
                        throw std::runtime_error(
                            "Failed to read joint weights"
                        );
                    }

                    for (int j = 0; j < 4; ++j)
                    {
                        if (jointData[j] >= node.skin->joints_count)
                        {
                            throw std::runtime_error(
                                "Joint index out of range"
                            );
                        }
                    }

                    v.joints = glm::uvec4(
                        jointData[0],
                        jointData[1],
                        jointData[2],
                        jointData[3]
                    );

                    v.weights = glm::vec4(
                        weightData[0],
                        weightData[1],
                        weightData[2],
                        weightData[3]
                    );
                }


                vertices.push_back(v);
            }

            // 인덱스
            if (primitive.indices)
            {
                const cgltf_accessor* acc =
                    primitive.indices;

                for (cgltf_size i = 0;
                    i < acc->count;
                    ++i)
                {
                    cgltf_size index =
                        cgltf_accessor_read_index(acc, i);

                    if (index >= vertices.size())
                        throw std::runtime_error(
                            "Invalid mesh index"
                        );

                    indices.push_back(
                        static_cast<std::uint32_t>(index)
                    );
                }
            }
            else
            {
                for (std::size_t i = 0;
                    i < vertices.size();
                    ++i)
                {
                    indices.push_back(
                        static_cast<std::uint32_t>(i)
                    );
                }
            }

            if (vertices.empty() || indices.empty())
                continue;

            Part part;

            // Build stable, per-eye coordinates from the indexed rest geometry.
            // Shared vertex buffers may also contain the entire head or body.
            if (primitive.material) {
                glm::vec2 lo[2]{glm::vec2(FLT_MAX),glm::vec2(FLT_MAX)};
                glm::vec2 hi[2]{glm::vec2(-FLT_MAX),glm::vec2(-FLT_MAX)};
                for (auto index : indices) {
                    auto& p = vertices[index].eyeCoord;
                    p = glm::vec2(transform * glm::vec4(vertices[index].position,1));
                    const int side = p.x > 0;
                    lo[side] = glm::min(lo[side],p);
                    hi[side] = glm::max(hi[side],p);
                }
                for (auto& vertex : vertices) {
                    auto& p = vertex.eyeCoord;
                    const int side = p.x > 0;
                    if (hi[side].x >= lo[side].x)
                        p = (p-lo[side])/glm::max(hi[side]-lo[side],glm::vec2(1e-6f));
                }
            }

            part.mesh = std::make_unique<Mesh>(
                vertices, indices
            );

            part.transform = transform;
            for (const auto& vertex : vertices) {
                glm::vec3 p(transform * glm::vec4(vertex.position, 1.f));
                boundsMin = glm::min(boundsMin, p);
                boundsMax = glm::max(boundsMax, p);
            }

            part.nodeIndex = static_cast<int>(n);

            part.skinIndex = node.skin
                ? static_cast<int>(node.skin - data->skins)
                : -1;

            // ===== glTF 머터리얼 알파 모드 =====
            if (primitive.material)
            {
                const cgltf_material* material =
                    primitive.material;

                switch (material->alpha_mode)
                {
                case cgltf_alpha_mode_mask:
                    part.alphaMode = Part::AlphaMode::Mask;
                    break;

                case cgltf_alpha_mode_blend:
                    part.alphaMode = Part::AlphaMode::Blend;
                    break;

                default:
                    part.alphaMode = Part::AlphaMode::Opaque;
                    break;
                }

                part.alphaCutoff = material->alpha_cutoff;
            }



            // ===== VRM Expression 기반 Morph Target 로딩 =====

            auto accumulateMorphDeltas =
                [&](const char* expressionName,
                    std::vector<glm::vec3>& output)
                {
                    auto found =
                        expressionBindings.find(expressionName);

                    if (found == expressionBindings.end())
                        return;

                    for (const MorphBinding& binding :
                        found->second)
                    {
                        // 해당 표정이 적용되는 노드만 처리
                        if (binding.node != static_cast<int>(n))
                            continue;

                        if (binding.index < 0 ||
                            static_cast<cgltf_size>(binding.index) >=
                            primitive.targets_count)
                        {
                            std::cerr
                                << "Invalid morph target: "
                                << expressionName << '\n';
                            continue;
                        }

                        const cgltf_morph_target& target =
                            primitive.targets[binding.index];

                        const cgltf_accessor* accessor = nullptr;

                        for (cgltf_size a = 0;
                            a < target.attributes_count; ++a)
                        {
                            const cgltf_attribute& attribute =
                                target.attributes[a];

                            if (attribute.type ==
                                cgltf_attribute_type_position)
                            {
                                accessor = attribute.data;
                                break;
                            }
                        }

                        if (!accessor)
                            continue;

                        if (accessor->count != vertices.size())
                            throw std::runtime_error(
                                "Morph vertex count mismatch"
                            );

                        if (accessor->type != cgltf_type_vec3)
                            throw std::runtime_error("Expected VEC3 morph positions");
                        std::vector<float> positions(accessor->count * 3);
                        if (cgltf_accessor_unpack_floats(accessor, positions.data(), positions.size())
                            != positions.size())
                            throw std::runtime_error("Failed to unpack morph positions");
                        if (output.empty())
                        {
                            output.assign(
                                vertices.size(),
                                glm::vec3(0.0f)
                            );
                        }

                        for (cgltf_size i = 0;
                            i < accessor->count; ++i)
                        {
                            const float* delta = positions.data() + i * 3;

                            // 바인딩 가중치를 포함하여 누적
                            output[i] += glm::vec3(
                                delta[0],
                                delta[1],
                                delta[2]
                            ) * binding.weight;
                        }
                    }
                };

            std::vector<glm::vec3> blink, mouth, happy;
            accumulateMorphDeltas("blink", blink);
            accumulateMorphDeltas("aa", mouth);
            accumulateMorphDeltas("happy", happy);
            part.mesh->uploadMorphs(blink, mouth, happy);
            hasBlink|=!blink.empty();
            hasJaw|=!mouth.empty();
            hasSmile|=!happy.empty();

            // Prefer authored VRM expressions, then same-name glTF morphs.
            auto shapes=bindFaceShapes(int(n),primitive);
            for(auto& [name,keys]:shapes) {
                std::vector<glm::vec3> deltas;
                accumulateMorphDeltas(name.c_str(),deltas);
                if(!part.mesh->addShape(keys,deltas,binary[name])) continue;
                if(ark::index(name)>=0) directShapes|=keys;
                mappedShapes|=keys;
            }

            // 머터리얼 정보
            if (primitive.material)
            {
                const cgltf_material* material =
                    primitive.material;

                if (material->has_pbr_metallic_roughness)
                {
                    const auto& pbr =
                        material->pbr_metallic_roughness;

                    part.baseColor = glm::vec4(
                        pbr.base_color_factor[0],
                        pbr.base_color_factor[1],
                        pbr.base_color_factor[2],
                        pbr.base_color_factor[3]
                    );

                    const cgltf_texture* texture =
                        pbr.base_color_texture.texture;

                    if (texture && texture->image)
                    {
                        const cgltf_image* image =
                            texture->image;

                        auto found = textureCache.find(image);

                        if (found != textureCache.end())
                        {
                            part.texture = found->second;
                        }
                        else
                        {
                            part.texture = loadImage(
                                image, path
                            );

                            textureCache[image] =
                                part.texture;
                        }
                    }
                }
            }

            // ===== glTF Normal Map =====
            if (primitive.material)
            {
                const cgltf_material* material =
                    primitive.material;

            const cgltf_texture* normalSource =
                material->normal_texture.texture;

            if (normalSource && normalSource->image)
            {
                // 현재 Vertex에는 UV 채널 하나만 존재
                if (uv &&
                    material->normal_texture.texcoord == uvSet)
                {
                    const cgltf_image* image =
                        normalSource->image;

                    auto found = textureCache.find(image);

                    if (found != textureCache.end())
                    {
                        part.normalTexture = found->second;
                    }
                    else
                    {
                        part.normalTexture = loadImage(
                            image, path
                        );

                        textureCache[image] =
                            part.normalTexture;
                    }

                    part.normalScale =
                        material->normal_texture.scale;
                }
                else
                {
                    std::cerr
                        << "[Normal Map] Unsupported UV set: "
                        << (material->name
                            ? material->name : "Unnamed")
                        << '\n';}
                }
            }

            // ===== VRM 1.0 MToon 파라미터 =====
            if (primitive.material)
            {
                const cgltf_material* material =
                    primitive.material;
                if (!legacyMaterials.empty())
                    applyLegacy(part, material - data->materials, *material);

                for (cgltf_size e = 0;
                    e < material->extensions_count; ++e)
                {
                    const cgltf_extension& extension =
                        material->extensions[e];

                    if (!extension.name || !extension.data)
                        continue;

                    if (std::strcmp(
                        extension.name,
                        "VRMC_materials_mtoon") != 0)
                    {
                        continue;
                    }

                    auto mtoon = nlohmann::json::parse(
                        extension.data, nullptr, false
                    );

                    if (!mtoon.is_object())
                    {
                        std::cerr
                            << "Invalid MToon JSON\n";
                        break;
                    }

                    part.hasMToon = true;
                    part.materialKey = std::to_string(material - data->materials) + "  " +
                        (material->name ? material->name : "Unnamed");
                    settings.materials.try_emplace(part.materialKey);
                    auto color = [&](const char* key, glm::vec4 fallback) {
                        auto it = mtoon.find(key);
                        if (it == mtoon.end() || !it->is_array() || it->size() != 3)
                            return fallback;
                        for (int i = 0; i < 3; ++i)
                            if ((*it)[i].is_number())
                                fallback[i] = (*it)[i].get<float>();
                        return fallback;
                    };
                    auto texture = [&](const char* key) -> std::shared_ptr<Texture2D> {
                        auto info = mtoon.find(key);
                        if (info == mtoon.end() || !info->is_object() ||
                            info->value("texCoord", 0) != 0)
                            return {};
                        const auto index = info->value("index", -1LL);
                        if (index < 0 || static_cast<size_t>(index) >= data->textures_count)
                            return {};
                        auto image = data->textures[index].image;
                        if (!image) return {};
                        auto& cached = textureCache[image];
                        if (!cached) cached = loadImage(image, path);
                        return cached;
                    };
                    part.matcap = texture("matcapTexture");
                    part.matcapColor = color("matcapFactor", part.matcapColor);
                    part.rimMask = texture("rimMultiplyTexture");
                    part.rimColor = color("parametricRimColorFactor", part.rimColor);
                    part.rimPower = mtoon.value("parametricRimFresnelPowerFactor", 5.f);
                    part.rimLift = mtoon.value("parametricRimLiftFactor", 0.f);
                    part.rimLighting = mtoon.value("rimLightingMixFactor", 0.f);
                    const auto mode = mtoon.value("outlineWidthMode", "none");
                    part.screenOutline = mode == "screenCoordinates";
                    if (part.screenOutline || mode == "worldCoordinates")
                        part.outlineWidth = mtoon.value("outlineWidthFactor", 0.f);
                    part.widthMask = texture("outlineWidthMultiplyTexture");
                    part.outlineColor = color("outlineColorFactor", part.outlineColor);
                    part.outlineLighting = mtoon.value("outlineLightingMixFactor", 1.f);


                    // BLEND일 때 깊이 버퍼에 기록할지 여부
                    auto zwrite = mtoon.find("transparentWithZWrite");

                    if (zwrite != mtoon.end() &&
                        zwrite->is_boolean())
                    {
                        part.transparentWithZWrite =
                            zwrite->get<bool>();
                    }

                    // MToon 투명 머터리얼의 렌더링 순서
                    auto queue = mtoon.find("renderQueueOffsetNumber");

                    if (queue != mtoon.end() &&
                        queue->is_number_integer())
                    {
                        part.renderQueueOffset =
                            queue->get<int>();
                    }


                    // 1. 그림자색
                    auto shade =
                        mtoon.find("shadeColorFactor");

                    if (shade != mtoon.end() &&
                        shade->is_array() &&
                        shade->size() == 3 &&
                        (*shade)[0].is_number() &&
                        (*shade)[1].is_number() &&
                        (*shade)[2].is_number())
                    {
                        part.mtoonShadeColor = glm::vec4(
                            (*shade)[0].get<float>(),
                            (*shade)[1].get<float>(),
                            (*shade)[2].get<float>(),
                            1.0f
                        );
                    }

                    // 2. 명암 경계 이동
                    auto shift =
                        mtoon.find("shadingShiftFactor");

                    if (shift != mtoon.end() &&
                        shift->is_number())
                    {
                        part.mtoonShadingShift =
                            shift->get<float>();
                    }

                    // 3. 툰 명암 선명도
                    auto toony =
                        mtoon.find("shadingToonyFactor");

                    if (toony != mtoon.end() &&
                        toony->is_number())
                    {
                        part.mtoonShadingToony =
                            glm::clamp(
                                toony->get<float>(),
                                0.0f,
                                1.0f
                            );
                    }

                    std::cout
                        << "[MToon] "
                        << (material->name
                            ? material->name
                            : "Unnamed")
                        << " | Shade: "
                        << part.mtoonShadeColor.r << ", "
                        << part.mtoonShadeColor.g << ", "
                        << part.mtoonShadeColor.b
                        << " | Shift: "
                        << part.mtoonShadingShift
                        << " | Toony: "
                        << part.mtoonShadingToony
                        << '\n';


                    // ===== MToon 그림자 텍스처 =====

                    auto shadeInfo = mtoon.find("shadeMultiplyTexture");

                    if (shadeInfo != mtoon.end() &&
                        shadeInfo->is_object())
                    {
                        auto indexField = shadeInfo->find("index");

                        if (indexField != shadeInfo->end() &&
                            indexField->is_number_integer())
                        {
                            const std::int64_t textureIndex =
                                indexField->get<std::int64_t>();

                            // 현재 Vertex는 UV 채널 하나만 보관하므로
                            // 기본 텍스처와 UV 채널이 같을 때만 지원
                            int shadeUvSet = 0;

                            auto uvField = shadeInfo->find("texCoord");

                            if (uvField != shadeInfo->end() &&
                                uvField->is_number_integer())
                            {
                                shadeUvSet = uvField->get<int>();
                            }

                            if (shadeUvSet != uvSet)
                            {
                                std::cerr
                                    << "Shade texture UV set unsupported: "
                                    << shadeUvSet << '\n';
                            }
                            else if (textureIndex >= 0 &&
                                static_cast<std::uint64_t>(
                                    textureIndex) < data->textures_count)
                            {
                                const cgltf_texture& shadeTexture =
                                    data->textures[textureIndex];

                                const cgltf_image* image =
                                    shadeTexture.image;

                                if (image)
                                {
                                    auto found = textureCache.find(image);

                                    if (found != textureCache.end())
                                    {
                                        // 이미 로드된 텍스처 재사용
                                        part.shadeTexture = found->second;
                                    }
                                    else
                                    {
                                        part.shadeTexture =
                                            loadImage(image, path);

                                        textureCache[image] =
                                            part.shadeTexture;
                                    }
                                }
                            }
                        }
                    }

                    std::cout
                        << "  Shade texture: "
                        << (part.shadeTexture ? "Loaded" : "None")
                        << '\n';


                    break;
                }
            }
            // ===== Normal Map / Tangent 진단 =====
            if (primitive.material)
            {
                const cgltf_material* material =
                    primitive.material;

                const bool hasNormalMap =
                    material->normal_texture.texture != nullptr;

                const cgltf_accessor* tangent =
                    cgltf_find_accessor(
                        &primitive,
                        cgltf_attribute_type_tangent,
                        0
                    );

                std::cout
                    << "[Normal Map] "
                    << (material->name
                        ? material->name : "Unnamed")
                    << " | Texture: "
                    << (hasNormalMap ? "Yes" : "No")
                    << " | Tangent: "
                    << (tangent ? "Yes" : "No")
                    << '\n';
            }

            if (part.hasMToon) {
                auto& tone = settings.materials.at(part.materialKey);
                tone.role = inferRole(part.materialKey);
                if (tone.role == Role::Detail || tone.role == Role::Iris) tone.line = .35f;
                auto folder = path;
                folder += ".masks";
                auto file = folder / (std::to_string(primitive.material - data->materials) + ".png");
                if (!masks.contains(part.materialKey) && std::filesystem::is_regular_file(file)) {
                    try { loadMask(part.materialKey,file); }
                    catch (const std::exception& ex) { std::cerr<<"Mask skipped: "<<ex.what()<<'\n'; }
                }
            }
            parts.push_back(std::move(part));
        }
    }

    if (parts.empty())
        throw std::runtime_error(
            "No supported meshes found"
        );

    std::cout << "glTF loaded: "
        << parts.size()
        << " mesh parts\n";

    std::size_t mtoonPartCount = 0;

    for (const Part& part : parts)
    {
        if (part.hasMToon)
            ++mtoonPartCount;
    }

    std::cout << "MToon materials: " << settings.materials.size() << '\n';
    std::cout << "MToon-enabled parts: "
        << mtoonPartCount
        << " / " << parts.size() << '\n';

    // GPU 스키닝 행렬용 UBO
    glGenBuffers(1, &skinUBO);

    glBindBuffer(GL_UNIFORM_BUFFER, skinUBO);

    glBufferData(
        GL_UNIFORM_BUFFER,
        sizeof(Skeleton::Palette),
        nullptr,
        GL_DYNAMIC_DRAW
    );

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

}


void GltfModel::draw(
    const Shader& shader,
    const glm::mat4& modelMatrix
) const
{
    // GPU 스키닝 UBO 연결
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, skinUBO);

    // ===== 1. 머터리얼별 렌더링 목록 구성 =====

    std::vector<const Part*> opaqueParts;
    std::vector<const Part*> maskParts;
    std::vector<const Part*> blendZWriteParts;
    std::vector<const Part*> blendParts;

    for (const Part& part : parts)
    {
        switch (part.alphaMode)
        {
        case Part::AlphaMode::Opaque:
            opaqueParts.push_back(&part);
            break;

        case Part::AlphaMode::Mask:
            maskParts.push_back(&part);
            break;

        case Part::AlphaMode::Blend:
            if (part.transparentWithZWrite)
                blendZWriteParts.push_back(&part);
            else
                blendParts.push_back(&part);
            break;
        }
    }

    // MToon Render Queue Offset 오름차순 정렬
    auto sortByQueue = [](const Part* a, const Part* b)
        {
            return a->renderQueueOffset <
                b->renderQueueOffset;
        };

    std::stable_sort(
        blendZWriteParts.begin(),
        blendZWriteParts.end(),
        sortByQueue
    );

    std::stable_sort(
        blendParts.begin(),
        blendParts.end(),
        sortByQueue
    );

    // ===== 2. 메시 한 개 렌더링 =====

    const auto& [red, green, blue] = settings.light;
    shader.setVec4("lightTint", glm::vec4(red, green, blue, 1.f) * settings.intensity);
    const auto& look = settings.look;
    const auto& [ar, ag, ab] = look.ambientColor;
    shader.setVec4("ambientLight", glm::vec4(ar, ag, ab, 1.f) * look.ambient);
    shader.setVec4("grade", glm::vec4(std::exp2(look.exposure), look.contrast,
                                      look.saturation, look.highlights));
    shader.setVec4("faceWeights", faceWeights);
    shader.setFloat("matcapGain", settings.matcapGain);
    const int head = skeleton->humanoidNodeIndex("head");
    auto frame = head >= 0 ? modelMatrix * skeleton->worldTransform(head) : modelMatrix;
    if (skeleton->isVrm0()) { frame[0] *= -1.f; frame[2] *= -1.f; }
    shader.setMat4("headFrame",frame);
    int neck = skeleton->humanoidNodeIndex("neck");
    glm::vec4 neckAnchor(0);
    if (neck >= 0 && head >= 0) {
        neckAnchor = modelMatrix * skeleton->worldTransform(neck)[3];
        neckAnchor.w = glm::length(glm::vec3(frame[3]-neckAnchor));
    }
    shader.setVec4("neckAnchor",neckAnchor);
    shader.setVec4("style",glm::vec4(settings.face,settings.skin,settings.hair,settings.eye));
    shader.setFloat("sparkle",settings.sparkle);
    shader.setFloat("rimGain", settings.rimGain);
    const auto outline = settings.outline, rim = settings.rim, matcap = settings.matcap;
    auto renderPart = [&](const Part& part)
        {
            const Tone local = part.hasMToon ? settings.materials.at(part.materialKey) : Tone{};
            shader.setInt("role", settings.styled ? int(local.role) : 0);
            shader.setFloat("styleWeight",local.strength);
            shader.setFloat("shadowStrength", settings.global.shadow * local.shadow);
            const glm::mat4& nodeWorld =
                skeleton->worldTransform(part.nodeIndex);

            shader.setMat4(
                "model",
                modelMatrix * nodeWorld
            );

            // 기존 GPU 스키닝
            if (part.skinIndex >= 0)
            {
                Skeleton::Palette palette;

                const auto jointCount = skeleton->buildPalette(
                    part.skinIndex,
                    part.nodeIndex,
                    palette
                );

                glBindBuffer(GL_UNIFORM_BUFFER, skinUBO);

                glBufferSubData(
                    GL_UNIFORM_BUFFER,
                    0,
                    jointCount * sizeof(glm::mat4),
                    palette.data()
                );

                glBindBuffer(GL_UNIFORM_BUFFER, 0);

                shader.setInt("useSkinning", 1);
            }
            else
            {
                shader.setInt("useSkinning", 0);
            }

            // 기존 기본 머터리얼
            shader.setVec4(
                "baseColorFactor",
                part.baseColor
            );

            // 기존 MToon 파라미터
            shader.setInt(
                "hasMToon",
                part.hasMToon ? 1 : 0
            );

            shader.setVec4(
                "mtoonShadeColor",
                part.mtoonShadeColor
            );

            shader.setFloat(
                "mtoonShadingShift",
                part.mtoonShadingShift + settings.global.shift + local.shift
            );

            shader.setFloat(
                "mtoonShadingToony",
                part.mtoonShadingToony + settings.global.toony + local.toony
            );

            // 새 알파 모드
            shader.setInt(
                "alphaMode",
                static_cast<int>(part.alphaMode)
            );

            shader.setFloat(
                "alphaCutoff",
                part.alphaCutoff
            );

            // 기존 텍스처
            shader.setInt("baseTexture", 0);
            glActiveTexture(GL_TEXTURE0);

            if (part.texture)
            {
                shader.setInt("hasTexture", 1);
                part.texture->bind();
            }
            else
            {
                shader.setInt("hasTexture", 0);
                glBindTexture(GL_TEXTURE_2D, 0);
            }

            // ===== MToon 그림자 텍스처 =====

// 기본 텍스처는 GL_TEXTURE0 사용 중
// 그림자 텍스처는 GL_TEXTURE1 사용
            shader.setInt("shadeTexture", 1);

            glActiveTexture(GL_TEXTURE1);

            if (part.shadeTexture)
            {
                shader.setInt("hasShadeTexture", 1);
                part.shadeTexture->bind();
            }
            else
            {
                shader.setInt("hasShadeTexture", 0);
                glBindTexture(GL_TEXTURE_2D, 0);
            }

            // 활성 텍스처 유닛을 기존 0번으로 복구
            glActiveTexture(GL_TEXTURE0);


            // ===== Normal Map 바인딩 =====

            // 0: 기본 텍스처
            // 1: MToon 그림자 텍스처
            // 2: 노멀맵
            shader.setInt("normalMapTexture", 2);

            shader.setFloat(
                "normalScale",
                part.normalScale
            );

            glActiveTexture(GL_TEXTURE2);

            if (part.normalTexture)
            {
                shader.setInt("hasNormalMap", 1);
                part.normalTexture->bind();
            }
            else
            {
                shader.setInt("hasNormalMap", 0);
                glBindTexture(GL_TEXTURE_2D, 0);
            }

            // 노멀맵을 유지한 상태에서 렌더링
            glActiveTexture(GL_TEXTURE0);

            auto bindMap = [&](int unit, const char* sampler, const char* flag,
                               const std::shared_ptr<Texture2D>& map) {
                shader.setInt(sampler, unit);
                shader.setInt(flag, map ? 1 : 0);
                glActiveTexture(GL_TEXTURE0 + unit);
                if (map) map->bind();
                else glBindTexture(GL_TEXTURE_2D, 0);
            };
            bindMap(3, "matcapMap", "hasMatcap", part.matcap);
            bindMap(4, "rimMask", "hasRimMask", part.rimMask);
            bindMap(5, "widthMask", "hasWidthMask", part.widthMask);
            bindMap(6, "emissionMap", "hasEmissionMap", part.emissionMap);
            auto mask = masks.find(part.materialKey);
            bindMap(7,"styleMask","hasStyleMask",local.mask && mask!=masks.end() ? mask->second : nullptr);
            shader.setInt("legacyMToon", part.legacyMToon);
            shader.setVec4("emissionColor", part.emissionColor);
            shader.setInt("previewMatcap", matcap == EffectMode::Preview);
            shader.setVec4("matcapColor", matcap == EffectMode::Off ? glm::vec4(0.f) : part.matcapColor);
            shader.setVec4("rimColor", rim == EffectMode::Preview ?
                glm::vec4(.36f, .45f, .62f, 1.f) :
                rim == EffectMode::Off ? glm::vec4(0.f) : part.rimColor);
            shader.setFloat("rimPower", part.rimPower);
            shader.setFloat("rimLift", part.rimLift);
            shader.setFloat("rimLighting", part.rimLighting);
            shader.setInt("outlinePass", 0);
            if (part.cullMode != 0) {
                glEnable(GL_CULL_FACE);
                glCullFace(part.cullMode == 1 ? GL_FRONT : GL_BACK);
            }
            part.mesh->draw();
            if (part.cullMode != 0) {
                glCullFace(GL_BACK);
                glDisable(GL_CULL_FACE);
            }

            const bool preview = outline == EffectMode::Preview;
            if (part.hasMToon && outline != EffectMode::Off &&
                (preview || part.outlineWidth > 0.f))
            {
                shader.setInt("outlinePass", 1);
                shader.setInt("screenOutline", preview || part.screenOutline);
                shader.setFloat("outlineWidth", settings.width * (settings.styled ? local.line : 1.f)
                    * (preview ? .002f : part.outlineWidth));
                shader.setVec4("outlineColor", part.outlineColor);
                shader.setFloat("outlineLighting", part.outlineLighting);
                glEnable(GL_CULL_FACE);
                glCullFace(GL_FRONT);
                part.mesh->draw();
                glCullFace(GL_BACK);
                glDisable(GL_CULL_FACE);
            }
        };

    // ===== 3. OPAQUE / MASK =====
    // 불투명 파트를 먼저 그려 깊이 버퍼 채우기

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);

    for (const Part* part : opaqueParts)
        renderPart(*part);

    for (const Part* part : maskParts)
        renderPart(*part);

    // ===== 4. BLEND =====
    // 반투명 픽셀을 배경과 혼합

    glEnable(GL_BLEND);

    glBlendFuncSeparate(
        GL_SRC_ALPHA,
        GL_ONE_MINUS_SRC_ALPHA,
        GL_ONE,
        GL_ONE_MINUS_SRC_ALPHA
    );

    // MToon: 투명하지만 깊이 기록 허용
    glDepthMask(GL_TRUE);

    for (const Part* part : blendZWriteParts)
        renderPart(*part);

    // 일반 반투명: 깊이 테스트는 유지,
    // 깊이 버퍼 기록만 중지
    glDepthMask(GL_FALSE);

    for (const Part* part : blendParts)
        renderPart(*part);

    // ===== 5. OpenGL 상태 복원 =====

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    for (int unit = 7; unit >= 3; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    // 노멀맵 해제
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);

    // 그림자 텍스처 해제
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);

    // 기본 텍스처 유닛 복구
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
}


Skeleton& GltfModel::getSkeleton()
{
    return *skeleton;
}

void GltfModel::loadMask(const std::string& key, const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    auto size=input.tellg();
    if(size<=0 || size>64*1024*1024) throw std::runtime_error("Invalid mask size");
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(bytes.data()),size)) throw std::runtime_error("Mask read failed");
    masks[key]=std::make_shared<Texture2D>(bytes.data(),bytes.size());
}

GltfModel::~GltfModel()
{
    if (skinUBO != 0)
        glDeleteBuffers(1, &skinUBO);
}



void GltfModel::updateFace(
    float blinkWeight,
    float mouthWeight,
    float happyWeight)
{
    updateFace(FaceWeights{blinkWeight,mouthWeight,happyWeight});
}

void GltfModel::updateFace(const FaceWeights& face)
{
    auto values=face.arkit.values;
    float blinkWeight=face.blink,mouthWeight=face.mouth,happyWeight=face.happy;
    auto route=[&](float& legacy,int left,int right,bool hasLegacy) {
        // Preserve authored VRM expressions for legacy controls when no
        // individual channel is driving this expression.
        if(hasLegacy && !face.arkit.present[left] && !face.arkit.present[right]) return;
        if(mappedShapes[left] && mappedShapes[right]) {
            values[left]=std::max(values[left],legacy);
            values[right]=std::max(values[right],legacy);
            legacy=0;
        } else {
            if(!mappedShapes[left]) legacy=std::max(legacy,values[left]);
            if(!mappedShapes[right]) legacy=std::max(legacy,values[right]);
            if(legacy>0) values[left]=values[right]=0;
        }
    };
    route(blinkWeight,ark::eyeBlinkLeft,ark::eyeBlinkRight,hasBlink);
    route(mouthWeight,ark::jawOpen,ark::jawOpen,hasJaw);
    route(happyWeight,ark::mouthSmileLeft,ark::mouthSmileRight,hasSmile);
    for(auto& part:parts) part.mesh->blendShapes(values);
    blinkWeight = glm::clamp(
        blinkWeight, 0.0f, 1.0f
    );

    mouthWeight = glm::clamp(
        mouthWeight, 0.0f, 1.0f
    );

    happyWeight = glm::clamp(
        happyWeight, 0.0f, 1.0f
    );

    if (binaryBlink) blinkWeight = blinkWeight >= .5f ? 1.f : 0.f;
    if (binaryMouth) mouthWeight = mouthWeight >= .5f ? 1.f : 0.f;
    if (binaryHappy) happyWeight = happyWeight >= .5f ? 1.f : 0.f;

    faceWeights = {blinkWeight, mouthWeight, happyWeight, skeleton->isVrm0() ? 1.f : 0.f};
}
