#define NOMINMAX
#include <winsock2.h>
#include "Vmc.h"
#include <imgui.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cctype>
#pragma comment(lib,"ws2_32.lib")

namespace {
struct Reader {
    std::string_view data;
    std::string_view string() {
        auto end=data.find(char(0));
        if(end==data.npos || end>255 || ((end+4u) & ~size_t(3))>data.size()) {
            data={}; return {};
        }
        auto text=data.substr(0,end);
        data.remove_prefix((end+4u)&~size_t(3));
        return text;
    }
    uint32_t word() {
        uint32_t v=0;
        for(unsigned char c:data.substr(0,4)) v=(v<<8)|c;
        data.remove_prefix(4);
        return v;
    }
    float number() { return std::bit_cast<float>(word()); }
};
constexpr double timeout=.35;
}

void Vmc::decode(std::string_view data,double now,int depth) {
    if(depth>6 || data.size()%4) return;
    Reader r{data};
    auto path=r.string();
    if(path=="#bundle") {
        if(r.data.size()<8) return;
        r.data.remove_prefix(8);
        while(r.data.size()>=4) {
            auto n=r.word();
            if(!n || n>r.data.size() || n%4) return;
            decode(r.data.substr(0,n),now,depth+1);
            r.data.remove_prefix(n);
        }
        return;
    }
    auto types=r.string();
    if(path=="/VMC/Ext/Blend/Apply" && types=="," && r.data.empty()) {
        for(auto& c:channels) if(c.pending) {
            if(c.pendingUntil>=now) { c.value=c.next; c.until=now+timeout; }
            c.pending=false;
        }
        return;
    }
    if(path=="/VMC/Ext/Blend/Val" && types==",sf") {
        std::string key(r.string());
        if(r.data.size()!=4) return;
        for(char& c:key) c=char(std::tolower((unsigned char)c));
        static constexpr std::string_view names[]{"blink","blink_l","blink_r","a","i","u","e","o","joy","happy"};
        if(key=="blinkleft" || key=="blink_l") key="eyeblinkleft";
        if(key=="blinkright" || key=="blink_r") key="eyeblinkright";
        if(key=="aa") key="a";
        if(key=="ih") key="i";
        if(key=="ou") key="u";
        if(key=="ee") key="e";
        if(key=="oh") key="o";
        float value=r.number();
        if(!std::isfinite(value)) return;
        int shape=ark::index(key);
        for(int i=0;i<int(channels.size());i++) if(i<10 ? key==names[i] : i-10==shape) {
            auto& c=channels[i];
            c.next=std::clamp(value,0.f,1.f);
            c.pending=true;
            c.pendingUntil=now+timeout;
        }
    }
    if(path!="/VMC/Ext/Bone/Pos" || types!=",sfffffff") return;
    std::string role(r.string());
    if(role.empty() || role.size()>48 || r.data.size()!=28) return;
    role[0]=char(std::tolower((unsigned char)role[0]));
    r.data.remove_prefix(12);
    float x=r.number(),y=r.number(),z=r.number(),w=r.number();
    // Unity left-handed coordinates to glTF (reflect Z).
    glm::quat q(w,-x,-y,z);
    float len=glm::length(q);
    if(!std::isfinite(len) || len<.001f || (bones.size()>=80 && !bones.contains(role))) return;
    bones[role]={q/len,now+timeout};
}

