#include "core.hpp"
#include <iphlpapi.h>
#include <shlwapi.h>
#include <cstdlib>
#include <random>

// These exports are present in the Mingw-w64 import library but missing in some headers.
#ifdef __MINGW32__
extern "C" WINSOCK_API_LINKAGE INT WSAAPI GetAddrInfoExCancel(LPHANDLE);
extern "C" WINSOCK_API_LINKAGE INT WSAAPI GetAddrInfoExOverlappedResult(LPOVERLAPPED);
#endif

namespace flow {
std::optional<Endpoint> parseUrl(const Str& url) {
    if(url.empty() || url.size()>8192 || url.find_first_of(L"\r\n\t\\")!=Str::npos || url.find(L'\0')!=Str::npos)return {};
    auto sep=url.find(L"://");
    if(sep==Str::npos || (lower(url.substr(0,sep))!=L"http" && lower(url.substr(0,sep))!=L"https"))return {};
    auto authority=url.substr(sep+3,url.find_first_of(L"/?#",sep+3)-sep-3);
    if(authority.find_first_of(L"@ %")!=Str::npos)return {};
    URL_COMPONENTS c{sizeof(c)};
    c.dwHostNameLength=c.dwUrlPathLength=c.dwExtraInfoLength=c.dwUserNameLength=c.dwPasswordLength=DWORD(-1);
    if(!WinHttpCrackUrl(url.c_str(),DWORD(url.size()),0,&c) || !c.dwHostNameLength ||
       c.dwUserNameLength || c.dwPasswordLength || !c.nPort) return {};
    Str path=c.dwUrlPathLength?Str(c.lpszUrlPath,c.dwUrlPathLength):L"/";
    if(c.dwExtraInfoLength) path.append(c.lpszExtraInfo,c.dwExtraInfoLength);
    if(auto p=path.find(L'#');p!=Str::npos) path.resize(p);
    return Endpoint{lower(Str(c.lpszHostName,c.dwHostNameLength)),path,c.nPort,c.nScheme==INTERNET_SCHEME_HTTPS};
}
bool privateIp(const SOCKADDR* addr) {
    if(addr->sa_family==AF_INET6) {
        const auto& v=reinterpret_cast<const SOCKADDR_IN6*>(addr)->sin6_addr;
        if(IN6_IS_ADDR_V4MAPPED(&v)) {
            SOCKADDR_IN a{}; a.sin_family=AF_INET;
            memcpy(&a.sin_addr,v.u.Byte+12,4); return privateIp(reinterpret_cast<SOCKADDR*>(&a));
        }
        return IN6_IS_ADDR_LOOPBACK(&v) || IN6_IS_ADDR_UNSPECIFIED(&v) ||
            IN6_IS_ADDR_LINKLOCAL(&v) || IN6_IS_ADDR_MULTICAST(&v) || (v.u.Byte[0]&254)==252;
    }
    if(addr->sa_family!=AF_INET)return true;
    auto p=reinterpret_cast<const SOCKADDR_IN*>(addr)->sin_addr.S_un.S_un_b;
    return !p.s_b1 || p.s_b1==10 || p.s_b1==127 || p.s_b1>=224 ||
        (p.s_b1==100 && p.s_b2>=64 && p.s_b2<=127) || (p.s_b1==169 && p.s_b2==254) ||
        (p.s_b1==172 && p.s_b2>=16 && p.s_b2<=31) || (p.s_b1==192 && p.s_b2==168);
}

void Job::check() const {
    if(WaitForSingleObject(cancel,0)==WAIT_OBJECT_0) throw Stopped{L"已手动停止"};
    Config c=settings();
    if(c.cap && bytes.load()>=c.cap) throw Stopped{L"已达到流量上限"};
    if(c.seconds && now()-start>=c.seconds) throw Stopped{L"已达到运行时长"};
    if(rotateAt>0 && now()>=rotateAt)throw Rotate{};
}
void Job::waitUntil(double deadline,bool interruptible) {
    HANDLE events[]={cancel,changed};
    while(true) {
        check();
        const double left=deadline-now();
        if(left<=0)return;
        auto wait=WaitForMultipleObjects(2,events,FALSE,DWORD(std::clamp(std::ceil(left*1000),1.,150.)));
        if(wait==WAIT_OBJECT_0+1 && interruptible) {check();return;}
    }
}

namespace {
[[noreturn]] void netError(DWORD code=GetLastError()) {
    if(code==ERROR_WINHTTP_TIMEOUT)throw Error{L"连接超时",true,true};
    if(code==ERROR_WINHTTP_SECURE_CHANNEL_ERROR)throw Error{L"TLS 连接失败。",false,true};
    if(code==ERROR_WINHTTP_SECURE_FAILURE)throw Error{L"服务器证书验证失败。",false,true};
    bool retry=code==ERROR_WINHTTP_NAME_NOT_RESOLVED || code==ERROR_WINHTTP_CANNOT_CONNECT ||
        code==ERROR_WINHTTP_CONNECTION_ERROR || code==ERROR_WINHTTP_RESEND_REQUEST ||
        code==ERROR_CONNECTION_ABORTED || code==ERROR_CONNECTION_REFUSED || code==ERROR_NETNAME_DELETED;
    throw Error{L"网络请求失败（"+to_wstring(code)+L"）",retry,code==ERROR_WINHTTP_CANNOT_CONNECT || code==ERROR_WINHTTP_CONNECTION_ERROR};
}
struct Internet {
    HINTERNET h;
    explicit Internet(HINTERNET value):h(value){if(!h)netError();}
    Internet(const Internet&)=delete;
    ~Internet(){if(h)WinHttpCloseHandle(h);}
};
struct Event {
    HANDLE h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Event(){CloseHandle(h);}
};
// Only the worker owns WinHTTP handles. Buffers and context outlive HANDLE_CLOSING.
struct Request {
    Event ready,closed;
    Internet handle;
    Job& job;
    DWORD error=0,received=0;
    bool attached=false;
    static void CALLBACK status(HINTERNET,DWORD_PTR context,DWORD what,void* data,DWORD length) {
        if(!context)return;
        auto& self=*reinterpret_cast<Request*>(context);
        switch(what) {
        case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING: SetEvent(self.closed.h); return;
        case WINHTTP_CALLBACK_STATUS_READ_COMPLETE: self.received=length; break;
        case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR: self.error=static_cast<WINHTTP_ASYNC_RESULT*>(data)->dwError;break;
        case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE: break;
        default:return;
        }
        SetEvent(self.ready.h);
    }
    Request(HINTERNET con,const Endpoint& ep,Job& control)
        :handle(WinHttpOpenRequest(con,L"GET",ep.path.c_str(),nullptr,WINHTTP_NO_REFERER,
             WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_REFRESH|(ep.secure?WINHTTP_FLAG_SECURE:0))),job(control) {
        DWORD disable=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_KEEP_ALIVE|WINHTTP_DISABLE_AUTHENTICATION;
        DWORD_PTR context=reinterpret_cast<DWORD_PTR>(this);
        if(!ready.h || !closed.h || !WinHttpSetOption(handle.h,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)) ||
           !WinHttpSetOption(handle.h,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof(context)) ||
           WinHttpSetStatusCallback(handle.h,status,WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS|WINHTTP_CALLBACK_FLAG_HANDLES,0)
              ==WINHTTP_INVALID_STATUS_CALLBACK) netError();
        attached=true;
    }
    ~Request(){
        if(attached && WinHttpCloseHandle(handle.h)) {
            handle.h=nullptr;
            WaitForSingleObject(closed.h,INFINITE);
        }
    }
    void await(BOOL started) {
        if(!started && GetLastError()!=ERROR_IO_PENDING)netError();
        HANDLE events[]={ready.h,job.cancel,job.changed};
        while(true) {
            DWORD r=WaitForMultipleObjects(3,events,FALSE,120);
            job.check();
            if(r==WAIT_OBJECT_0)break;
            if(r==WAIT_FAILED)netError();
        }
        if(error)netError(error);
    }
    void send(){
        job.check();
        await(WinHttpSendRequest(handle.h,L"Accept-Encoding: identity\r\nCache-Control: no-store\r\n",
            DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,reinterpret_cast<DWORD_PTR>(this)));
        await(WinHttpReceiveResponse(handle.h,nullptr));
    }
    Str header(DWORD name) {
        DWORD n=0;
        WinHttpQueryHeaders(handle.h,name,nullptr,nullptr,&n,nullptr);
        if(!n || n>65536)return {};
        Str val(n/sizeof(wchar_t),0);
        if(!WinHttpQueryHeaders(handle.h,name,nullptr,val.data(),&n,nullptr))return {};
        val.resize(n/sizeof(wchar_t));return val;
    }
    DWORD read(void* buffer,DWORD n) {
        received=0;
        await(WinHttpReadData(handle.h,buffer,n,nullptr));
        return received;
    }
};

const Str noRoute=L"无法确认物理网卡直连，已停止。";
struct Route {
    DWORD index=0;
    SOCKADDR_STORAGE remote{};
    double next=0;
    static bool physical(DWORD idx,Str* name=nullptr) {
        MIB_IF_ROW2 r{};r.InterfaceIndex=idx;
        if(GetIfEntry2(&r)!=NO_ERROR || r.OperStatus!=IfOperStatusUp ||
           !r.InterfaceAndOperStatusFlags.HardwareInterface || r.Type==IF_TYPE_TUNNEL)return false;
        if(name)*name=r.Alias;
        return true;
    }
    static bool loopback(const SOCKADDR* addr) {
        if(addr->sa_family==AF_INET)
            return reinterpret_cast<const SOCKADDR_IN*>(addr)->sin_addr.S_un.S_un_b.s_b1==127;
        if(addr->sa_family!=AF_INET6)return false;
        const auto& ip=reinterpret_cast<const SOCKADDR_IN6*>(addr)->sin6_addr;
        return IN6_IS_ADDR_LOOPBACK(&ip) || (IN6_IS_ADDR_V4MAPPED(&ip) && ip.u.Byte[12]==127);
    }
    // Inspect all answers before allowing a connection to a published node.
    void preflight(const Str& host,bool preset,bool direct,Job& job) {
#ifdef TEST_BUILD
        // The offline fixture constructs preset nodes directly on loopback.
        if(host==L"127.0.0.1" && !direct)return;
#endif
        if(!direct && !preset)return;
        ADDRINFOEXW hints{};hints.ai_socktype=SOCK_STREAM;
        ADDRINFOEXW* raw=nullptr;
        OVERLAPPED io{};Event ready;io.hEvent=ready.h;
        if(!ready.h)throw Error{L"无法创建解析事件。"};
        HANDLE lookup=nullptr;
        int rc=GetAddrInfoExW(host.c_str(),nullptr,NS_ALL,nullptr,&hints,&raw,nullptr,&io,nullptr,&lookup);
        if(rc==WSA_IO_PENDING) {
            HANDLE events[]={ready.h,job.cancel};
            try {
                while(WaitForMultipleObjects(2,events,FALSE,120)!=WAIT_OBJECT_0)job.check();
            }catch(...){
                GetAddrInfoExCancel(&lookup);
                WaitForSingleObject(ready.h,INFINITE);
                if(raw)FreeAddrInfoExW(raw);
                throw;
            }
            rc=GetAddrInfoExOverlappedResult(&io);
        }
        std::unique_ptr<ADDRINFOEXW,decltype(&FreeAddrInfoExW)> list(raw,FreeAddrInfoExW);
        if(rc || !raw) {
            if(direct)throw Error{L"域名解析失败",true};
            return; // System proxy may resolve names remotely.
        }
        bool local=false;
        for(auto a=raw;a;a=a->ai_next) {
            job.check();
            if(preset && privateIp(a->ai_addr))throw Error{L"节点指向本机或内网，已停止。"};
            if(direct) {
                if(!preset && loopback(a->ai_addr)){local=true;continue;}
                DWORD idx;
                if(GetBestInterfaceEx(a->ai_addr,&idx)!=NO_ERROR)continue;
                if(!physical(idx)) throw Error{noRoute};
                index=idx;
            }
        }
        if(direct && !index && !local)throw Error{noRoute};
    }
    void verify(HINTERNET h,Job& job,bool preset) {
        WINHTTP_CONNECTION_INFO ci{};ci.cbSize=sizeof(ci);DWORD n=sizeof(ci);
        if(!WinHttpQueryOption(h,WINHTTP_OPTION_CONNECTION_INFO,&ci,&n))throw Error{noRoute};
        remote=ci.RemoteAddress;
        auto addr=reinterpret_cast<SOCKADDR*>(&remote);
        if(!preset && loopback(addr)){
            index=0;
            std::lock_guard lk(job.guard);job.adapter=L"本机";
            return;
        }
        if(preset && privateIp(addr))throw Error{noRoute};
        Str name;
        if(GetBestInterfaceEx(addr,&index)!=NO_ERROR || !physical(index,&name))throw Error{noRoute};
        // Verify the socket's actual local address belongs to the selected hardware.
        MIB_UNICASTIPADDRESS_ROW row{};
        InitializeUnicastIpAddressEntry(&row);
        row.InterfaceIndex=index;
        memcpy(&row.Address,&ci.LocalAddress,sizeof(row.Address));
        row.Address.Ipv4.sin_port=0;
        if(GetUnicastIpAddressEntry(&row)!=NO_ERROR)throw Error{noRoute};
        std::lock_guard lk(job.guard); job.adapter=name;
    }
    void check() {
        if(!index || now()<next)return;
        DWORD actual=0; next=now()+1;
        if(GetBestInterfaceEx(reinterpret_cast<SOCKADDR*>(&remote),&actual)!=NO_ERROR ||
           actual!=index || !physical(index))throw Error{noRoute};
    }
};

struct HandshakeFailed {Error error;};

void receive(Job& job,Str url,Kind kind,bool direct,bool probe,std::string* metadata=nullptr) {
    const bool preset=kind==Kind::Speed||kind==Kind::Cdn;
    auto timeout=probe?5000:(metadata?10000:15000);
    Internet session(WinHttpOpen(L"SoftDownload/1.0.0",direct?WINHTTP_ACCESS_TYPE_NO_PROXY:WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 nullptr,nullptr,WINHTTP_FLAG_ASYNC));
    WinHttpSetTimeouts(session.h,timeout,timeout,timeout,timeout);
    DWORD tries=1;
    WinHttpSetOption(session.h,WINHTTP_OPTION_CONNECT_RETRIES,&tries,sizeof(tries));
    std::vector<char> buffer((probe||metadata)?8192:65536);
    for(int hops=0;hops<=5;hops++) {
        auto ep=parseUrl(url);
        if(!ep)throw Error{L"下载地址无效。"};
        Route route;
        const double begin=now();
        route.preflight(ep->host,preset,direct,job);
        Internet conn(WinHttpConnect(session.h,ep->host.c_str(),ep->port,0));
        Request req(conn.h,*ep,job);
        try {req.send();}
        catch(const Error& e) {
            // Only a failed connection before receiving HTTP headers qualifies.
            if(probe && ep->secure && e.connectionFailure)throw HandshakeFailed{e};
            throw;
        }
        if(direct)route.verify(req.handle.h,job,preset);
        int code=_wtoi(req.header(WINHTTP_QUERY_STATUS_CODE).c_str());
        if(code==301 || code==302 || code==303 || code==307 || code==308) {
            if(kind!=Kind::Custom)throw Error{L"节点发生跳转，已停止。"};
            auto location=req.header(WINHTTP_QUERY_LOCATION);
            wchar_t combined[8193];DWORD n=8193;
            if(location.empty() || FAILED(UrlCombineW(url.c_str(),location.c_str(),combined,&n,0)))
                throw Error{L"跳转地址无效。"};
            auto target=parseUrl(combined);
            if(!target || (ep->secure && !target->secure))throw Error{L"已拒绝不安全的跳转。"};
            url=combined;continue;
        }
        if(code==429 || (code==503 && !req.header(WINHTTP_QUERY_RETRY_AFTER).empty()))
            throw Error{L"服务器限制请求频率（HTTP "+to_wstring(code)+L"），已停止。"};
        if(kind==Kind::Custom && (code==404 || code==410))
            throw Error{L"文件不可用（HTTP "+to_wstring(code)+L"）",false,false,true};
        if(code!=200)throw Error{L"服务器返回 HTTP "+to_wstring(code)+L"，已停止。"};
        auto raw=req.header(WINHTTP_QUERY_CONTENT_LENGTH);
        long long length=raw.empty()?-1:_wtoi64(raw.c_str());
        auto type=lower(req.header(WINHTTP_QUERY_CONTENT_TYPE));
        if(kind==Kind::Speed && (length!=104857600 || !type.starts_with(L"application/octet-stream")))
            throw Error{L"测速响应与预期不符。"};
        if(type.find(L"text/html")!=Str::npos || type.find(L"application/xhtml")!=Str::npos)
            throw Error{L"收到网页，请换用文件直链。",false,false,true};
        if(kind==Kind::Custom && length>=0 && length<1000000)throw Error{L"文件小于 1 MB，请更换文件。",false,false,true};
        if(kind==Kind::Cdn && ((length>=0 && length<1000000) || type.starts_with(L"text/") ||
            type.find(L"json")!=Str::npos || type.find(L"xml")!=Str::npos))throw Error{L"CDN 文件太小或格式不符。"};
        if(metadata && length>static_cast<long long>(maxMetadata))throw Error{L"节点列表过大。"};
        long long count=0;
        double due=now();
        while(true) {
            job.check();
            if(direct)route.check();
            Config c=job.settings();
            long long size=buffer.size();
            if(!metadata && !probe) size=std::min(size,(long long)ceil(c.mbps*12500));
            if(c.cap)size=std::min(size,c.cap-job.bytes.load());
            if(size<=0)continue;
            auto n=req.read(buffer.data(),DWORD(size));
            if(!n)break;
            count+=n;
            if(metadata) {
                if(count>static_cast<long long>(maxMetadata))throw Error{L"节点列表过大。"};
                metadata->append(buffer.data(),n);continue;
            }
            job.bytes+=n;
            if(probe && count>=8192) {
                job.sampleMs=std::max(1,int((now()-begin)*1000));return;
            }
            if(!probe) {
                if(count==n)job.retry({});
                job.check();
                due=std::max(due+n/(c.mbps*125000.),now()-.025);
                job.waitUntil(due,true);
            }
        }
        if(length>=0 && count!=length)throw Error{L"本次传输提前结束",true};
        if(probe)throw Error{L"样本不足 8 KiB。"};
        if(!metadata && count<1000000)throw Error{L"文件小于 1 MB，请更换文件。",false,false,true};
        return;
    }
    throw Error{L"跳转过多，已停止。"};
}
} // namespace

