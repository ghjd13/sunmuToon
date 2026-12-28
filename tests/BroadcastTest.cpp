#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Broadcast.h"
#include "Renderer.h"
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#include <stb_image.h>

static void writeBytes(void* stream,void* bytes,int n) {
    static_cast<std::ofstream*>(stream)->write(static_cast<char*>(bytes),n);
}

static void check(const char* path,Renderer& renderer) {
    GltfModel model(path);
    Camera camera;
    camera.fit(model.boundsMin,model.boundsMax,nullptr,1280.f/720,model.getSkeleton().isVrm0());
    Broadcast background;
    background.custom[0]=17.f/255;
    background.custom[1]=55.f/255;
    background.custom[2]=201.f/255;
    const int expected[][3]={{31,38,56},{0,255,0},{0,0,255},{255,0,255},{17,55,201}};
    std::vector<unsigned char> pixels(1280*720*4);
    for(int i=0;i<5;++i) {
        background.mode=i;
        background.save("x64/BroadcastTest/settings.json");
        Broadcast restored;
        restored.load("x64/BroadcastTest/settings.json");
        if(restored.mode!=i || restored.custom[0]!=background.custom[0])
            throw std::runtime_error("Settings did not round trip");
        renderer.draw(model,camera,1280,720,restored);
        glReadPixels(0,0,1280,720,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL error");
        int count=0;
        for(size_t k=0;k<pixels.size();k+=4)
            count+=pixels[k]==expected[i][0] && pixels[k+1]==expected[i][1] &&
                   pixels[k+2]==expected[i][2] && pixels[k+3]==255;
        if(count<1280*720/2 || count>=1280*720-1000)
            throw std::runtime_error("Unexpected background or empty model for mode "+std::to_string(i));
        std::cout<<"Mode "<<i<<" exact background pixels "<<count<<"\n";
    }
    // The top and bottom stripes must disappear in a centered 16:9 crop.
    std::vector<unsigned char> pattern(128*128*4);
    for(int y=0;y<128;++y) for(int x=0;x<128;++x) {
        auto p=&pattern[(128*y+x)*4];
        p[0]=y<64?255:0;
        p[1]=y<20 || y>=108?255:0;
        p[2]=y>=64?255:0;
        p[3]=x>96?0:255;
    }
    for(auto ext:{".PNG",".jpg",".jpeg"}) {
        auto name=std::filesystem::path(u8"x64/BroadcastTest/배경 테스트");
        name+=ext;
        bool png=name.extension()==".PNG";
        std::ofstream file(name,std::ios::binary);
        if(png) stbi_write_png_to_func(writeBytes,&file,128,128,4,pattern.data(),512);
        else stbi_write_jpg_to_func(writeBytes,&file,128,128,4,pattern.data(),98);
        file.close();
        background.openImage(name);
        background.save("x64/BroadcastTest/settings.json");
        Broadcast restored;
        restored.load("x64/BroadcastTest/settings.json");
        if(restored.mode!=Broadcast::Image || restored.image.path!=background.image.path)
            throw std::runtime_error("Image path did not round trip");
        restored.openImage(restored.image.path);
        try { restored.openImage("x64/BroadcastTest/missing.png"); }
        catch(const std::runtime_error&) {}
        if(restored.image.path!=background.image.path) throw std::runtime_error("Lost last image");
        renderer.draw(model,camera,1280,720,restored);
        auto verify=[](int x,int y,int r,int g,int b) {
            unsigned char p[4]{};
            glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
            if(glGetError()!=GL_NO_ERROR || abs(p[0]-r)>3 || abs(p[1]-g)>3 || abs(p[2]-b)>3)
                throw std::runtime_error("Background pixel mismatch");
        };
        verify(20,700,255,0,0);
        verify(20,20,0,0,255);
        if(png) verify(1260,700,31,38,56);
        if(png) {
            restored.layout.fit=1;
            renderer.draw(model,camera,1280,720,restored);
            verify(20,700,31,38,56);
            restored.layout.fit=2;
            restored.layout.brightness=.5f;
            renderer.draw(model,camera,1280,720,restored);
            verify(20,700,128,128,0);
            restored.layout.zoom=2;
            renderer.draw(model,camera,1280,720,restored);
            verify(20,700,128,0,0);
            restored.layout.x=.8f;
            restored.layout.y=.1f;
            renderer.draw(model,camera,1280,720,restored);
            verify(20,700,31,38,56);
            restored.save("x64/BroadcastTest/layout.json");
            Broadcast saved;
            saved.load("x64/BroadcastTest/layout.json");
            if(saved.layout.x!=.8f || saved.layout.y!=.1f || saved.layout.fit!=2 ||
               saved.layout.zoom!=2 || saved.layout.brightness!=.5f)
                throw std::runtime_error("Layout mismatch");
        }
        std::cout<<"Image OK "<<ext<<"\n";
    }
    background.mode=Broadcast::Transparent;
    model.settings.look.msaa=true;
    background.resolution=1;
    background.capture=true;
    renderer.draw(model,camera,960,540,background);
    int w=0,h=0,n=0;
    auto png=stbi_load(background.captureStatus.c_str(),&w,&h,&n,4);
    if(!png || w!=1280 || h!=720 || n!=4) throw std::runtime_error("Capture failed");
    auto read=[&] {
        glBindFramebuffer(GL_READ_FRAMEBUFFER,renderer.output->finalFrame);
        glReadPixels(0,0,1280,720,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    };
    read();
    auto transparent=pixels;
    int edges=0,solid=0,empty=0;
    for(int y=0;y<h;y++) for(int x=0;x<w;x++) {
        int i=4*(y*w+x),j=4*((h-y-1)*w+x);
        int a=pixels[i+3];
        if(a==0) ++empty; else if(a==255) ++solid; else ++edges;
        if(a!=png[j+3]) throw std::runtime_error("Alpha mismatch");
        for(int c=0;c<3;c++)
            if(abs(png[j+c]*a/255-pixels[i+c])>2) throw std::runtime_error("PNG color mismatch");
    }
    stbi_image_free(png);
    if(!edges || !solid || !empty) throw std::runtime_error("No alpha coverage");
    std::cout<<"Alpha OK "<<edges<<" partial pixels, MSAA "<<renderer.output->samples<<"\n";
    background.mode=Broadcast::Custom;
    for(int v:{0,1}) {
        for(auto& c:background.custom) c=float(v);
        renderer.draw(model,camera,800,600,background);
        read();
        for(size_t i=0;i<pixels.size();i+=4)
            for(int c=0;c<3;++c)
                if(abs(pixels[i+c]-transparent[i+c]-v*(255-transparent[i+3]))>2)
                    throw std::runtime_error("Composite mismatch");
    }
    model.settings.look.msaa=false;
    for(int preset:{1,2,3,4,0}) {
        background.resolution=preset;
        renderer.draw(model,camera,640,480,background);
        if(renderer.output->samples || renderer.output->size!=background.size(640,480) || glGetError())
            throw std::runtime_error("Output mismatch");
    }
    std::cout<<"PASS "<<path<<"\n";
}
int main(int argc,char** argv) {
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
    glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
    auto w=glfwCreateWindow(1280,720,"Broadcast test",nullptr,nullptr);
    if(!w) return 2;
    glfwMakeContextCurrent(w);
    if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) return 3;
    glEnable(GL_DEPTH_TEST);
    int result=0;
    try {
        Renderer renderer;
        if(argc==1) check("models/test.vrm",renderer);
        for(int i=1;i<argc;i++) check(argv[i],renderer);
    } catch(const std::exception& e) { std::cerr<<e.what()<<"\n"; result=4; }
    glfwDestroyWindow(w);
    glfwTerminate();
    return result;
}
