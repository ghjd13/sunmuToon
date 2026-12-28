#pragma once
#include "Camera.h"
#include "Broadcast.h"
#include "OutputBuffers.h"
#include "GltfModel.h"
#include <cmath>
#include <iostream>

class Renderer {
    Shader shader;
    Shader backdrop{"shaders/background.vert","shaders/background.frag"};
    GLuint screen{};
public:
    ~Renderer() { glDeleteVertexArrays(1,&screen); }
    Renderer() : shader("shaders/basic.vert", "shaders/basic.frag") {
        GLint maxBlockBytes = 0;
        glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &maxBlockBytes);
        constexpr GLint paletteBytes = sizeof(Skeleton::Palette);
        if (maxBlockBytes < paletteBytes)
            throw std::runtime_error("Skinning requires " + std::to_string(paletteBytes) +
                " UBO bytes, GPU supports " + std::to_string(maxBlockBytes));


        const GLuint block = glGetUniformBlockIndex(shader.ID, "SkinMatrices");
        if (block == GL_INVALID_INDEX)
            throw std::runtime_error("SkinMatrices uniform block not found");
        GLint blockBytes = 0;
        glGetActiveUniformBlockiv(shader.ID, block, GL_UNIFORM_BLOCK_DATA_SIZE, &blockBytes);
        if (blockBytes != paletteBytes)
            throw std::runtime_error("SkinMatrices size mismatch: shader " +
                std::to_string(blockBytes) + ", CPU " + std::to_string(paletteBytes));
        glUniformBlockBinding(shader.ID, block, 0);
        glGenVertexArrays(1,&screen);
        std::cout << "Skinning: " << Skeleton::MaxJoints << " joints, UBO "
                  << blockBytes << " bytes, GPU limit " << maxBlockBytes << " bytes\n";
    }

    std::unique_ptr<OutputBuffers> output;
    void draw(GltfModel& model,const Camera& camera,int width,int height,Broadcast& bg) {
        const auto& settings=model.settings;
        auto size=bg.size(width,height);
        float aspect=float(size.x)/size.y;
        GLint maxSamples=0;
        glGetIntegerv(GL_MAX_SAMPLES,&maxSamples);
        int samples=settings.look.msaa && maxSamples>=2 ? std::min(4,maxSamples) : 0;
        if(!output || output->size!=size || output->samples!=samples) {
            auto next=std::make_unique<OutputBuffers>();
            next->init(size,samples);
            output=std::move(next);
        }
        auto& target=*output;
        glBindFramebuffer(GL_FRAMEBUFFER,samples?target.multisample:target.actor);
        glViewport(0,0,size.x,size.y);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_MULTISAMPLE);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        shader.use();
        shader.setMat4("view", camera.getViewMatrix());
        shader.setMat4("projection", camera.getProjectionMatrix(aspect));
        const float yaw = glm::radians(settings.yaw);
        const float pitch = glm::radians(settings.pitch);
        glm::vec3 light(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
                        std::cos(pitch) * std::cos(yaw));
        shader.setVec4("lightDirection", glm::vec4(glm::normalize(light), 0.f));
        model.draw(shader,glm::mat4(1.f));
        target.resolve();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glBindVertexArray(screen);
        backdrop.use();
        backdrop.setInt("foreground",0);
        backdrop.setInt("photo",1);
        backdrop.setVec4("base",glm::vec4(bg.color(),1.f));
        bool image=bg.mode==Broadcast::Image && bg.image.texture;
        if(image) {
            backdrop.setVec4("crop",bg.transform(aspect));
            backdrop.setFloat("brightness",bg.layout.brightness);
            glActiveTexture(GL_TEXTURE1);
            bg.image.texture->bind();
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D,target.actorTexture);
        backdrop.setInt("passMode",image?1:bg.mode==Broadcast::Transparent?2:0);
        glDrawArrays(GL_TRIANGLES,0,3);
        if(std::exchange(bg.capture,false)) {
            try { bg.captureStatus=target.savePng(); }
            catch(const std::exception& e) { bg.captureStatus=e.what(); }
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glClearColor(.06f,.06f,.07f,1);
        glClear(GL_COLOR_BUFFER_BIT);
        int w=std::min(width,int(std::round(height*aspect)));
        int h=std::min(height,int(std::round(width/aspect)));
        glViewport((width-w)/2,(height-h)/2,w,h);
        glBindTexture(GL_TEXTURE_2D,target.outputTexture);
        backdrop.setInt("passMode",3);
        glDrawArrays(GL_TRIANGLES,0,3);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D,0);
        if(image) {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D,0);
            glActiveTexture(GL_TEXTURE0);
        }
        glEnable(GL_DEPTH_TEST);
        glViewport(0,0,width,height);
    }
};
