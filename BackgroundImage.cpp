#include "BackgroundImage.h"
#include <stb_image.h>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <cwchar>

bool BackgroundImage::supports(const std::filesystem::path& file) {
    auto ext=file.extension().wstring();
    return !_wcsicmp(ext.c_str(),L".png") || !_wcsicmp(ext.c_str(),L".jpg") ||
           !_wcsicmp(ext.c_str(),L".jpeg");
}

void BackgroundImage::open(const std::filesystem::path& file) {
    if(!supports(file)) throw std::runtime_error("Choose PNG, JPG or JPEG");
    BackgroundImage next;
    next.path=std::filesystem::absolute(file).lexically_normal();
    std::ifstream in(next.path,std::ios::binary|std::ios::ate);
    if(!in) throw std::runtime_error("Cannot open background image");
    auto bytes=in.tellg();
    if(bytes<=0 || bytes>128*1024*1024) throw std::runtime_error("Empty image or larger than 128 MiB");
    int n=static_cast<int>(bytes);
    std::vector<unsigned char> data(n);
    in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(data.data()),n) ||
       !stbi_info_from_memory(data.data(),n,&next.width,&next.height,nullptr))
        throw std::runtime_error("Invalid background image");
    GLint limit=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    if(next.width>limit || next.height>limit || 1LL*next.width*next.height>4096LL*8192)
        throw std::runtime_error("Background resolution too large");
    next.texture=std::make_unique<Texture2D>(data.data(),data.size());
    next.texture->bind();
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    GLint uploaded=0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&uploaded);
    glBindTexture(GL_TEXTURE_2D,0);
    if(uploaded!=next.width) throw std::runtime_error("Background upload failed");
    *this=std::move(next);
}
