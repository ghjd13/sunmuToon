#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include "Live.h"
#include "OutputBuffers.h"
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#pragma comment(lib,"Comctl32.lib")

void LiveControls::keys() {
    auto edge=[](ImGuiKey k){return ImGui::IsKeyPressed(k,false);};
    if(edge(ImGuiKey_F2)) locked=!locked;
    if(edge(ImGuiKey_F3)) trigger(Recenter);
    if(edge(ImGuiKey_F4)) trigger(Clear);
    auto& io=ImGui::GetIO();
    if(io.WantTextInput || io.KeyCtrl || io.KeyAlt || io.KeySuper) return;
    if(io.KeyShift) {
        for(int i=0;i<4;i++) if(edge(ImGuiKey(ImGuiKey_1+i))) trigger(Action(Smile+i));
    } else if(!io.WantCaptureKeyboard) {
        for(int i=0;i<3;i++) if(edge(ImGuiKey(ImGuiKey_1+i))) trigger(Action(Full+i));
    }
}
void LiveControls::panel() {
    ImGui::Checkbox("Lock  F2",&locked);
    ImGui::SameLine();
    ImGui::Checkbox("Output window",&output);
    if(outputError) ImGui::TextDisabled("Output window unavailable");
    ImGui::BeginDisabled(locked);
    if(ImGui::Checkbox("Spout2",&spout)) spoutStatus.clear();
    ImGui::EndDisabled();
    if(!spoutStatus.empty()) {
        ImGui::SameLine();
        ImGui::TextUnformatted(spoutStatus.c_str());
    }
    if(spout) ImGui::TextDisabled("OBS: Premultiplied Alpha");
    if(spout && !spoutAdapter.empty()) ImGui::TextDisabled("%s",spoutAdapter.c_str());
    ImGui::BeginDisabled(locked || spout);
    ImGui::Checkbox("Dual GPU bridge",&spoutBridge);
    ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Stop Spout2 first. Copy via CPU to the high-performance GPU used by OBS.");
    const char* names[]={"Auto","Smile","Blink","Mouth","Neutral"};
    ImGui::Text("Face: %s",names[reaction]);
    ImGui::SameLine();
    if(ImGui::SmallButton("Clear F4")) trigger(Clear);
    ImGui::SameLine();
    if(ImGui::SmallButton("Center F3")) trigger(Recenter);
    if(ImGui::CollapsingHeader("Reactions / hotkeys")) {
        for(int i=1;i<=4;i++) {
            if(i==2 || i==4) ImGui::SameLine();
            if(ImGui::Button(names[i])) trigger(Action(i));
        }
        ImGui::TextDisabled("Shift + 1 / 2 / 3 / 4   Toggle");
        ImGui::Checkbox("Global hotkeys",&global);
        ImGui::TextDisabled("Ctrl+Alt+Shift with:");
        ImGui::TextDisabled("1-4 Face   0 Clear   R Center");
        ImGui::TextDisabled("7-9 Camera (unlocked)");
    }
    if(conflict) ImGui::TextWrapped("Hotkey unavailable. Global keys off.");
}

