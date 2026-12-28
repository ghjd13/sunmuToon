#include "../BodyRig.h"
#include "../Vmc.h"
#include <iostream>

using V=glm::vec3;
using namespace tracking;
#define CHECK(x) do { if(!(x)) {std::cerr<<"failed line "<<__LINE__<<" "<<#x<<std::endl;return 1;} } while(false)
int main(int argc,char** argv) {
    CHECK(argc>1);
    for(int arg=1;arg<argc;arg++) {
        cgltf_options opts{}; cgltf_data* data=nullptr;
        CHECK(cgltf_parse_file(&opts,argv[arg],&data)==cgltf_result_success);
        CHECK(cgltf_load_buffers(&opts,data,argv[arg])==cgltf_result_success);
        Skeleton rig(data);
        cgltf_free(data);
        auto id=[&](std::string name){return rig.humanoidNodeIndex(name);};
        auto at=[&](std::string name){return V(rig.worldTransform(id(name))[3]);};
        BodyRig body;
        BodyFrame f; f.found=true;
        V lengths[2]{};
        for(int i=0;i<2;++i) {
            std::string side=i?"right":"left";
            float s=i?-1.f:1.f;
            auto a=at(side+"UpperArm"),b=at(side+"LowerArm"),w=at(side+"Hand");
            lengths[i]={glm::length(b-a),glm::length(w-b),0};
            std::cout<<side<<" arm x "<<a.x<<" -> "<<w.x<<std::endl;
            f.pose[11+i]={320+s*80,220,0,1};
            f.pose[13+i]={320+s*180,220,0,1};
            f.pose[15+i]={320+s*180,120,0,1};
            f.pose[23+i]={320+s*60,420,0,1};
            auto& h=f.hands[i]; h[0]=f.pose[15+i];
            for(int k=0;k<5;++k) for(int j=0;j<4;++j)
                h[1+4*k+j]={h[0].x+s*(k-2)*9,90.f-j*9,0,1};
        }
        auto run=[&](Vmc* stream=nullptr) {
            rig.resetPose();
            body.apply(rig,f,false);
            if(stream) for(auto& [name,bone]:stream->bones)
                rig.setVmcRotation(name,bone.rotation,stream->normalized);
            rig.update();
        };
        run();
        std::cout<<"arms "<<body.arms<<" wrists "<<body.wrists<<" fingers "<<body.fingers<<std::endl;
        CHECK(body.arms==2 && body.wrists==2 && body.fingers>=6);
        int tested=0;
        for(int i=0;i<2;++i) {
            std::string side=i?"right":"left";
            auto a=at(side+"UpperArm"),b=at(side+"LowerArm"),w=at(side+"Hand");
            CHECK(std::abs(glm::length(b-a)-lengths[i].x)<.0001f);
            CHECK(std::abs(glm::length(w-b)-lengths[i].y)<.0001f);
            CHECK(glm::distance(w-a,V(i?-1:1,1,0)*((lengths[i].x+lengths[i].y)*.5f))<.001f);
            CHECK(glm::dot(glm::normalize(at(side+"IndexProximal")-w),V(0,1,0))>.7f);
            for(int k=0;k<5;++k) for(int j=0;j<3;++j) {
                int n=id(side+BodyRig::joint(rig.isVrm0(),k,j));
                if(n<0) continue;
                CHECK(std::isfinite(rig.offset(n).w));
                ++tested;
            }
        }
        CHECK(tested==body.fingers);
        auto right=at("rightHand");
        int finger=id("leftIndexIntermediate");
        auto straight=rig.offset(finger);
        f.hands[0][7].y=f.hands[0][6].y; f.hands[0][7].z=10;
        run();
        CHECK(std::abs(glm::dot(straight,rig.offset(finger)))<.95f);
        CHECK(glm::distance(right,at("rightHand"))<.0001f);
        f.pose[11].y-=35;
        run();
        CHECK(std::abs(rig.offset(id("spine")).z)>.01f);
        f.pose[15].x=200; f.pose[16].x=440;
        run();
        CHECK(at("leftHand").x<at("leftUpperArm").x);
        CHECK(at("rightHand").x>at("rightUpperArm").x);
        // Bad monocular depth must not place the elbows or hands behind the torso.
        for(int i=0;i<2;++i) {
            f.pose[13+i].z=110;
            f.pose[15+i].z=250;
        }
        run();
        for(int i=0;i<2;++i) {
            std::string side=i?"right":"left";
            V a=at(side+"UpperArm"), b=at(side+"LowerArm"), w=at(side+"Hand");
            CHECK(b.z>=a.z-.0001f && w.z>=a.z-.0001f);
            CHECK(std::abs(glm::length(b-a)-lengths[i].x)<.0001f);
            CHECK(std::abs(glm::length(w-b)-lengths[i].y)<.0001f);
        }
        Vmc stream;
        stream.normalized=true;
        stream.bones["leftHand"]={{1,0,0,0},1};
        run(&stream);
        CHECK(std::abs(rig.offset(id("leftHand")).w)>.999f);
        f.pose[15].score=0;
        run(); CHECK(body.arms==1 && body.partial==1);
        CHECK(at("leftLowerArm").z>=at("leftUpperArm").z-.0001f);
        CHECK(at("leftHand").z>at("leftUpperArm").z);
        f.found=false;
        run(); CHECK(!body.arms && !body.wrists && !body.fingers);
    }
}
