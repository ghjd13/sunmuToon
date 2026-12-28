#include "../Tracking.h"
#include <cassert>
#include <filesystem>
int main() {
    for(int fps : {30,60,120}) {
        Tracking m;
        for(int i=0;i<fps/10;++i) m.updateMic(.1f,true,1.f/fps);
        assert(std::abs(m.weight-(1-std::exp(-4.f)))<.0001f);
        float peak=m.weight;
        for(int i=0;i<fps/10;++i) m.updateMic(0,true,1.f/fps);
        assert(!m.open && std::abs(m.weight-peak*std::exp(-100.f/110))<.0001f);
    }
    Tracking t;
    t.updateMic(.007f,true,1.f);
    assert(!t.open && !t.weight);
    t.updateMic(.065f,true,1.f);
    assert(t.open && t.weight>.999f);
    t.updateMic(.007f,true,.01f);
    assert(t.open && t.weight>0);
    t.updateMic(.004f,true,.01f);
    assert(!t.open && t.weight>0);
    t.updateMic(.007f,true,.01f);
    assert(!t.open);
    t.updateMic(.02f,true,1.f);
    float low=t.weight;
    t.gain=2;
    t.updateMic(.02f,true,1.f);
    assert(t.weight>low);
    std::optional<FaceWeights> f=FaceWeights{};
    f->mouth=.85f;
    assert(t.mix(f)==t.weight && f->mouth==.85f);
    t.mouthMode=2;
    assert(t.mix(f)==0);
    f->hasMouth=false;
    assert(t.mix(f)==t.weight);
    f->hasMouth=true;
    t.mouthMode=1;
    assert(t.mix(f)==t.weight && !f->mouth);
    t.updateMic(.8f,false,.01f);
    f->mouth=.5f;
    assert(!t.mix(f) && f->mouth==.5f);
    auto dir=std::filesystem::absolute("x64/tracking-test");
    std::filesystem::create_directories(dir);
    std::filesystem::current_path(dir);
    t.cameraHead=true; t.smoothing=215; t.gate=.019f;
    t.adaptive=false; t.beta=.12f;
    t.attackMs=18; t.releaseMs=155; t.closeGate=.011f;
    t.save();
    Tracking restored;
    restored.load();
    assert(restored.attackMs==18 && restored.releaseMs==155 && restored.closeGate==.011f);
    assert(restored.cameraHead && !restored.cameraFace && restored.smoothing==215);
    assert(!restored.adaptive && restored.beta==.12f);
    assert(restored.gain==2 && restored.mouthMode==1 && restored.gate==.019f);
}
