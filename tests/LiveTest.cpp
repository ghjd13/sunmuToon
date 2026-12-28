#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>
#include "Broadcast.h"
#include "Input.h"

static void check(bool ok,const char* what) {
    if(!ok) throw std::runtime_error(what);
}
static int presented=0;
static GLFWwindow* second=nullptr;
static void inspect(GLFWwindow* w) {
    second=w;
    unsigned char p[4]{};
    int width,height;
    glfwGetFramebufferSize(w,&width,&height);
    glReadPixels(width/2,height/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
    check(p[0]<2 && p[1]>253 && p[2]<2 && !glGetError(),"output contamination");
    ++presented;
    glfwSwapBuffers(w);
}
// Inspect the output back buffer immediately before presentation.
#define glfwSwapBuffers inspect
#include "../Live.cpp"
#undef glfwSwapBuffers

static void exercise(GLFWwindow* w) {
    LiveControls live;
    LiveWindow output(w);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.DisplaySize={800,450};
    io.ConfigInputTrickleEventQueue=false;
    unsigned char* font;
    int fw,fh;
    io.Fonts->GetTexDataAsRGBA32(&font,&fw,&fh);
    Input input;
    GltfModel::Settings settings;
    MicrophoneInput mic;
    bool enabled=false;
    auto frame=[&] {
        ImGui::NewFrame();
        live.keys();
        input.update(w,settings,.016f,mic,enabled,live.locked);
        ImGui::EndFrame();
    };
    float yaw=settings.yaw;
    auto rim=settings.rim;
    io.AddKeyEvent(ImGuiKey_F2,true);
    io.AddKeyEvent(ImGuiKey_F,true);
    io.AddKeyEvent(ImGuiKey_L,true);
    io.AddKeyEvent(ImGuiKey_Escape,true);
    io.AddKeyEvent(ImGuiKey_H,true);
    io.AddKeyEvent(ImGuiKey_2,true);
    frame();
    check(live.locked && live.preset==-1 && settings.yaw==yaw && settings.rim==rim &&
          input.happy && !glfwWindowShouldClose(w),"locked input");
    io.AddKeyEvent(ImGuiKey_F2,false);
    io.AddKeyEvent(ImGuiKey_2,false);
    io.AddKeyEvent(ImGuiMod_Shift,true);
    io.AddKeyEvent(ImGuiKey_1,true);
    frame();
    check(live.reaction==LiveControls::Smile && live.preset==-1,"reaction shortcut");
    io.AddKeyEvent(ImGuiKey_F4,true);
    io.AddKeyEvent(ImGuiKey_F3,true);
    frame();
    check(live.reaction==LiveControls::Clear && live.calibrate,"release and recenter");
    ImGui::DestroyContext();
    live={};
    std::cout<<"PASS ImGui lock, input and reactions\n";
    Broadcast bg;
    bg.lockSize(true,1280,720);
    check(bg.size(400,800)==glm::ivec2(1280,720),"locked aspect");
    bg.lockSize(false,400,800);
    check(bg.size(400,800)==glm::ivec2(400,800),"unlock");
    live.locked=true;
    live.trigger(LiveControls::Upper);
    check(live.preset==-1,"preset while locked");
    live.trigger(LiveControls::Smile);
    FaceWeights face{};
    live.overrideFace(face);
    check(face.happy==1,"reaction");
    live.trigger(LiveControls::Smile);
    check(live.reaction==LiveControls::Clear,"toggle");
    live.trigger(LiveControls::Neutral);
    live.overrideFace(face);
    check(!face.happy && !face.blink && !face.mouth,"neutral");
    live.trigger(LiveControls::Clear);
    live.trigger(LiveControls::Recenter);
    check(live.calibrate,"recenter");
    live.locked=false;
    live.trigger(LiveControls::Upper);
    check(live.preset==1,"preset");
    HWND hwnd=glfwGetWin32Window(w);
    const UINT mods=MOD_CONTROL|MOD_ALT|MOD_SHIFT|MOD_NOREPEAT;
    check(RegisterHotKey(hwnd,0x5531,mods,'2')!=0,"test combination already in use");
    live.global=true;
    output.events(live);
    check(!live.global && live.conflict,"hotkey conflict");
    UnregisterHotKey(hwnd,0x5531);
    live.global=true;
    output.events(live);
    check(live.global && !live.conflict,"global register");
    SendMessageW(hwnd,WM_HOTKEY,0x5341,0);
    output.events(live);
    check(live.reaction==LiveControls::Smile,"global action");
    live.global=false;
    output.events(live);
    check(RegisterHotKey(hwnd,0x5531,mods,'1')!=0,"global release");
    UnregisterHotKey(hwnd,0x5531);
    std::cout<<"PASS lock reactions global hotkeys\n";
    live.output=true;
    for(auto size:{glm::ivec2(1280,720),glm::ivec2(720,1280),glm::ivec2(640,480)}) {
        OutputBuffers frame;
        frame.init(size,0);
        glBindFramebuffer(GL_FRAMEBUFFER,frame.finalFrame);
        glClearColor(0,1,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glClearColor(1,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        output.present(live,frame);
        check(glfwGetCurrentContext()==w && live.output,"restore context");
        if(presented==2) {
            glfwSetWindowShouldClose(second,1);
            output.events(live);
            check(!live.output,"output close");
            output.present(live,frame);
            live.output=true;
        }
    }
    check(presented==3 && !glfwWindowShouldClose(w),"output reopen");
    std::cout<<"PASS output pixels, resize, close, reopen\n";
}
int main() {
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE,0);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* w=glfwCreateWindow(800,450,"Test",nullptr,nullptr);
    if(!w) return 2;
    glfwMakeContextCurrent(w);
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 3;
    int code=0;
    try { exercise(w); }
    catch(const std::exception& e) {std::cerr<<"FAIL "<<e.what()<<"\n"; code=4;}
    glfwDestroyWindow(w);
    glfwTerminate();
    return code;
}
