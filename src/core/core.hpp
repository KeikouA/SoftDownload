#pragma once
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#else
#include <condition_variable>
#include <sys/socket.h>
#endif
#include <cstdint>
#include <cwchar>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace flow {
using Str = std::wstring;
using Clock = std::chrono::steady_clock;
using std::to_wstring;
inline double now() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}
inline Str trim(Str s) {
    const auto first = s.find_first_not_of(L" \r\n\t");
    return first == Str::npos ? L"" : s.substr(first,s.find_last_not_of(L" \r\n\t")-first+1);
}
inline Str lower(Str s) {
    for (auto& c:s) if(c>=L'A' && c<=L'Z') c+=32;
    return s;
}
inline Str number(double x,int n=2) {
    wchar_t b[64]; swprintf(b,64,L"%.*f",n,x);
    Str s=b;
    if(n>0) { while(s.ends_with(L"0")) s.pop_back(); if(s.ends_with(L"."))s.pop_back(); }
    return s;
}
inline Str sizeText(double b) {
    if(b>=1e12) return number(b/1e12)+L" TB";
    if(b>=1e9) return number(b/1e9)+L" GB";
    if(b>0 && b<1e6) return number(b/1000)+L" KB";
    return number(b/1e6)+L" MB";
}
inline Str timeText(double seconds) {
    int t=int(std::ceil(std::max(0.,seconds)));
    wchar_t b[48]; swprintf(b,48,L"%02d:%02d:%02d",t/3600,t/60%60,t%60); return b;
}
#ifdef _WIN32
inline Str localTime(bool seconds=true) {
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t b[24]; swprintf(b,24,seconds?L"%02d:%02d:%02d":L"%02d:%02d",t.wHour,t.wMinute,t.wSecond); return b;
}
#endif
struct Config {
    double mbps=5, seconds=1800;
    long long cap=1000000000;
    Str mode() const {
        if(!seconds) return cap?L"不限时 · 限量":L"仅手动停止";
        return cap?L"定时 · 限量":L"定时 · 不限量";
    }
    Str remaining(double elapsed) const { return seconds?timeText(seconds-elapsed):L"不限时"; }
};
inline Str parseSettings(Str r,Str d,Str g,Config& out) {
    auto val=[](Str s){
        s=trim(s); std::replace(s.begin(),s.end(),L',',L'.');
        if(s.empty() || s.find_first_not_of(L"0123456789.")!=Str::npos) return -1.;
        wchar_t* end=nullptr; double v=wcstod(s.c_str(),&end);
        return end && !*end && end!=s.c_str() && std::isfinite(v)?v:-1.;
    };
    double rate=val(r), minutes=val(d),gb=val(g);
    if(rate<0.1 || rate>10000) return L"限速范围为 0.1 至 10000 Mbps。";
    if(minutes!=0 && (minutes<.1 || minutes>10080)) return L"时长填 0 不限时，或填 0.1 至 10080 分钟。";
    if(gb!=0 && (gb<.000001 || gb>100000)) return L"流量上限填 0 或 0.000001 至 100000 GB。";
    out={rate,minutes*60,std::llround(gb*1e9)}; return {};
}
struct Error { Str text; bool transient=false; bool connectionFailure=false; bool invalidLink=false; };
struct Stopped { Str reason; };
struct Endpoint { Str host,path; uint16_t port; bool secure; };
std::optional<Endpoint> parseUrl(const Str&);
bool privateIp(const struct sockaddr* ip);
enum class Kind { Speed, Cdn, Custom, Catalog };
struct Node {
    Str key,label,url;
    int ms=0;
    Kind kind=Kind::Speed;
    bool viaHttp=false;
    Str protocol() const {return url.size()>5 && (url[4]==L's'||url[4]==L'S')?L"HTTPS":L"HTTP";}
    Str display() const {
        Str prefix=ms?to_wstring(ms)+L" ms  ·  ":L"";
        return prefix+(viaHttp?L"HTTP 兼容":protocol())+L"  ·  "+label;
    }
};
using Nodes=std::vector<Node>;
struct Group {
    const wchar_t *name,*file,*code;
    Kind kind=Kind::Speed;
    Str repo() const;
    Str url() const;
    Str source() const {return *file?repo()+L" 的 "+file:Str(name);}
};
inline constexpr Group groups[]={
    {L"中国大陆",L"CN.csv",L"CN"},{L"中国电信",L"telecom.csv",L"CN"},
    {L"中国联通",L"unicom.csv",L"CN"},{L"中国移动",L"mobile.csv",L"CN"},
    {L"中国香港",L"HK.csv",L"HK"},{L"中国台湾",L"TW.csv",L"TW"},
    {L"日本",L"JP.csv",L"JP"},{L"新加坡",L"SG.csv",L"SG"},
    {L"国内 CDN",L"assets/config.default.json",L"cn",Kind::Cdn},
    {L"全球 CDN",L"assets/config.default.json",L"global",Kind::Cdn},
    {L"经典节点",L"",L""},{L"我的收藏",L"",L""}
};
inline constexpr int classicGroup=10,favoriteGroup=11;
inline constexpr int firstGroup[]={0,8,classicGroup,int(std::size(groups))};
inline constexpr const wchar_t* providers[]={L"speedtest.cn-CN-ID",L"better-speedtest",L"本地节点"};
inline int providerOf(int i){return i>=classicGroup?2:i>=8?1:0;}
inline constexpr size_t maxFavorites=128;
Nodes classicNodes();
bool validFavorite(const Node&);
Str favoritesPath();
Nodes loadFavorites(const Str& path);
void saveFavorites(const Str& path,const Nodes&);

