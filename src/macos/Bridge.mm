#import "Bridge.h"
#import "Strings.hpp"
#include <dispatch/dispatch.h>
using namespace flow;

@implementation SDItem
@end
@implementation SDResult
- (instancetype)init {
    if((self=[super init])){_items=@[];_message=@"";}
    return self;
}
@end

static NSArray<SDItem *> *convert(const Nodes& list) {
    NSMutableArray *result=[NSMutableArray arrayWithCapacity:list.size()];
    for(const auto& node:list){
        SDItem *item=[SDItem new];
        item.label=native(node.label);item.address=native(node.url);
        item.kind=NSInteger(node.kind);item.latency=node.ms;
        [result addObject:item];
    }
    return result;
}
static Nodes targets(NSArray<SDItem *> *items) {
    Nodes result;
    for(SDItem *item in items){
        auto url=flow::fromNSString(item.address);
        result.push_back({url,flow::fromNSString(item.label),url,0,Kind(item.kind)});
    }
    return result;
}
NSArray<NSString *> *SDCategories() {
    NSMutableArray *result=[NSMutableArray array];
    for(const auto& g:groups)
        [result addObject:native(*g.file?g.repo()+L"  ·  "+g.name:Str(g.name))];
    return result;
}
NSArray<SDItem *> *SDClassic() {return convert(classicNodes());}
SDResult *SDImport(NSString *text) {
    SDResult *result=[SDResult new];
    try {
        Playlist list;
        list.add(flow::fromNSString(text));
        Nodes nodes;
        for(const auto& entry:list.links){
            auto ep=parseUrl(entry.url);
            auto path=ep->path.substr(0,ep->path.find(L'?'));
            if(path.size()>40)path=L"/…"+path.substr(path.size()-36);
            nodes.push_back({{},ep->host+path,entry.url,0,Kind::Custom});
        }
        result.items=convert(nodes);
    }catch(const Error& error){result.message=native(error.text);}
    return result;
}

// Worker results are read on the main thread only after the release/acquire
// handoff. During a task the UI polls atomic counters and locked snapshots.
@implementation SDWork {
@public
    std::shared_ptr<Job> job;
    std::atomic<bool> ready;
    std::atomic<int> progress;
    std::mutex slotsLock;
    std::vector<std::shared_ptr<Job>> slots;
    SDResult *output;
}
- (instancetype)init {
    if((self=[super init])){
        ready=false;progress=0;output=[SDResult new];job=std::make_shared<Job>();
    }
    return self;
}
- (BOOL)finished {return ready.load();}
- (long long)received {return job->bytes.load();}
- (double)elapsed {return ready.load()?job->elapsed:now()-job->start;}
- (NSInteger)activeIndex {return job->active.load();}
- (NSInteger)completed {return progress.load();}
- (NSString *)statusText {
    std::lock_guard lock(job->guard);return native(job->retryText);
}
- (NSArray<NSString *> *)events {
    NSMutableArray *result=[NSMutableArray array];
    std::lock_guard lock(job->guard);
    for(const auto& message:job->log)[result addObject:native(message)];
    return result;
}
- (SDResult *)result {return ready.load()?output:[SDResult new];}
- (void)cancel {
    job->stop();
    std::lock_guard lock(slotsLock);
    for(auto& slot:slots)slot->stop();
}
@end

static void launch(SDWork *work,void (^action)(void)) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        @autoreleasepool {
            try{action();}
            catch(const Error& e){work->output.message=native(e.text);}
            catch(const Stopped& e){work->output.message=native(e.reason);}
            catch(...){work->output.message=@"操作未完成。";}
            work->ready=true;
        }
    });
}
SDWork *SDFetch(NSInteger index) {
    SDWork *work=[SDWork new];
    work->job=std::make_shared<Job>(Config{100,15,0});
    launch(work,^{
        if(index<0 || index>=classicGroup)throw Error{L"无效分类。"};
        work->output.items=convert(fetchCatalog(*work->job,groups[index]));
    });
    return work;
}
SDWork *SDProbe(NSArray<SDItem *> *items,BOOL compatibility) {
    SDWork *work=[SDWork new];
    launch(work,^{
        auto nodes=targets(items);
        if(nodes.empty() || nodes.size()>maxLinks)throw Error{L"请先添加或选择地址。"};
        std::atomic<size_t> cursor{0};
        auto process=[&]{
            for(;;){
                size_t index=cursor++;
                if(index>=nodes.size())break;
                @autoreleasepool {
                    auto test=std::make_shared<Job>(Config{100,6,8192});
                    {
                        std::lock_guard lock(work->slotsLock);
                        if(work->job->stopped())break;
                        work->slots.push_back(test);
                    }
                    probeNode(*test,nodes[index],false,compatibility);
                    if(test->failed)nodes[index].ms=-1;
                    work->progress++;
                    std::lock_guard lock(work->slotsLock);
                    std::erase(work->slots,test);
                }
            }
        };
        std::vector<std::thread> threads;
        try {
            for(size_t i=1;i<std::min(size_t(6),nodes.size());++i)threads.emplace_back(process);
        }catch(...){ /* The current worker can finish the queue. */ }
        process();
        for(auto& t:threads)t.join();
        work->job->check();
        if(nodes.front().kind!=Kind::Custom){
            std::erase_if(nodes,[](const auto& n){return n.ms<=0;});
            orderByTime(nodes);
        }
        work->output.items=convert(nodes);
    });
    return work;
}

NSString *SDValidate(NSString *rate,NSString *minutes,NSString *cap) {
    Config c;return native(parseSettings(flow::fromNSString(rate),flow::fromNSString(minutes),flow::fromNSString(cap),c));
}
void SDChange(SDWork *work,NSString *rate,NSString *minutes,NSString *cap) {
    Config c;
    if(parseSettings(flow::fromNSString(rate),flow::fromNSString(minutes),flow::fromNSString(cap),c).empty())work->job->update(c);
}
SDWork *SDStart(NSArray<SDItem *> *items,NSInteger mode,NSInteger interval,
                NSString *rate,NSString *minutes,NSString *cap) {
    SDWork *work=[SDWork new];
    Config config;
    auto problem=parseSettings(flow::fromNSString(rate),flow::fromNSString(minutes),flow::fromNSString(cap),config);
    if(!problem.empty() || mode<0 || mode>3 || (mode==3 && (interval<1 || interval>86400))){
        work->output.message=problem.empty()?@"轮换间隔应为 1 至 86400 秒。":native(problem);
        work->ready=true;
        return work;
    }
    work->job=std::make_shared<Job>(config);
    launch(work,^{
        auto nodes=targets(items);
        transfer(*work->job,nodes,false,{Rotation(mode),double(interval)});
        for(size_t i=0;i<std::min(nodes.size(),maxLinks);++i)
            if(work->job->invalid[i])nodes[i].ms=-1;
        work->output.items=convert(nodes);
        work->output.message=native(work->job->result);
    });
    return work;
}
