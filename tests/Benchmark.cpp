#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "GltfModel.h"
#include "Camera.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <fstream>
#include <numeric>
#include <stdexcept>

static double workingSet() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
        throw std::runtime_error("Working set query failed");
    return counters.WorkingSetSize / 1048576.0;
}

static void measure(const char* path, Shader& shader, int index) {
    GltfModel model(path);
    Camera camera;
    Animator animator;
    auto& rig = model.getSkeleton();
    const int node = rig.humanoidNodeIndex("head");
    glm::vec3 head{};
    if (node >= 0) head = glm::vec3(rig.worldTransform(node)[3]);
    constexpr float aspect=1280.f/720;
    camera.fit(model.boundsMin,model.boundsMax,node>=0 ? &head : nullptr,aspect,rig.isVrm0());
    camera.preset(1,aspect);
    shader.use();
    shader.setMat4("projection",camera.getProjectionMatrix(aspect));
    shader.setVec4("lightDirection",glm::vec4(-.3f,.76f,.58f,0));
    std::vector<double> times;
    double faceMs=0, startMB=0;
    constexpr int frames=180;
    for(int i=-30;i<frames;++i) {
        double start=glfwGetTime();
        const float t=float(i)/60;
        animator.update(rig,1.f/60,24*std::sin(t*3),8*std::sin(t),0,false,model.settings.motion);
        double beginFace=glfwGetTime();
        model.updateFace(std::max(0.f,std::sin(t*7)),.5f+.5f*std::sin(t*14),.35f);
        if(i>=0) faceMs+=(glfwGetTime()-beginFace)*1000;
        camera.orbit(.5f*std::cos(t*2),0);
        shader.setMat4("view",camera.getViewMatrix());
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        model.draw(shader,glm::mat4(1));
        glFinish();
        double elapsed=1000*(glfwGetTime()-start);
        if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL error");
        if(i==-1) startMB=workingSet();
        if(i>=0) times.push_back(elapsed);
        if(i==0 || i==90 || i==179) {
            std::vector<unsigned char> rgba(1280*720*4);
            glReadPixels(0,0,1280,720,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
            std::ofstream("x64/bench-"+std::to_string(index)+"-"+std::to_string(i)+".rgba",
                          std::ios::binary).write((char*)rgba.data(),rgba.size());
        }
        glfwPollEvents();
    }
    std::sort(times.begin(),times.end());
    const double avg=std::accumulate(times.begin(),times.end(),0.)/frames;
    std::cout<<"RESULT "<<path<<" ms="<<avg<<" fps="<<1000/avg
             <<" slowest1pctFPS="<<2000/(times[178]+times[179])<<" faceMs="<<faceMs/frames
             <<" workingSetMB="<<startMB<<"->"<<workingSet()<<std::endl;
}

int main(int argc,char** argv) {
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES,4);
    auto* w=glfwCreateWindow(1280,720,"Benchmark",nullptr,nullptr);
    if (!w) return 2;
    glfwMakeContextCurrent(w);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 3;
    glfwSwapInterval(0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    glViewport(0,0,1280,720);
    glClearColor(.12f,.15f,.22f,1);
    int result=0;
    try {
        GLint samples=0; glGetIntegerv(GL_SAMPLES,&samples);
        std::cout<<"GPU "<<glGetString(GL_RENDERER)<<" MSAA "<<samples<<std::endl;
        Shader shader("shaders/basic.vert","shaders/basic.frag");
        glUniformBlockBinding(shader.ID,glGetUniformBlockIndex(shader.ID,"SkinMatrices"),0);
        if(argc==1) measure("models/test.vrm",shader,0);
        for(int i=1;i<argc;i++) measure(argv[i],shader,i-1);
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';result=4;}
    glfwDestroyWindow(w);
    glfwTerminate();
    return result;
}

