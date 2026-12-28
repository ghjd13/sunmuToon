#pragma once
#include "BodyFrame.h"
#include "Skeleton.h"
#include <algorithm>
#include <optional>

namespace tracking {
struct BodyRig {
    using V=glm::vec3;
    using Q=glm::quat;
    static constexpr Q identity{1,0,0,0};
    std::optional<V> neutral;
    std::optional<float> pitchZero;
    int arms{}, partial{}, wrists{}, fingers{};
    static V xyz(Point p) { return {p.x,-p.y,-p.z}; }
    static bool good(Point p) {
        return p.score>=.5f && std::isfinite(p.x+p.y+p.z);
    }
    static bool valid(V v) { return glm::dot(v,v)>1e-10f && std::isfinite(glm::dot(v,v)); }
    static Q aim(V a,V b) {
        if(!valid(a) || !valid(b)) return identity;
        a=glm::normalize(a); b=glm::normalize(b);
        float d=glm::clamp(glm::dot(a,b),-1.f,1.f);
        if(d<-.99999f) return glm::angleAxis(3.14159265f,glm::normalize(
            glm::cross(a,std::abs(a.y)<.9f?V(0,1,0):V(1,0,0))));
        return glm::normalize(Q(1+d,glm::cross(a,b)));
    }
    static std::optional<Q> palm(V index,V little) {
        V forward=index+little, normal=glm::cross(index,little);
        if(!valid(forward)||!valid(normal)) return {};
        forward=glm::normalize(forward); normal=glm::normalize(normal);
        return glm::normalize(glm::quat_cast(glm::mat3(forward,glm::cross(normal,forward),normal)));
    }
    // Solve the triangle in the plane selected by the observed elbow.
    static bool solve(V upper,V lower,float a,float b,V& elbow,V& wrist) {
        if(a<1e-4f || b<1e-4f || !valid(upper) || !valid(lower) || !valid(upper+lower)) return false;
        V axis=glm::normalize(upper+lower);
        float reach=glm::length(upper+lower)*(a+b)/(glm::length(upper)+glm::length(lower));
        float d=std::clamp(reach,std::abs(a-b)+1e-5f,a+b);
        float along=(a*a-b*b+d*d)/(2*d);
        V pole=upper-axis*glm::dot(axis,upper);
        if(!valid(pole)) pole=glm::cross(axis,std::abs(axis.z)<.95f?V(0,0,1):V(0,1,0));
        elbow=axis*along+glm::normalize(pole)*std::sqrt(std::max(0.f,a*a-along*along));
        wrist=axis*d;
        return true;
    }
    // Front-facing webcam mode: keep the joint on the visible side of
    // the shoulder plane while preserving segment length and screen angle.
    static V frontSegment(V segment,V front,float minDepth) {
        float depth=glm::dot(segment,front);
        if(depth>=minDepth) return segment;
        float length=glm::length(segment);
        V planar=segment-front*depth;
        if(!valid(planar)) planar=glm::cross(front,V(1,0,0));
        return front*minDepth+glm::normalize(planar)*
            std::sqrt(std::max(0.f,length*length-minDepth*minDepth));
    }
    static std::string joint(bool legacy,int finger,int j) {
        constexpr const char* names[]={"Thumb","Index","Middle","Ring","Little"};
        constexpr const char* parts[]={"Proximal","Intermediate","Distal"};
        constexpr const char* thumb[]={"Metacarpal","Proximal","Distal"};
        return std::string(names[finger])+((!legacy && !finger)?thumb:parts)[j];
    }
    void apply(Skeleton& rig,const BodyFrame& frame,bool wave) {
        arms=partial=wrists=fingers=0;
        auto& p=frame.pose;
        if(!frame.found || !good(p[11]) || !good(p[12])) return;
        V across=xyz(p[11])-xyz(p[12]);
        if(glm::length(across)<10) return;
        auto node=[&](const std::string& name){return rig.humanoidNodeIndex(name);};
        auto pos=[&](int n){return V(rig.worldTransform(n)[3]);};
        // Convert a world-space delta into the bone's current local axes.
        auto turn=[&](int n,Q delta) {
            if(n<0) return;
            glm::mat3 axes(rig.worldTransform(n));
            for(int i=0;i<3;++i) {
                if(!valid(axes[i])) return;
                axes[i]=glm::normalize(axes[i]);
            }
            Q q=glm::normalize(glm::quat_cast(axes));
            rig.setOffset(n,glm::normalize(rig.offset(n)*glm::conjugate(q)*delta*q));
        };
        V dir=glm::normalize(across);
        if(!neutral) neutral=dir;
        float pitch=0;
        if(good(p[23]) && good(p[24])) {
            V up=xyz(p[11])+xyz(p[12])-xyz(p[23])-xyz(p[24]);
            if(up.y>10) {
                float tilt=std::atan2(up.z,up.y);
                if(!pitchZero) pitchZero=tilt;
                pitch=std::clamp(tilt-*pitchZero,-.55f,.55f);
            }
        }
        Q tilt=aim(*neutral,dir);
        if(tilt.w<.91f) tilt=glm::slerp(identity,tilt,.85f/glm::angle(tilt));
        Q torso=tilt*glm::angleAxis(pitch,V(1,0,0));
        int spine=node("spine"),chest=node("chest");
        rig.update();
        turn(spine,chest<0?torso:glm::slerp(identity,torso,.4f));
        turn(chest,spine<0?torso:glm::slerp(identity,torso,.6f));
        rig.update();
        for(auto side:{"leftShoulder","rightShoulder"})
            turn(node(side),glm::slerp(identity,tilt,.2f));
        rig.update();
        for(int i=0;i<2;++i) {
            if(!i && wave) continue;
            std::string side=i?"right":"left";
            int u=node(side+"UpperArm"),l=node(side+"LowerArm"),w=node(side+"Hand");
            if(u<0 || l<0 || w<0 || !good(p[13+i])) continue;
            V a=pos(l)-pos(u), b=pos(w)-pos(l), elbow,wrist;
            V observed=xyz(p[13+i]);
            V front=torso*V(0,0,1);
            V upperRay=observed-xyz(p[11+i]);
            if(!valid(upperRay) || !valid(a) || !valid(b)) continue;
            if(!good(p[15+i])) {
                // A desk often hides the wrist. Still follow the visible elbow.
                V direction=frontSegment(glm::normalize(upperRay),front,0.f);
                Q upper=aim(a,direction);
                turn(u,upper);
                V resting=glm::normalize(direction+front*.6f);
                turn(l,glm::conjugate(upper)*aim(upper*b,resting)*upper);
                ++partial;
                continue;
            }
            if(!solve(upperRay,xyz(p[15+i])-observed,
                      glm::length(a),glm::length(b),elbow,wrist)) continue;
            V forearm=wrist-elbow;
            elbow=frontSegment(elbow,front,0.f);
            wrist=elbow+frontSegment(forearm,front,-glm::dot(elbow,front));
            // All rotations below use the same world snapshot. Remove the
            // parent's cumulative change before writing each child's offset.
            Q upper=aim(a,elbow);
            Q lower=aim(upper*b,wrist-elbow)*upper;
            turn(u,upper);
            turn(l,glm::conjugate(upper)*lower);
            ++arms;
            const auto& h=frame.hands[i];
            int index=node(side+"IndexProximal"),little=node(side+"LittleProximal");
            if(!good(h[0]) || !good(h[5]) || index<0) continue;
            V indexRay=pos(index)-pos(w), indexTarget=xyz(h[5])-xyz(h[0]);
            if(!valid(indexRay) || !valid(indexTarget)) continue;
            Q hand=aim(lower*indexRay,indexTarget)*lower;
            if(little>=0 && good(h[17])) {
                auto rest=palm(indexRay,pos(little)-pos(w));
                auto target=palm(indexTarget,xyz(h[17])-xyz(h[0]));
                if(rest && target) hand=*target*glm::conjugate(*rest);
            }
            turn(w,glm::conjugate(lower)*hand);
            ++wrists;
            for(int finger=0;finger<5;++finger) {
                int bones[3];
                for(int j=0;j<3;++j) bones[j]=node(side+joint(rig.isVrm0(),finger,j));
                Q parent=hand;
                for(int j=0;j<3;++j) {
                    int k=1+4*finger+j;
                    if(bones[j]<0 || !good(h[k]) || !good(h[k+1])) continue;
                    int from=j==2?1:j;
                    if(bones[from]<0 || bones[from+1]<0) continue;
                    // Distal tips have no required VRM node. Use the preceding phalanx.
                    V ray=pos(bones[from+1])-pos(bones[from]);
                    V goal=xyz(h[k+1])-xyz(h[k]);
                    if(!valid(ray) || !valid(goal)) continue;
                    Q child=aim(parent*ray,goal)*parent;
                    turn(bones[j],glm::conjugate(parent)*child);
                    parent=child;
                    ++fingers;
                }
            }
        }
    }
};
}
