#include "Skeleton.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {
using Json = nlohmann::json;
using V = glm::vec3;
using M = glm::mat4;
V vectorOf(const Json& v, V fallback = V(0)) {
    if (v.is_array() && v.size() == 3) return {v[0].get<float>(), v[1].get<float>(), v[2].get<float>()};
    if (v.is_object()) return {v.value("x",0.f), v.value("y",0.f), v.value("z",0.f)};
    return fallback;
}
V unit(V v, V fallback) {
    float d = glm::dot(v,v);
    return d > 1e-12f && std::isfinite(d) ? v / std::sqrt(d) : fallback;
}
V point(const M& m, V p) { return V(m * glm::vec4(p,1)); }
}

void Skeleton::readSprings(const cgltf_data* data) {
    Json root;
    for (size_t i=0; i<data->data_extensions_count; ++i) {
        auto& ext = data->data_extensions[i];
        if (!ext.name || !ext.data || std::strcmp(ext.name, legacyVrm ? "VRM" : "VRMC_springBone")) continue;
        auto json = Json::parse(ext.data);
        root = legacyVrm ? json.value("secondaryAnimation",Json::object()) : std::move(json);
        break;
    }
    if (!root.is_object()) return;
    auto valid = [&](int n) { return n >= 0 && size_t(n) < parents.size(); };
    auto addCollider = [&](int n,const Json& shape) {
        V start = vectorOf(shape.value("offset",Json{}));
        V end = vectorOf(shape.value("tail",Json{}),start);
        colliders.push_back({n,start,end,std::max(0.f,shape.value("radius",0.f))});
    };
    std::vector<std::vector<int>> groups;
    if (!legacyVrm) {
        for (auto& c : root["colliders"]) {
            auto& shape = c["shape"];
            if (shape.contains("sphere")) addCollider(c.value("node",-1),shape["sphere"]);
            else if (shape.contains("capsule")) addCollider(c.value("node",-1),shape["capsule"]);
            else addCollider(-1, Json::object());
        }
    }
    for (auto& group : root["colliderGroups"]) {
        auto& ids = groups.emplace_back();
        for (auto& c : group["colliders"]) {
            if (legacyVrm) {
                ids.push_back(int(colliders.size()));
                addCollider(group.value("node",-1),c);
            } else if (c.is_number_integer()) ids.push_back(c.get<int>());
        }
    }
    std::vector<bool> used(parents.size());
    for (auto& group : root[legacyVrm ? "boneGroups" : "springs"]) {
        int center = group.value("center",-1);
        std::vector<int> ids;
        for (auto& g : group["colliderGroups"]) {
            if (!g.is_number_unsigned() || g.get<size_t>() >= groups.size()) continue;
            for (int id : groups[g.get<size_t>()])
                if (id >= 0 && size_t(id)<colliders.size() && valid(colliders[id].node)) ids.push_back(id);
        }
        auto add = [&](int n,int child,const Json& j) {
            if (!valid(n) || !valid(child) || used[n] || parents[child]!=n) return;
            V axis(baseLocal[child][3]);
            if (glm::dot(axis,axis)<1e-10f) return;
            used[n]=true;
            Spring s{};
            s.node=n;
            s.center=valid(center)?center:-1;
            s.axis=axis;
            s.colliders=ids;
            s.stiffness=glm::clamp(j.value("stiffness",j.value("stiffiness",1.f)),0.f,100.f);
            s.drag=glm::clamp(j.value("dragForce",.4f),0.f,1.f);
            s.radius=std::max(0.f,j.value("hitRadius",0.f));
            s.gravity=vectorOf(j.value("gravityDir",Json{}),V(0,-1,0))*j.value("gravityPower",0.f);
            if (legacyVrm) s.gravity *= V(-1,1,-1);
            springs.push_back(std::move(s));
        };
        if (legacyVrm) {
            for (int n : group["bones"].get<std::vector<int>>()) {
                // 0.x lists chain roots. Follow the first child until the end bone.
                while (valid(n) && !used[n] && data->nodes[n].children_count) {
                    int child=int(data->nodes[n].children[0]-data->nodes);
                    add(n,child,group);
                    n=child;
                }
            }
        } else {
            auto& joints=group["joints"];
            for (size_t i=1;i<joints.size();++i)
                add(joints[i-1].value("node",-1),joints[i].value("node",-1),joints[i-1]);
        }
    }
    std::cout<<"Spring joints: "<<springs.size()<<", colliders: "<<colliders.size()<<'\n';
}

void Skeleton::resetSprings() {
    springTime=0;
    for (auto& s:springs) {
        s.initialized=false;
        s.rotation=glm::quat(1,0,0,0);
    }
}

void Skeleton::simulateSprings(float dt, bool enabled) {
    if (springs.empty()) return;
    if (!enabled) { resetSprings(); return; }
    constexpr float step=1.f/60.f;
    springTime+=glm::clamp(dt,0.f,.05f);
    int steps=int(springTime/step);
    springTime-=steps*step;
    // The animated world transforms are already available. Advance each chain
    // root-to-tip, storing the two previous tip positions in center space.
    for (int k=0;k<steps;++k) {
        for (auto& s:springs) {
            int n=s.node;
            if (parents[n]<0) continue;
            const M rest=worldMatrices[parents[n]]*baseLocal[n]*poseOffsets[n];
            const V origin(rest[3]), axis=glm::mat3(rest)*s.axis;
            float len=glm::length(axis);
            if (!(len>1e-6f)) continue;
            const V dir=axis/len;
            const M center=s.center>=0 ? worldMatrices[s.center] : M(1);
            const M invCenter=glm::inverse(center);
            if (!s.initialized) {
                s.previous=s.current=point(invCenter,origin+axis);
                s.initialized=true;
            }
            V next=point(center,s.current+(s.current-s.previous)*(1.f-s.drag))
                +step*(dir*s.stiffness+s.gravity);
            next=origin+unit(next-origin,dir)*len;
            for (int id:s.colliders) {
                const auto& c=colliders[id];
                const M& bone=worldMatrices[c.node];
                V a=point(bone,c.offset), ab=point(bone,c.tip)-a;
                V nearest=a+ab*glm::clamp(glm::dot(next-a,ab)/std::max(glm::dot(ab,ab),1e-10f),0.f,1.f);
                V delta=next-nearest;
                float r=s.radius+c.radius;
                if (glm::dot(delta,delta)<r*r)
                    next=origin+unit(nearest+unit(delta,dir)*r-origin,dir)*len;
            }
            // Limit flips when overlapping colliders leave no valid solution.
            V goal=unit(next-origin,dir);
            float cosine=glm::dot(goal,dir);
            if (cosine<.26f)
                goal=unit(.26f*dir+.966f*unit(goal-dir*cosine,V(0)),dir);
            s.previous=s.current;
            s.current=point(invCenter,origin+goal*len);
            V local=unit(glm::inverse(glm::mat3(rest))*goal,glm::normalize(s.axis));
            s.rotation=glm::quat(glm::normalize(s.axis),local);
            worldMatrices[n]=rest*glm::mat4_cast(s.rotation);
        }
    }
    for (const auto& s:springs)
        poseOffsets[s.node]*=glm::mat4_cast(s.rotation);
    update();
}
