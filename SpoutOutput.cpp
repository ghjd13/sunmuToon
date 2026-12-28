#include "SpoutOutput.h"
#define SPOUT_IMPORT_DLL
#include <SpoutGL/SpoutSender.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"Spout.lib")

SpoutOutput::SpoutOutput()=default;
SpoutOutput::~SpoutOutput() { stop(); }

void SpoutOutput::stop() {
    if(sender) sender->ReleaseSender();
    sender.reset();
}

bool SpoutOutput::send(unsigned texture,int width,int height,const char* requested) {
    if(!texture || width<=0 || height<=0) return false;
    // Rebuild CPU staging buffers when the output resolution changes.
    if(sender && highPerformance && (sender->GetWidth()!=unsigned(width) ||
       sender->GetHeight()!=unsigned(height))) stop();
    if(!sender) {
        sender=std::make_unique<SpoutSender>();
        if(highPerformance) {
            Microsoft::WRL::ComPtr<IDXGIFactory6> factory;
            IDXGIAdapter* gpu=nullptr;
            if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
               FAILED(factory->EnumAdapterByGpuPreference(0,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,IID_PPV_ARGS(&gpu)))) {
                stop(); return false;
            }
            // Spout's legacy adapter enumeration skips GPUs without a display.
            // The SDK releases the reference supplied by DXGI at destruction.
            sender->spout.spoutdx.SetAdapterPointer(gpu);
            if(!sender->spout.OpenDirectX()) { stop(); return false; }
            sender->SetCPUshare(true);
        }
        sender->SetSenderName(requested);
    }
    // Flip once for DirectX consumers. Preserve premultiplied RGBA.
    if(sender->SendTexture(texture,GL_TEXTURE_2D,width,height,true,0)) return true;
    stop();
    return false;
}

std::string SpoutOutput::name() const { return sender ? sender->GetName() : ""; }
bool SpoutOutput::cpu() const { return sender && sender->GetCPU(); }
std::string SpoutOutput::adapter() const {
    if(!sender) return {};
    auto device=sender->spout.spoutdx.GetDX11Device();
    Microsoft::WRL::ComPtr<IDXGIDevice> dx;
    Microsoft::WRL::ComPtr<IDXGIAdapter> gpu;
    DXGI_ADAPTER_DESC desc{};
    if(!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&dx))) ||
       FAILED(dx->GetAdapter(&gpu)) || FAILED(gpu->GetDesc(&desc))) return {};
    char name[512]{};
    WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,name,sizeof(name),nullptr,nullptr);
    return name;
}
