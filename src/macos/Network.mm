#import "Strings.hpp"
#include "core/transport.hpp"
#include <arpa/inet.h>
#include <netdb.h>
#include <exception>
#include <cstring>
#include <dispatch/dispatch.h>

namespace flow {
Str utf8(const std::string& bytes) {
    NSString *s=[[NSString alloc] initWithBytes:bytes.data() length:bytes.size() encoding:NSUTF8StringEncoding];
    if(!s)throw Error{L"节点列表不是有效的 UTF-8。"};
    return flow::fromNSString(s);
}
std::optional<Endpoint> parseUrl(const Str& raw) {
    if(raw.empty() || raw.size()>8192 || raw.find_first_of(L"\r\n\t\\ ")!=Str::npos ||
       raw.find(L'\0')!=Str::npos)return {};
    auto pos=raw.find(L"://");
    if(pos==Str::npos)return {};
    auto scheme=lower(raw.substr(0,pos));
    if(scheme!=L"https" && scheme!=L"http")return {};
    auto authority=raw.substr(pos+3,raw.find_first_of(L"/?#",pos+3)-pos-3);
    if(authority.empty() || authority.find_first_of(L"@%")!=Str::npos || authority.back()==L':')return {};
    NSURLComponents *parts=[NSURLComponents componentsWithString:native(raw)];
    if(!parts.URL || !parts.host.length || parts.user || parts.password)return {};
    bool tls=scheme==L"https";
    auto port=parts.port?parts.port.longLongValue:(tls?443:80);
    if(port<1 || port>65535)return {};
    Str path=parts.percentEncodedPath.length?flow::fromNSString(parts.percentEncodedPath):L"/";
    if(parts.percentEncodedQuery)path+=L"?"+flow::fromNSString(parts.percentEncodedQuery);
    return Endpoint{lower(flow::fromNSString(parts.host)),path,uint16_t(port),tls};
}

bool privateIp(const sockaddr* addr) {
    if(addr->sa_family==AF_INET6){
        const auto& v=reinterpret_cast<const sockaddr_in6*>(addr)->sin6_addr;
        if(IN6_IS_ADDR_V4MAPPED(&v)){
            sockaddr_in a{};a.sin_family=AF_INET;
            memcpy(&a.sin_addr,v.s6_addr+12,4);
            return privateIp(reinterpret_cast<const sockaddr*>(&a));
        }
        return IN6_IS_ADDR_LOOPBACK(&v)||IN6_IS_ADDR_UNSPECIFIED(&v)||IN6_IS_ADDR_LINKLOCAL(&v)||
               IN6_IS_ADDR_MULTICAST(&v)||(v.s6_addr[0]&254)==252;
    }
    if(addr->sa_family!=AF_INET)return true;
    auto ip=ntohl(reinterpret_cast<const sockaddr_in*>(addr)->sin_addr.s_addr);
    unsigned a=ip>>24,b=(ip>>16)&255;
    return !a||a==10||a==127||a>=224||(a==100 && b>=64 && b<=127)||(a==169 && b==254)||
           (a==172 && b>=16 && b<=31)||(a==192 && b==168);
}
static void checkHost(const Str& host) {
    addrinfo hints{},*answers=nullptr;
    hints.ai_socktype=SOCK_STREAM;
    if(getaddrinfo(native(host).UTF8String,nullptr,&hints,&answers)!=0)
        throw Error{L"节点域名解析失败",true};
    std::unique_ptr<addrinfo,decltype(&freeaddrinfo)> list(answers,freeaddrinfo);
    for(auto p=answers;p;p=p->ai_next)
        if(privateIp(p->ai_addr))throw Error{L"节点指向本机或内网，已停止。"};
}

void Job::waitUntil(double deadline,bool interruptible) {
    for(;;){
        check();
        auto left=deadline-now();
        if(left<=0)return;
        std::unique_lock lock(guard);
        wake.wait_for(lock,std::chrono::duration<double>(std::min(left,.1)),[&]{return changed||stopped();});
        bool edited=changed;
        changed=false;
        lock.unlock();
        if(edited && interruptible){check();return;}
    }
}
} // namespace flow

using namespace flow;

// The delegate queue is serial. Only didComplete signals the worker, so the
// worker's Job and catalog remain alive even during cancellation.
@interface SDStream : NSObject <NSURLSessionDataDelegate> {
@public
    Job *job;
    Kind kind;
    bool probe, sampled, headers;
    int hops;
    double start, due;
    long long count, length;
    std::string *metadata;
    std::exception_ptr failure;
    dispatch_semaphore_t finished;
}
@end

