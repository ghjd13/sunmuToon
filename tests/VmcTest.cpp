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
struct Metrics { float jitter{}, turnMs{}; };
static Metrics measure(Skeleton& rig,int fps,bool vmc,float beta) {
    Animator animator;
    Motion motion;
    motion.springs=motion.idle=false;
    Vmc stream;
    stream.normalized=true;
    const int head=rig.humanoidNodeIndex("head");
    const float dt=1.f/fps;
    auto tick=[&](float yaw,bool active=true) {
        if(vmc && active)
            stream.bones["head"]={glm::angleAxis(glm::radians(yaw),glm::vec3(0,1,0)),1};
        else stream.bones.clear();
        animator.update(rig,dt,vmc?0.f:yaw,0,0,false,motion,&stream,100,false,beta,!vmc && active);
        auto q=rig.offset(head);
        return glm::degrees(2.f*std::atan2(q.y,q.w));
    };
    float sum=0;
    for(int i=0;i<fps*2;i++) {
        float v=tick(std::sin(2.f*3.14159265f*7*i/fps));
        if(i>=fps) sum+=v*v;
    }
    for(int i=0;i<fps;i++) tick(0);
    float time=0;
    for(int i=1;i<=fps;i++) {
        float v=tick(20);
        if(v>=18 && !time) time=i*dt*1000;
        assert(v<=20.01f);
    }
    assert(time>0);
    float reversed=0;
    for(int i=0;i<fps;i++) reversed=tick(-20);
    assert(reversed< -19.9f);
    float first=tick(0,false);
    assert(first<0 && first>reversed);
    for(int i=0;i<fps;i++) assert(std::isfinite(tick(0,false)));
    assert(std::abs(tick(0,false))<.01f);
    return {std::sqrt(sum/fps),time};
}

int main(int argc,char** argv) {
    auto q=glm::angleAxis(1.f,glm::vec3(0,1,0));
    assert(glm::length(AdaptiveSmoothing::delta(q,-q))<.001f);
    auto a=glm::angleAxis(glm::radians(179.f),glm::vec3(0,1,0));
    assert(std::abs(AdaptiveSmoothing::delta(a,glm::conjugate(a)).y-2)<.01f);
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
        for(int fps:{30,60,120}) for(bool vmc:{false,true}) {
            auto fixed=measure(skeleton,fps,vmc,-1);
            auto adaptive=measure(skeleton,fps,vmc,.055f);
            std::cout<<(vmc?"VMC":"Camera")<<" fps "<<fps<<" rms "<<fixed.jitter<<" -> "
                <<adaptive.jitter<<" turn ms "<<fixed.turnMs<<" -> "<<adaptive.turnMs<<std::endl;
            assert(adaptive.jitter<fixed.jitter && adaptive.turnMs<fixed.turnMs);
        }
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
    assert(receiver.merge(f)==0 && !f);
    send(apply);
    assert(receiver.merge(f)==1); assert(f && f->happy==.75f && !f->hasBlink);
    FaceAnimator animator;
    bool blink=false;
    for(int i=0;i<140;i++) blink|=animator.update(.05f,false,false,false,0,&*f).blink>.4f;
    assert(blink);
    send(val("Blink_L",1.2f));
    send(val("aa",.5f));
    send(bundle(apply));
    receiver.merge(f);
    assert(f->arkit.values[ark::eyeBlinkLeft]==1 && !f->arkit.values[ark::eyeBlinkRight]
           && f->hasBlink && f->mouth==.5f);
    for(int i=0;i<ark::Count;i++)
        receiver.decode(val(std::string(ark::names[i]),float(i+1)/52),1);
    receiver.decode(apply,1);
    f.reset();
    receiver.merge(f);
    assert(f && f->arkit.present.all());
    for(int i=0;i<ark::Count;i++) assert(f->arkit.values[i]==float(i+1)/52);
    f->arkit.set(ark::eyeBlinkRight,.97f);
    f->arkit.present.reset(ark::tongueOut);
    assert(receiver.merge(f,true)==1);
    assert(receiver.merge(f,true)==0);
    assert(f->arkit.values[ark::eyeBlinkRight]==.97f && f->arkit.present[ark::tongueOut]);
    send(bone+string(16,0));
    send(str("#bundle")+string(8,0)+word(999));
    assert(receiver.bones.at("head").rotation.y<-.59f);
    receiver.poll(1.36);
    f.reset(); assert(receiver.merge(f)==0);
    assert(!f && receiver.bones.empty());
    closesocket(sender);
    receiver.stop();
    assert(duplicate.start());
    std::cout<<"VMC loopback OK\n";
}
