#include "../Tracking.h"
#include <cassert>
#include <filesystem>
int main() {
    Tracking t;
    t.updateMic(.007f,true);
    assert(!t.open && !t.weight);
    t.updateMic(.065f,true);
    assert(t.open && t.weight>.999f);
    t.updateMic(.02f,true);
    float low=t.weight;
    t.gain=2;
    t.updateMic(.02f,true);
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
    t.updateMic(.8f,false);
    f->mouth=.5f;
    assert(!t.mix(f) && f->mouth==.5f);
    auto dir=std::filesystem::absolute("x64/tracking-test");
    std::filesystem::create_directories(dir);
    std::filesystem::current_path(dir);
    t.cameraHead=true; t.smoothing=215; t.gate=.019f;
    t.save();
    Tracking restored;
    restored.load();
    assert(restored.cameraHead && !restored.cameraFace && restored.smoothing==215);
    assert(restored.gain==2 && restored.mouthMode==1 && restored.gate==.019f);
}