Nodes fetchCatalog(Job& job,const Group& g) {
    std::string data;
    try {receive(job,g.url(),Kind::Catalog,false,false,&data);}
    catch(const Stopped&){throw Error{L"列表请求超时或已取消。"};}
    return parseCatalog(std::move(data),g);
}

void probeNode(Job& job,Node& node,bool direct,bool compatibility) {
    try {
        try {
            receive(job,node.url,node.kind,direct,true);
        } catch(const HandshakeFailed& failure) {
            if(!compatibility || node.kind!=Kind::Speed || job.bytes ||
               !node.url.ends_with(L"/download?size=104857600"))throw failure.error;
            job.check();
            // Separate HTTP sample. Preserve host, explicit port, path and query.
            const Str alternate=L"http"+node.url.substr(5);
            job.update({100,now()-job.start+6,8192});
            receive(job,alternate,node.kind,direct,true);
            node.url=alternate;
            node.viaHttp=true;
        }
        node.ms=job.sampleMs;
        job.result=L"可用";
    } catch(const Stopped&){job.failed=true;job.result=L"检测超时或取消";}
      catch(const Error& e){job.failed=true;job.result=e.text;}
      catch(...){job.failed=true;job.result=L"检测失败";}
    job.elapsed=now()-job.start;
    job.done=true;
}