constexpr size_t maxMetadata=262144;
Nodes parseCatalog(std::string bytes,const Group&);
enum class Rotation { Fixed, Sequential, Random, Timed };
struct Plan {
    Rotation mode=Rotation::Fixed;
    double seconds=60;
};
struct Rotate {};
constexpr size_t maxLinks=128;
struct LinkEntry {
    Str url;
    bool favorite=false;
    int ms=0; // Negative means the last check or download failed.
    Str label(size_t number,bool detail=false) const;
};
struct Playlist {
    std::vector<LinkEntry> links;
    bool remember=false;
    bool onlyFavorites=false;
    size_t selected=0;
    Str name=L"默认分组";
    Rotation mode=Rotation::Fixed;
    Str seconds=L"60",draft; // Drafts are never persisted.
    std::vector<size_t> visible() const;
    void normalize();
    size_t add(const Str& text);
};
constexpr size_t maxGroups=32;
constexpr size_t maxTotalLinks=512;
using Library=std::vector<Playlist>;
bool validGroupName(const Str&);
Library loadLibrary(const Str&);
void saveLibrary(const Str&,const Library&);
struct Job {
    mutable std::mutex guard;
    Config config;
    const double start=now();
    std::atomic<long long> bytes{0};
    std::atomic<int> retries{0}, switches{0};
    std::atomic<bool> done{false};
    std::atomic<size_t> active{0};
    std::array<std::atomic<bool>,maxLinks> invalid{};
    double rotateAt=0; // Worker-owned deadline, independent of total duration.

#ifdef _WIN32
    HANDLE cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE changed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
#else
    std::condition_variable wake;
    std::atomic<bool> cancelled{false};
    bool changed=false;
#endif
    Str result, retryText,adapter;
    std::deque<Str> log;
    bool failed=false;
    double elapsed=0;
    int sampleMs=0;
    explicit Job(Config c={}):config(c){}
    Job(const Job&)=delete;
#ifdef _WIN32
    ~Job(){ CloseHandle(cancel); CloseHandle(changed); }
    void stop(){SetEvent(cancel);}
    void update(Config c) { std::lock_guard lk(guard); config=c; SetEvent(changed); }
    bool stopped() const {return WaitForSingleObject(cancel,0)==WAIT_OBJECT_0;}
#else
    void stop(){cancelled=true;wake.notify_all();}
    bool stopped() const {return cancelled.load();}
    void update(Config c){
        {std::lock_guard lk(guard);config=c;changed=true;}
        wake.notify_all();
    }
#endif
    Config settings() const { std::lock_guard lk(guard); return config; }
    void record(Str s){ std::lock_guard lk(guard); if(log.size()>=80)log.pop_front(); log.push_back(std::move(s)); }
    void retry(Str s){std::lock_guard lk(guard);retryText=std::move(s);}
    void check() const;
    void waitUntil(double deadline,bool interruptible=false);
};
void transfer(Job&,const Nodes&,bool physical,Plan plan={});
void probeNode(Job&,Node&,bool physical,bool compatibility);
Nodes fetchCatalog(Job&,const Group&);
inline void orderByTime(Nodes& nodes) {
    std::sort(nodes.begin(),nodes.end(),[](const Node& a,const Node& b) {
        return a.ms==b.ms?a.key<b.key:a.ms<b.ms;
    });
}
} // namespace flow
