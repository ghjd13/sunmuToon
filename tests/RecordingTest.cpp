// Decode only the isolated 720p verification recordings (Media Foundation).
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <string_view>
#include <cmath>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
#pragma comment(lib,"ole32.lib")
using Microsoft::WRL::ComPtr;
static void check(HRESULT h) {
    if(FAILED(h)) {std::cerr<<"Media Foundation error "<<std::hex<<h;exit(1);}
}

static ComPtr<IMFSourceReader> openRecording(const wchar_t* path,bool audio) {
    ComPtr<IMFAttributes> a;
    check(MFCreateAttributes(&a,2));
    check(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
    ComPtr<IMFSourceReader> r;
    check(MFCreateSourceReaderFromURL(path,a.Get(),&r));
    DWORD stream=audio?MF_SOURCE_READER_FIRST_AUDIO_STREAM:MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    check(r->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE));
    check(r->SetStreamSelection(stream,TRUE));
    ComPtr<IMFMediaType> t;
    check(MFCreateMediaType(&t));
    check(t->SetGUID(MF_MT_MAJOR_TYPE,audio?MFMediaType_Audio:MFMediaType_Video));
    check(t->SetGUID(MF_MT_SUBTYPE,audio?MFAudioFormat_PCM:MFVideoFormat_RGB32));
    if(audio) check(t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));
    check(r->SetCurrentMediaType(stream,nullptr,t.Get()));
    return r;
}

template<class Inspect>
static bool next(IMFSourceReader* reader,DWORD stream,Inspect inspect) {
    for(;;) {
        DWORD flags; LONGLONG time;
        ComPtr<IMFSample> sample;
        check(reader->ReadSample(stream,0,nullptr,&flags,&time,&sample));
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) return false;
        if(!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->ConvertToContiguousBuffer(&buffer));
        BYTE* bytes; DWORD size;
        check(buffer->Lock(&bytes,nullptr,&size));
        inspect(time/10000.,bytes,size);
        check(buffer->Unlock());
        return true;
    }
}

int wmain(int argc,wchar_t** argv) {
    if(argc<2) return 2;
    bool sync=argc==3 && std::wstring_view(argv[2])==L"--sync";
    check(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    check(MFStartup(MF_VERSION));
    const auto v=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    const auto a=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    auto reader=openRecording(argv[1],false);
    std::vector<double> visual,sound;
    int pink=0,frames=0,empty=0;
    bool active=false;
    auto inspect=[&](double ms,BYTE* p,DWORD size) {
        if(size!=1280*720*4) exit(3);
        int dark=0,green=0,magenta=0;
        for(int i=0;i<1280*720;i+=3) {
            BYTE* c=p+4*i;
            dark+=c[1]<200 && i%1280>80;
            green+=i%1280<50 && c[1]>220 && c[0]<40 && c[2]<40;
            magenta+=c[0]>210 && c[1]<30 && c[2]>210;
        }
        if(magenta>500) ++pink;
        if(dark<500) ++empty;
        if(green>5000 && !active) visual.push_back(ms);
        active=green>5000;
        if(!sync && (frames==0 || frames==15 || frames==30)) {
            for(int i=0;i<1280*720;++i) { std::swap(p[4*i],p[4*i+2]); p[4*i+3]=255; }
            std::string path="sample-"+std::to_string(frames)+".png";
            if(!stbi_write_png(path.c_str(),1280,720,4,p,1280*4)) exit(4);
        }
        ++frames;
    };
    if(sync) {
        while(next(reader.Get(),v,inspect)) {}
        auto audio=openRecording(argv[1],true);
        ComPtr<IMFMediaType> format;
        check(audio->GetCurrentMediaType(a,&format));
        auto rate=MFGetAttributeUINT32(format.Get(),MF_MT_AUDIO_SAMPLES_PER_SECOND,0);
        auto channels=MFGetAttributeUINT32(format.Get(),MF_MT_AUDIO_NUM_CHANNELS,0);
        if(!rate || !channels) return 5;
        double last=-1000;
        while(next(audio.Get(),a,[&](double ms,BYTE* p,DWORD size) {
            for(unsigned i=0;i<size/2;i+=channels) {
                if(std::abs(int(reinterpret_cast<short*>(p)[i]))<1000) continue;
                double t=ms+i*1000./channels/rate;
                if(t-last>500) sound.push_back(t);
                last=t;
            }
        })) {}
        std::cout<<"Audio "<<sound.size()<<" video "<<visual.size()<<"\n";
        for(size_t i=0;i<std::min(sound.size(),visual.size());++i)
            std::cout<<"pulse "<<i<<" audio "<<sound[i]<<" video "<<visual[i]<<" difference_ms "<<visual[i]-sound[i]<<"\n";
        if(sound.size()!=5 || visual.size()!=5) return 6;
    } else {
        for(int minute=0;minute<=30;++minute) {
            PROPVARIANT pos{};
            pos.vt=VT_I8;
            pos.hVal.QuadPart=10000000LL*(minute==0?3:minute==30?1798:60*minute);
            check(reader->SetCurrentPosition(GUID_NULL,pos));
            if(!next(reader.Get(),v,inspect)) return 7;
        }
    }
    std::cout<<"frames "<<frames<<" editor_bar "<<pink<<" empty "<<empty<<std::endl;
    return pink || (!sync && empty) ? 8:0;
}