void transfer(Job& job,const Nodes& targets,bool direct,Plan plan) {
    size_t index=0;
    int attempt=0;
    constexpr int delays[]={2,5,10};
    const bool custom=!targets.empty() && targets[0].kind==Kind::Custom;
    const bool cycle=custom && plan.mode!=Rotation::Fixed;
    std::minstd_rand rng(unsigned(GetTickCount64()^Clock::now().time_since_epoch().count()));
    auto remaining=[&]{
        size_t count=0;
        for(size_t i=0;i<targets.size();++i)if(!job.invalid[i])++count;
        return count;
    };
    auto deadline=[&]{
        job.rotateAt=cycle && plan.mode==Rotation::Timed && remaining()>1?now()+plan.seconds:0;
    };
    auto advance=[&](const Str& reason){
        job.rotateAt=0;
        job.check();
        size_t next=index;
        if(!custom){
            if(++next>=targets.size())throw Error{reason+L"，没有其他可用节点。"};
        }else{
            if(!cycle)throw Error{reason};
            // Reservoir sampling picks uniformly among other active links.
            size_t seen=0;
            for(size_t step=1;step<targets.size();++step){
                auto k=(index+step)%targets.size();
                if(job.invalid[k])continue;
                if(plan.mode!=Rotation::Random){next=k;break;}
                if(std::uniform_int_distribution<size_t>(1,++seen)(rng)==1)next=k;
            }
            if(next==index){
                if(job.invalid[index])throw Error{reason+L" · 没有其他可用直链。"};
                return;
            }
        }
        index=next;attempt=0;
        job.active=index;
        job.switches++;
        {std::lock_guard lk(job.guard);job.adapter.clear();job.retryText.clear();}
        job.record(reason+L" · 切换至 "+(custom?targets[index].label:parseUrl(targets[index].url)->host));
        deadline();
    };
    try {
        if(targets.empty() || targets.size()>maxLinks)throw Error{L"下载列表为空或超出上限。"};
        if(plan.mode==Rotation::Timed && !(plan.seconds>0))throw Error{L"轮换间隔无效。"};
        deadline();
        for(;;) {
            try{
                job.check();
                const auto& target=targets[index];
                try {
                    receive(job,target.url,target.kind,direct,false);
                    attempt=0;
                    job.waitUntil(now()+1);
                    if(cycle && plan.mode!=Rotation::Timed)advance(L"文件已读完");
                } catch(const Error& e) {
                    if(!e.transient){
                        if(custom && e.invalidLink){
                            job.invalid[index]=true;
                            advance(e.text);
                            continue;
                        }
                        throw;
                    }
                    job.check();
                    if(attempt==3) {
                        if(custom)job.invalid[index]=true;
                        advance(e.text+L"，重试 3 次仍未恢复。");
                        continue;
                    }
                    int wait=delays[attempt++];
                    job.record(e.text+L"，"+to_wstring(wait)+L" 秒后重试（"+to_wstring(attempt)+L"/3）");
                    double until=now()+wait;
                    while(now()<until) {
                        job.retry(e.text+L"，"+to_wstring(int(ceil(until-now())))+L" 秒后重试（"+to_wstring(attempt)+L"/3）");
                        job.waitUntil(std::min(until,now()+.2));
                    }
                    job.retries++;job.retry(L"正在重新连接…");
                }
            }catch(const Rotate&){
                // receive() unwinds and closes its request before another is opened.
                advance(L"达到轮换间隔");
            }
        }
    } catch(const Stopped& s) { job.result=s.reason; }
      catch(const Error& e) { job.failed=true;job.result=e.text; }
      catch(...) {job.failed=true;job.result=L"请求出错，已停止。";}
    job.elapsed=now()-job.start;
    job.done=true;
}
} // namespace flow