Vmc::~Vmc() { stop(); }
void Vmc::stop() {
    if(socketId!=INVALID_SOCKET) {
        closesocket(socketId);
        socketId=INVALID_SOCKET;
        WSACleanup();
    }
    bones.clear();
    channels={};
}
bool Vmc::start() {
    stop();
    error=nullptr;
    WSADATA info{};
    if(port<1 || port>65535) { error="Invalid UDP port"; return false; }
    if(WSAStartup(MAKEWORD(2,2),&info)) { error="Winsock unavailable"; return false; }
    socketId=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(socketId==INVALID_SOCKET) { WSACleanup(); error="Socket failed"; return false; }
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    addr.sin_port=htons(static_cast<u_short>(port));
    u_long mode=1;
    if(ioctlsocket(socketId,FIONBIO,&mode) ||
       bind(socketId,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))) {
        stop(); error="Cannot bind UDP port"; return false;
    }
    return true;
}
void Vmc::poll(double now) {
    if(socketId==INVALID_SOCKET) return;
    time=now;
    std::erase_if(bones,[now](auto& entry){return entry.second.until<now;});
    char buffer[65536];
    for(int i=0;i<256;i++) {
        int n=recv(socketId,buffer,sizeof(buffer),0);
        if(n==SOCKET_ERROR) {
            if(WSAGetLastError()!=WSAEWOULDBLOCK) { stop(); error="Receive failed"; }
            break;
        }
        if(n) decode({buffer,size_t(n)},now);
    }
}
int Vmc::merge(std::optional<FaceWeights>& face,bool preferCamera) const {
    int used=0;
    const bool prefer=preferCamera && face.has_value();
    for(int i=0;!prefer && i<10;) {
        int end=i==0?3:i==3?8:10;
        float value=-1;
        for(;i<end;i++) if(channels[i].until>time) value=std::max(value,channels[i].value);
        if(value<0) continue;
        ++used;
        if(!face) { face.emplace(); face->hasBlink=false; face->hasMouth=false; }
        if(end==3) {
            face->blink=value; face->hasBlink=true;
            face->arkit.clear(ark::eyeBlinkLeft); face->arkit.clear(ark::eyeBlinkRight);
        } else if(end==8) {
            face->mouth=value; face->hasMouth=true; face->arkit.clear(ark::jawOpen);
        } else {
            face->happy=value;
            face->arkit.clear(ark::mouthSmileLeft); face->arkit.clear(ark::mouthSmileRight);
        }
    }
    for(int i=0;i<ark::Count;i++) {
        auto& c=channels[10+i];
        if(c.until<=time || (prefer && face->arkit.present[i])) continue;
        if(!face) { face.emplace(); face->hasBlink=false; face->hasMouth=false; }
        ++used;
        face->arkit.set(i,c.value);
        if(i==ark::eyeBlinkLeft || i==ark::eyeBlinkRight) { face->hasBlink=true; face->blink=0; }
        if(i==ark::jawOpen) { face->hasMouth=true; face->mouth=0; }
        if(i==ark::mouthSmileLeft || i==ark::mouthSmileRight) face->happy=0;
    }
    return used;
}
void Vmc::diagnostics() const {
    if(socketId==INVALID_SOCKET) {
        ImGui::Text("VMC: %s",error?error:"off");
        return;
    }
    double latest=0;
    int count=0;
    for(auto& c:channels) if(c.until>time) {
        ++count;
        latest=std::max(latest,c.until);
    }
    ImGui::Text("VMC: %d bones / %d face",int(bones.size()),count);
    if(auto h=bones.find("head");h!=bones.end())
        ImGui::Text("Head age %.0f ms",1000*(time+timeout-h->second.until));
    if(count) ImGui::Text("Last blend age %.0f ms",1000*(time+timeout-latest));
    if(!count && bones.empty()) ImGui::TextDisabled("Waiting for valid input");
}
void Vmc::panel() {
    bool enabled=socketId!=INVALID_SOCKET;
    if(ImGui::Checkbox("VMC",&enabled)) {
        if(enabled) enabled=start(); else stop();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(92);
    ImGui::BeginDisabled(enabled);
    ImGui::InputInt("UDP",&port,0,0);
    ImGui::EndDisabled();
    if(error) ImGui::TextUnformatted(error);
    if(enabled) {
        int count=0;
        for(auto& c:channels) count+=c.until>time;
        ImGui::Text("127.0.0.1   Bones %d   Face %d",int(bones.size()),count);
        ImGui::Checkbox("Normalized bones",&normalized);
    }
}
