#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Renderer.h"
#include "SpoutOutput.h"
#include "ShaderEditor.h"
#include "Tracking.h"
#include <psapi.h>
#include <numeric>
#include <thread>
#pragma comment(lib,"psapi.lib")

// Local OBS test source. The bright editor-only bar must never reach Spout.
static void run(GLFWwindow* w,bool soak,bool sync) {
    GltfModel model("models/test.vrm");
    auto& rig=model.getSkeleton();
    auto head=glm::vec3(rig.worldTransform(rig.humanoidNodeIndex("head"))[3]);
    Camera camera;
    camera.fit(model.boundsMin,model.boundsMax,&head,16.f/9,rig.isVrm0());
    camera.preset(1,16.f/9);
    Broadcast bg;
    bg.mode=Broadcast::Transparent;
    Renderer renderer;
    Animator animator;
    SpoutOutput sender;
    sender.highPerformance=true;
    std::cout<<"OpenGL "<<glGetString(GL_RENDERER)<<std::endl;
    const std::filesystem::path dir="x64/Obs77";
    const auto ready=dir/(sync?"sync-ready":"ready");
    const double duration=sync?12.:1800.;
    if(soak) {
        std::filesystem::create_directories(dir);
        if(std::filesystem::exists(ready)) throw std::runtime_error("Remove stale recording signal before starting");
        auto before=camera.state();
        sunmu::save("x64/Obs77/preset.json",model.settings,&camera);
        camera.preset(0,16.f/9);
        sunmu::load("x64/Obs77/preset.json",model.settings,&camera);
        if(before!=camera.state()) throw std::runtime_error("Preset camera mismatch");
        std::cout<<"MSAA "<<model.settings.look.msaa<<" styled "<<model.settings.styled<<std::endl;
    }
    Tracking tracking;
    FaceAnimator face;
    std::vector<double> intervals;
    intervals.reserve(120000);
    int minute=0;
    double start=glfwGetTime(),prev=start,elapsed=0;
    bool measuring=false;
    int last=-1;
    while(!glfwWindowShouldClose(w)) {
        glfwPollEvents();
        double t=glfwGetTime()-start;
        if(!soak && t>22) break;
        if(soak && !measuring) {
            if(t>120) throw std::runtime_error("No recording signal");
            if(std::filesystem::exists(ready)) {
                measuring=true; start=prev=glfwGetTime(); t=0;
            }
        }
        if(measuring && t>=duration) break;
        int phase=soak?0:t<8?0:t<13?1:t<15?2:3;
        if(phase==2) { sender.stop(); Sleep(30); continue; }
        bg.resolution=phase==1?2:1;
        float dt=soak?float(std::min(.1,start+t-prev)):.033f;
        prev=start+t;
        animator.update(rig,dt,float(16*sin(t*2)),0,0,false,model.settings.motion);
        if(soak) {
            bool connected=t<900 || t>902;
            // Sync mode uses the same five 150 ms bursts as the isolated OBS audio source.
            float level=.04f+.04f*std::sin(float(t*12));
            if(sync) level=measuring && t>=1 && t<10 && std::fmod(t-1,2.)<.15?.1f:0.f;
            tracking.updateMic(level,connected,dt);
            model.updateFace(face.update(dt,false,false,false,tracking.weight,nullptr));
        } else model.updateFace(0,0,phase==3?1.f:0.f);
        renderer.draw(model,camera,1280,720,bg);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0,0,1280,60);
        glClearColor(1,0,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        auto& f=*renderer.output;
        if(sync && tracking.weight>.5f) {
            glBindFramebuffer(GL_FRAMEBUFFER,f.finalFrame);
            glEnable(GL_SCISSOR_TEST);
            glScissor(0,0,64,720);
            glClearColor(0,1,0,1);
            glClear(GL_COLOR_BUFFER_BIT);
            glDisable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_FRAMEBUFFER,0);
        }
        if(!sender.send(f.outputTexture,f.size.x,f.size.y,"sunmuToon-OBS-Test"))
            throw std::runtime_error("Spout failed");
        if(last!=phase) std::cout<<"Phase "<<phase<<" "<<sender.name()<<" width "<<f.size.x
            <<" DX "<<sender.adapter()<<" CPU "<<sender.cpu()<<std::endl;
        last=phase;
        glfwSwapBuffers(w);
        if(!soak) Sleep(22);
        else {
            if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("GL error");
            if(!measuring) {Sleep(12); continue;}
            double wait=start+(intervals.size()+1)/60.-glfwGetTime();
            if(wait>0) std::this_thread::sleep_for(std::chrono::duration<double>(wait));
            double end=glfwGetTime();
            intervals.push_back(end-(start+elapsed));
            elapsed=end-start;
            if(end-start>=minute*60.) {
                PROCESS_MEMORY_COUNTERS_EX mem{};
                GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&mem,sizeof mem);
                std::cout<<"MIN "<<minute++<<" frames "<<intervals.size()<<" WS "<<mem.WorkingSetSize/1048576.
                    <<" private "<<mem.PrivateUsage/1048576.<<std::endl;
            }
        }
    }
    if(soak && !intervals.empty()) {
        std::sort(intervals.rbegin(),intervals.rend());
        size_t count=(intervals.size()+99)/100;
        std::cout<<"RESULT fps "<<intervals.size()/std::accumulate(intervals.begin(),intervals.end(),0.)
                 <<" low1 "<<count/std::accumulate(intervals.begin(),intervals.begin()+count,0.)
                 <<" maxMs "<<intervals[0]*1000<<std::endl;
    }
}
int main(int argc,char** argv) {
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    auto w=glfwCreateWindow(1280,720,"OBS probe",nullptr,nullptr);
    if(!w) return 2;
    glfwMakeContextCurrent(w);
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 3;
    glfwSwapInterval(0);
    int code=0;
    const std::string mode=argc==2?argv[1]:"";
    try { run(w,mode=="--soak" || mode=="--sync",mode=="--sync"); } catch(const std::exception& e) {std::cerr<<e.what();code=4;}
    glfwDestroyWindow(w);
    glfwTerminate();
    return code;
}
