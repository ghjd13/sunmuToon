#define SPOUT_IMPORT_DLL
#include <SpoutGL/SpoutReceiver.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "../SpoutOutput.h"
#include <iostream>
#include <vector>
#pragma comment(lib,"opengl32.lib")
#pragma comment(lib,"Spout.lib")
#pragma comment(lib,"glfw3dll.lib")

static int sendFrames(const char* name) {
    SpoutOutput out;
    GLuint texture=0;
    glGenTextures(1,&texture);
    for(int step=0;step<3;++step) {
        if(step==2) { out.stop(); Sleep(400); }
        int w=step==1?640:320, h=w/2;
        std::vector<unsigned char> pixels(w*h*4);
        for(int y=0;y<h;y++) for(int x=0;x<w;++x) {
            auto* p=pixels.data()+(y*w+x)*4;
            if(x<w/2) {
                if(y<h/2) { p[2]=255; p[3]=255; }
                else { p[0]=128; p[1]=step*32; p[3]=128; }
            }
        }
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glBindTexture(GL_TEXTURE_2D,0);
        for(int i=0;i<90;++i) {
            if(!out.send(texture,w,h,name)) { std::cerr<<"Send failed\n"; return 3; }
            if(!i) std::cout<<out.name()<<" "<<w<<" CPU="<<out.cpu()<<" GL="<<glGetError()<<std::endl;
            Sleep(16);
        }
    }
    out.stop();
    glDeleteTextures(1,&texture);
    return 0;
}
static int receiveFrames(const char* name) {
    SpoutReceiver in;
    in.SetReceiverName(name);
    std::vector<unsigned char> data(640*320*4);
    int step=0;
    for(int i=0;i<800 && step<3;i++) {
        Sleep(12);
        if(!in.ReceiveImage(data.data(),GL_RGBA,false)) continue;
        if(in.IsUpdated()) continue;
        unsigned w=in.GetSenderWidth(),h=in.GetSenderHeight();
        if(w!=(step==1?640:320) || h!=w/2) continue;
        auto* top=data.data()+4*(w*h/4+w/4);
        auto* bottom=top+4*w*h/2;
        auto* transparent=top+4*w/2;
        if(top[0]==128 && top[1]==step*32 && top[2]==0 && top[3]==128 &&
           bottom[2]==255 && bottom[3]==255 && transparent[3]==0) {
            std::cout<<"PASS step "<<step<<" "<<w<<" x "<<h<<std::endl;
            ++step;
        } else if(i%40==0) std::cerr<<"Top R,A "<<int(top[0])<<","<<int(top[3])<<" bottom B "<<int(bottom[2])<<std::endl;
    }
    in.ReleaseReceiver();
    return step==3?0:4;
}
int main(int argc,char** argv) {
    if(argc!=3 || !glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    auto w=glfwCreateWindow(640,320,"Spout test",nullptr,nullptr);
    if(!w) return 2;
    glfwMakeContextCurrent(w);
    int result=std::string(argv[1])=="send"?sendFrames(argv[2]):receiveFrames(argv[2]);
    glfwDestroyWindow(w);
    glfwTerminate();
    return result;
}