@implementation SDStream
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task
 willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:(NSURLRequest *)request
 completionHandler:(void (^)(NSURLRequest *))completion {
    try {
        job->check();
        auto next=parseUrl(flow::fromNSString(request.URL.absoluteString));
        if(kind!=Kind::Custom || ++hops>5 || !next ||
           ([response.URL.scheme.lowercaseString isEqualToString:@"https"] && !next->secure))
            throw Error{L"已拒绝跳转，请检查文件直链。"};
    }catch(...){failure=std::current_exception();completion(nil);return;}
    completion(request);
}
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task
 didReceiveResponse:(NSURLResponse *)response completionHandler:(void (^)(NSURLSessionResponseDisposition))completion {
    headers=true;
    if(!failure)try {
        job->check();
        if(![response isKindOfClass:NSHTTPURLResponse.class])throw Error{L"响应格式错误。"};
        NSHTTPURLResponse *http=(NSHTTPURLResponse *)response;
        length=response.expectedContentLength;
        validateResponse(kind,int(http.statusCode),length,lower(flow::fromNSString([http valueForHTTPHeaderField:@"Content-Type"])),
                         [http valueForHTTPHeaderField:@"Retry-After"].length>0);
        due=now();
    }catch(...){failure=std::current_exception();}
    completion(failure?NSURLSessionResponseCancel:NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task didReceiveData:(NSData *)data {
    if(sampled || failure)return;
    try {
        job->check();
        if(metadata){
            if(data.length>maxMetadata-metadata->size())throw Error{L"节点列表过大。"};
            metadata->append(static_cast<const char *>(data.bytes),data.length);
            count+=data.length;
            return;
        }
        if(probe){
            count+=std::min(8192LL-count,(long long)data.length);
            job->bytes=count;
            if(count==8192){
                sampled=true;
                job->sampleMs=std::max(1,int((now()-start)*1000));
                [task cancel];
            }
            return;
        }
        if(!count)job->retry({});
        long long left=data.length;
        // Pause the network task while pacing instead of buffering whole files.
        bool suspended=false;
        while(left>0){
            job->check();
            Config c=job->settings();
            auto n=std::min(left,(long long)ceil(c.mbps*12500));
            if(c.cap)n=std::min(n,c.cap-job->bytes.load());
            if(n<=0)continue;
            left-=n;count+=n;job->bytes+=n;
            job->check();
            due=std::max(due+n/(c.mbps*125000.),now()-.025);
            if(due-now()>.003){
                if(!suspended){[task suspend];suspended=true;}
                job->waitUntil(due,true);
            }
        }
        if(suspended)[task resume];
    }catch(...){failure=std::current_exception();[task cancel];}
}
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error {
    try {
        if(!failure && !sampled){
            job->check();
            if(error){
                NSInteger code=error.code;
                bool transient=code==NSURLErrorTimedOut || code==NSURLErrorCannotConnectToHost ||
                    code==NSURLErrorCannotFindHost || code==NSURLErrorNetworkConnectionLost ||
                    code==NSURLErrorNotConnectedToInternet || code==NSURLErrorDNSLookupFailed;
                Error problem{L"网络请求失败（"+to_wstring(code)+L"）",transient};
                if(probe && !headers && [task.originalRequest.URL.scheme.lowercaseString isEqualToString:@"https"] &&
                   (code==NSURLErrorCannotConnectToHost || code==NSURLErrorSecureConnectionFailed ||
                   (code<=NSURLErrorServerCertificateHasBadDate && code>=NSURLErrorServerCertificateNotYetValid)))
                    throw HandshakeFailed{problem};
                throw problem;
            }
            if(!headers || (length>=0 && length!=count))throw Error{L"本次传输提前结束",true};
            if(probe)throw Error{L"样本不足 8 KiB。"};
            if(!metadata && count<1000000)throw Error{L"文件小于 1 MB，请更换文件。",false,false,true};
        }
    }catch(...){failure=std::current_exception();}
    dispatch_semaphore_signal(finished);
}
@end

namespace flow {
void receive(Job& job,Str url,Kind kind,bool direct,bool probe,std::string *metadata) {
    @autoreleasepool {
        if(direct)throw Error{L"macOS 版本使用系统网络设置。"};
        job.check();
        SDStream *stream=[SDStream new];
        stream->job=&job;stream->kind=kind;stream->metadata=metadata;
        stream->probe=probe;stream->start=now();stream->length=-1;
        stream->finished=dispatch_semaphore_create(0);
        auto ep=parseUrl(url);
        if(!ep)throw Error{L"下载地址无效。"};
        if(kind==Kind::Cdn || kind==Kind::Speed)checkHost(ep->host);
        job.check();
        NSURL *address=[NSURL URLWithString:native(url)];
        if(!address)throw Error{L"下载地址无效。"};
        NSURLSessionConfiguration *cfg=NSURLSessionConfiguration.ephemeralSessionConfiguration;
        cfg.URLCache=nil;cfg.HTTPCookieStorage=nil;cfg.URLCredentialStorage=nil;
        cfg.requestCachePolicy=NSURLRequestReloadIgnoringLocalCacheData;
        cfg.timeoutIntervalForRequest=probe?5:(metadata?10:15);
        cfg.HTTPAdditionalHeaders=@{@"Accept-Encoding":@"identity",@"Cache-Control":@"no-store",
                                    @"User-Agent":@"SoftDownload/1.0.0"};
        NSURLSession *session=[NSURLSession sessionWithConfiguration:cfg delegate:stream delegateQueue:nil];
        NSURLSessionDataTask *task=[session dataTaskWithURL:address];
        [task resume];
        std::exception_ptr abortReason;
        while(dispatch_semaphore_wait(stream->finished,dispatch_time(DISPATCH_TIME_NOW,100*NSEC_PER_MSEC))){
            if(abortReason)continue;
            try {job.check();}
            catch(...){abortReason=std::current_exception();[task cancel];}
        }
        [session finishTasksAndInvalidate];
        if(stream->sampled)return;
        if(abortReason)std::rethrow_exception(abortReason);
        if(stream->failure)std::rethrow_exception(stream->failure);
    }
}
} // namespace flow