struct LiveWindow::Impl {
    GLFWwindow* editor;
    GLFWwindow* window{};
    HWND hwnd;
    GLuint reader{};
    int registered{};
    unsigned actions{};
    bool installed{};
    static constexpr int first=0x5340;
    static LRESULT CALLBACK handle(HWND h,UINT msg,WPARAM key,LPARAM l,UINT_PTR,DWORD_PTR ptr) {
        auto* self=reinterpret_cast<Impl*>(ptr);
        if(msg==WM_HOTKEY && key>=first && key<first+self->registered) {
            self->actions|=1u<<(key-first);
            return 0;
        }
        return DefSubclassProc(h,msg,key,l);
    }
    void releaseKeys() {
        while(registered) UnregisterHotKey(hwnd,first+--registered);
        actions=0;
    }
    void close() {
        if(!window) return;
        glfwMakeContextCurrent(window);
        glDeleteFramebuffers(1,&reader);
        glfwMakeContextCurrent(editor);
        glfwDestroyWindow(window);
        window=nullptr;
    }
};
LiveWindow::LiveWindow(GLFWwindow* editor):impl(new Impl{}) {
    impl->editor=editor;
    impl->hwnd=glfwGetWin32Window(editor);
    impl->installed=SetWindowSubclass(impl->hwnd,Impl::handle,1,reinterpret_cast<DWORD_PTR>(impl))!=0;
}
LiveWindow::~LiveWindow() {
    impl->releaseKeys();
    if(impl->installed) RemoveWindowSubclass(impl->hwnd,Impl::handle,1);
    impl->close();
    delete impl;
}
void LiveWindow::events(LiveControls& live) {
    auto& p=*impl;
    if(p.window && glfwWindowShouldClose(p.window)) {
        live.output=false;
        p.close();
    }
    if(!live.global) { p.releaseKeys(); return; }
    constexpr UINT keys[]={'0','1','2','3','4','R','7','8','9'};
    live.conflict=false;
    while(p.registered<LiveControls::Count) {
        if(!p.installed || !RegisterHotKey(p.hwnd,Impl::first+p.registered,
            MOD_CONTROL|MOD_SHIFT|MOD_ALT|MOD_NOREPEAT,keys[p.registered])) {
            p.releaseKeys();
            live.global=false;
            live.conflict=true;
            return;
        }
        ++p.registered;
    }
    for(int i=0;i<p.registered;i++) if(p.actions&(1u<<i)) live.trigger(LiveControls::Action(i));
    p.actions=0;
}

// FBOs are context-local. Only the resolved RGBA texture crosses contexts.
void LiveWindow::present(LiveControls& live,const OutputBuffers& frame) {
    auto& p=*impl;
    if(!live.output) { p.close(); return; }
    if(!p.window) {
        glfwWindowHint(GLFW_FOCUSED,GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE,glfwGetWindowAttrib(p.editor,GLFW_VISIBLE));
        glfwWindowHint(GLFW_SAMPLES,0);
        int availableW=1280,availableH=720;
        if(auto* monitor=glfwGetPrimaryMonitor())
            glfwGetMonitorWorkarea(monitor,nullptr,nullptr,&availableW,&availableH);
        float fit=std::min({1.f,.9f*availableW/frame.size.x,.9f*availableH/frame.size.y});
        p.window=glfwCreateWindow(std::max(1,int(frame.size.x*fit)),std::max(1,int(frame.size.y*fit)),
                                  "sunmuToon - Output",nullptr,p.editor);
        live.outputError=!p.window;
        if(!p.window) { live.output=false; return; }
        glfwMakeContextCurrent(p.window);
        glfwSwapInterval(0);
        glGenFramebuffers(1,&p.reader);
        glfwMakeContextCurrent(p.editor);
    }
    int w,h;
    glfwGetFramebufferSize(p.window,&w,&h);
    if(!w || !h) return;
    auto transfer=[](GLFWwindow* context) {
        auto fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        glFlush();
        glfwMakeContextCurrent(context);
        glWaitSync(fence,0,GL_TIMEOUT_IGNORED);
        glDeleteSync(fence);
    };
    transfer(p.window);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,p.reader);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,frame.outputTexture,0);
    if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) {
        live.output=false;
        live.outputError=true;
        p.close();
        return;
    }
    float scale=std::min(float(w)/frame.size.x,float(h)/frame.size.y);
    int dx=(w-int(std::round(frame.size.x*scale)))/2;
    int dy=(h-int(std::round(frame.size.y*scale)))/2;
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBlitFramebuffer(0,0,frame.size.x,frame.size.y,dx,dy,w-dx,h-dy,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,0,0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    glfwSwapBuffers(p.window);
    transfer(p.editor);
}
