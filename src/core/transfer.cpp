#include "transport.hpp"
#include <random>

namespace flow {
void Job::check() const {
    if(stopped()) throw Stopped{L"已手动停止"};
    Config c=settings();
    if(c.cap && bytes.load()>=c.cap) throw Stopped{L"已达到流量上限"};
    if(c.seconds && now()-start>=c.seconds) throw Stopped{L"已达到运行时长"};
    if(rotateAt>0 && now()>=rotateAt)throw Rotate{};
}
void validateResponse(Kind kind,int code,long long length,const Str& type,bool retryAfter) {
    if(code==429 || (code==503 && retryAfter))
        throw Error{L"服务器限制请求频率（HTTP "+to_wstring(code)+L"），已停止。"};
    if(kind==Kind::Custom && (code==404 || code==410))
        throw Error{L"文件不可用（HTTP "+to_wstring(code)+L"）",false,false,true};
    if(code!=200)throw Error{L"服务器返回 HTTP "+to_wstring(code)+L"，已停止。"};
    if(kind==Kind::Speed && (length!=104857600 || !type.starts_with(L"application/octet-stream")))
        throw Error{L"测速响应与预期不符。"};
    if(type.find(L"text/html")!=Str::npos || type.find(L"application/xhtml")!=Str::npos)
        throw Error{L"收到网页，请换用文件直链。",false,false,true};
    if(kind==Kind::Custom && length>=0 && length<1000000)throw Error{L"文件小于 1 MB，请更换文件。",false,false,true};
    if(kind==Kind::Cdn && ((length>=0 && length<1000000) || type.starts_with(L"text/") ||
        type.find(L"json")!=Str::npos || type.find(L"xml")!=Str::npos))throw Error{L"CDN 文件太小或格式不符。"};
    if(kind==Kind::Catalog && length>static_cast<long long>(maxMetadata))throw Error{L"节点列表过大。"};
}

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
    std::minstd_rand rng(unsigned(Clock::now().time_since_epoch().count()));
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
