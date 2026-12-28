#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <stdexcept>
#include <utility>

// All color attachments use premultiplied RGBA in the renderer's display space.
struct OutputBuffers {
    GLuint actor{},finalFrame{},multisample{};
    GLuint actorTexture{},outputTexture{},depth{},color{};
    glm::ivec2 size{};
    int samples{};
    OutputBuffers()=default;
    OutputBuffers(const OutputBuffers&)=delete;
    OutputBuffers& operator=(const OutputBuffers&)=delete;
    ~OutputBuffers() {
        GLuint frames[]{actor,finalFrame,multisample}, textures[]{actorTexture,outputTexture}, rb[]{depth,color};
        glDeleteFramebuffers(3,frames);
        glDeleteTextures(2,textures);
        glDeleteRenderbuffers(2,rb);
    }
    void init(glm::ivec2 dimensions,int count) {
        size=dimensions;
        samples=count;
        auto check=[] {
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
                throw std::runtime_error("Incomplete broadcast framebuffer");
        };
        auto create=[](GLuint& id){
            glGenFramebuffers(1,&id);
            glBindFramebuffer(GL_FRAMEBUFFER,id);
        };
        auto texture=[&](GLuint& id) {
            glGenTextures(1,&id);
            glBindTexture(GL_TEXTURE_2D,id);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size.x,size.y,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,id,0);
            glBindTexture(GL_TEXTURE_2D,0);
            check();
        };
        auto attach=[&](GLuint& id,GLenum format,GLenum slot){
            glGenRenderbuffers(1,&id);
            glBindRenderbuffer(GL_RENDERBUFFER,id);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER,count,format,size.x,size.y);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,slot,GL_RENDERBUFFER,id);
        };
        create(finalFrame);
        texture(outputTexture);
        create(actor);
        texture(actorTexture);
        if(count) {
            create(multisample);
            attach(color,GL_RGBA8,GL_COLOR_ATTACHMENT0);
        }
        attach(depth,GL_DEPTH_COMPONENT24,GL_DEPTH_ATTACHMENT);
        check();
        glBindRenderbuffer(GL_RENDERBUFFER,0);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
    }
    void resolve() const {
        if(samples) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER,multisample);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,actor);
            glBlitFramebuffer(0,0,size.x,size.y,0,0,size.x,size.y,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,finalFrame);
    }
    std::string savePng() const;
};
