#define NOMINMAX
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Renderer.h"
#include <set>

static void fixture() {
    using J=nlohmann::json;
    J j=J::parse(R"({
      "asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
      "nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1}}]}]
    })");
    auto& mesh=j["meshes"][0];
    std::ofstream bin("x64/ark.bin",std::ios::binary);
    int offset=0;
    auto write=[&](std::array<float,9> values) {
        int index=offset/36;
        bin.write((char*)values.data(),36);
        j["bufferViews"].push_back({{"buffer",0},{"byteOffset",offset},{"byteLength",36}});
        j["accessors"].push_back({{"bufferView",index},{"componentType",5126},{"count",3},{"type","VEC3"}});
        offset+=36;
    };
    write({-.5f,-.5f,0,.5f,-.5f,0,0,.5f,0});
    write({0,0,1,0,0,1,0,0,1});
    for(int i=0;i<ark::Count;i++) {
        mesh["extras"]["targetNames"].push_back(ark::names[i]);
        mesh["primitives"][0]["targets"].push_back({{"POSITION",i+2}});
        write({0,0,0,0,0,0,.006f*(i+1),0,0});
    }
    j["buffers"].push_back({{"uri","ark.bin"},{"byteLength",offset}});
    std::ofstream("x64/ark.gltf")<<j.dump();
}

static void exercise(Renderer& renderer,const char* path,bool generated) {
    GltfModel model(path);
    Camera camera;
    auto& skeleton=model.getSkeleton();
    int node=skeleton.humanoidNodeIndex("head");
    glm::vec3 head{};
    if(node>=0) head=glm::vec3(skeleton.worldTransform(node)[3]);
    camera.fit(model.boundsMin,model.boundsMax,node>=0?&head:nullptr,1,skeleton.isVrm0());
    if(node>=0) camera.preset(2,1);
    Broadcast bg;
    bg.mode=Broadcast::Transparent;
    auto draw=[&](const FaceWeights& f) {
        model.updateFace(f);
        renderer.draw(model,camera,512,512,bg);
        std::vector<unsigned char> pixels(512*512*4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,renderer.output->finalFrame);
        glReadPixels(0,0,512,512,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
        if(glGetError()) throw std::runtime_error("GL error");
        return pixels;
    };
    auto rest=draw({});
    std::vector<unsigned char> left;
    std::set<size_t> seen;
    int count=0;
    for(int i=0;i<ark::Count;i++) {
        if(!model.mappedShapes[i] && !model.fallback(i)) continue;
        FaceWeights f;
        f.arkit.set(i,1);
        auto p=draw(f);
        if(p==rest) std::cout<<"NO CHANGE "<<ark::names[i]<<std::endl;
        else count++;
        seen.insert(std::hash<std::string_view>{}({(const char*)p.data(),p.size()}));
        if(i==ark::eyeBlinkLeft) left=p;
        if(i==ark::eyeBlinkRight && (left.empty() || left==rest || left==p || p==rest))
            throw std::runtime_error("Eyes not independent");
    }
    if(draw({})!=rest) throw std::runtime_error("Reset failed");
    FaceWeights mixed;
    mixed.arkit.set(ark::eyeBlinkLeft,.75f);
    mixed.arkit.set(ark::jawOpen,.5f);
    auto together=draw(mixed);
    mixed.arkit.clear(ark::eyeBlinkLeft);
    if(together==rest || together==draw(mixed)) throw std::runtime_error("Mixed shapes failed");
    if(draw(FaceWeights{1,0,0})==rest) throw std::runtime_error("Legacy blink failed");
    std::cout<<"RESULT "<<path<<" direct="<<model.directShapes.count()<<" moving="<<count
             <<" distinct="<<seen.size()<<std::endl;
    if(generated && (model.directShapes.count()!=52 || count!=52 || seen.size()!=52))
        throw std::runtime_error("52-way routing failed");
}
int main(int argc,char** argv) {
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    auto w=glfwCreateWindow(512,512,"ARKit test",nullptr,nullptr);
    if(!w) return 2;
    glfwMakeContextCurrent(w);
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 3;
    int code=0;
    try {
        Renderer renderer;
        fixture();
        exercise(renderer,"x64/ark.gltf",true);
        for(int i=1;i<argc;i++) exercise(renderer,argv[i],false);
    } catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<std::endl; code=4;}
    glfwDestroyWindow(w);
    glfwTerminate();
    return code;
}
