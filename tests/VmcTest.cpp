#define NOMINMAX
#include <winsock2.h>
#include "../Vmc.h"
#include "../Animator.h"
#include <cassert>
#include <bit>
#include <iostream>
using std::string;
string str(string s) { s.resize((s.size()+4)&~size_t(3)); return s; }
string word(uint32_t v) { v=htonl(v); return string((char*)&v,4); }
string num(float f) { return word(std::bit_cast<uint32_t>(f)); }
string bundle(string s) { return str("#bundle")+word(0)+word(1)+word(uint32_t(s.size()))+s; }
string val(string name,float v) { return str("/VMC/Ext/Blend/Val")+str(",sf")+str(name)+num(v); }
int main(int argc,char** argv) {
    Vmc receiver;
    receiver.port=49387;
    assert(receiver.start());
    Vmc duplicate; duplicate.port=receiver.port; assert(!duplicate.start());
    SOCKET sender=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(49387);
    addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    auto send=[&](string s){
        assert(sendto(sender,s.data(),int(s.size()),0,(sockaddr*)&addr,sizeof(addr))==int(s.size()));
        Sleep(10);
        receiver.poll(1);
    };
    auto apply=str("/VMC/Ext/Blend/Apply")+str(",");
    auto bone=str("/VMC/Ext/Bone/Pos")+str(",sfffffff")+str("Head")+string(12,0);
    send(bundle(bundle(bone+num(0)+num(.6f)+num(0)+num(.8f))));
    assert(receiver.bones.at("head").rotation.y<-.59f);
    for(int i=1;i<argc;i++) {
        cgltf_options options{};
        cgltf_data* data=nullptr;
        assert(cgltf_parse_file(&options,argv[i],&data)==cgltf_result_success);
        assert(cgltf_load_buffers(&options,data,argv[i])==cgltf_result_success);
        Skeleton skeleton(data);
        Animator animator;
        Motion motion;
        motion.springs=motion.idle=false;
        int head=skeleton.humanoidNodeIndex("head");
        assert(head>=0);
        auto forward=[&](const Vmc* stream) {
            animator.update(skeleton,.016f,0,0,0,false,motion,stream);
            return glm::normalize(glm::vec3(skeleton.worldTransform(head)[2]));
        };
        auto rest=forward(nullptr);
        for(bool normalized : {false,true}) {
            receiver.normalized=normalized;
            auto full=forward(&receiver);
            assert(glm::distance(rest,full)>.3f);
            assert(glm::distance(rest,forward(nullptr))<.001f);
            auto step=[&](const Vmc* stream,bool local=false) {
                animator.update(skeleton,.016f,0,0,0,false,motion,stream,100.f,local);
                return glm::normalize(glm::vec3(skeleton.worldTransform(head)[2]));
            };
            auto first=step(&receiver);
            assert(glm::distance(rest,first)>.01f && glm::distance(rest,first)<glm::distance(rest,full));
            for(int j=0;j<50;++j) step(&receiver);
            assert(glm::distance(full,step(&receiver))<.002f);
            assert(glm::distance(rest,step(nullptr))>.1f);
            for(int j=0;j<40;++j) step(nullptr);
            assert(glm::distance(rest,step(&receiver,true))<.001f);
        }
        cgltf_free(data);
        std::cout<<"Pose OK "<<argv[i]<<"\n";
    }
    send(val("Joy",.75f));
    std::optional<FaceWeights> f;
    receiver.merge(f); assert(!f);
    send(apply);
    receiver.merge(f); assert(f && f->happy==.75f && !f->hasBlink);
    FaceAnimator animator;
    bool blink=false;
    for(int i=0;i<140;i++) blink|=animator.update(.05f,false,false,false,0,&*f).blink>.4f;
    assert(blink);
    send(val("Blink_L",1.2f));
    send(val("aa",.5f));
    send(bundle(apply));
    receiver.merge(f);
    assert(f->blink==1 && f->hasBlink && f->mouth==.5f);
    send(bone+string(16,0));
    send(str("#bundle")+string(8,0)+word(999));
    assert(receiver.bones.at("head").rotation.y<-.59f);
    receiver.poll(1.36);
    f.reset(); receiver.merge(f);
    assert(!f && receiver.bones.empty());
    closesocket(sender);
    receiver.stop();
    assert(duplicate.start());
    std::cout<<"VMC loopback OK\n";
}
