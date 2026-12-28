#include "OutputBuffers.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

std::string OutputBuffers::savePng() const {
    std::vector<unsigned char> pixels(size_t(size.x)*size.y*4);
    GLint old=0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&old);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,finalFrame);
    glReadPixels(0,0,size.x,size.y,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER,old);
    if(glGetError()!=GL_NO_ERROR) throw std::runtime_error("Readback failed");
    // PNG stores straight alpha, rows ordered top to bottom.
    for(size_t i=0;i<pixels.size();i+=4) {
        int a=pixels[i+3];
        if(a && a<255) for(int c=0;c<3;++c)
            pixels[i+c]=static_cast<unsigned char>(std::min(255,(pixels[i+c]*255+a/2)/a));
    }
    int stride=size.x*4;
    for(int y=0;y<size.y/2;++y) {
        auto row=pixels.begin()+y*stride;
        std::swap_ranges(row,row+stride,pixels.begin()+(size.y-1-y)*stride);
    }
    std::filesystem::create_directories("captures");
    auto name="captures/sunmu-"+std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+".png";
    std::ofstream out(name,std::ios::binary);
    auto write=[](void* context,void* data,int n) {
        static_cast<std::ofstream*>(context)->write(static_cast<char*>(data),n);
    };
    if(!out || !stbi_write_png_to_func(write,&out,size.x,size.y,4,pixels.data(),stride))
        throw std::runtime_error("PNG write failed");
    out.close();
    if(!out) throw std::runtime_error("PNG save failed");
    return name;
}
