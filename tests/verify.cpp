#include "ui/app.hpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>
using namespace flow;
void expect(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
void pump(App& a,int ms){
    double end=now()+ms*.001;
    while(now()<end){
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE))a.pump(m);
        MsgWaitForMultipleObjects(0,nullptr,FALSE,DWORD(std::clamp((end-now())*1000,1.,30.)),QS_ALLINPUT);
    }
}
void waitIdle(App& a,double maxSec){
    double end=now()+maxSec;
    while(a.busy() && now()<end)pump(a,40);
    expect(!a.busy(),"task timed out");
}
void shot(App& a,const char* name){
    RECT r;GetClientRect(a.win,&r);
    HDC win=GetDC(a.win),dc=CreateCompatibleDC(win);
    BITMAPINFO b{};auto& h=b.bmiHeader;h.biSize=sizeof(h);
    h.biWidth=r.right;h.biHeight=-r.bottom;h.biPlanes=1;h.biBitCount=32;
    void* bits=nullptr;auto bmp=CreateDIBSection(win,&b,DIB_RGB_COLORS,&bits,nullptr,0);
    HGDIOBJ old=SelectObject(dc,bmp);a.paint(dc);
    for(HWND child:a.inputs)if(IsWindowVisible(child)){
        RECT rect;GetWindowRect(child,&rect);POINT p{rect.left,rect.top};ScreenToClient(a.win,&p);
        int saved=SaveDC(dc);SetViewportOrgEx(dc,p.x,p.y,nullptr);
        SendMessageW(child,WM_PRINT,WPARAM(dc),PRF_CLIENT|PRF_NONCLIENT|PRF_ERASEBKGND);
        RestoreDC(dc,saved);
    }
    GdiFlush();
    DWORD size=r.right*r.bottom*4;
    BITMAPFILEHEADER header{0x4d42,54+size,0,0,54};
    std::ofstream out(std::string("build/tests/screenshots/")+name+".bmp",std::ios::binary);
    out.write((char*)&header,sizeof(header));out.write((char*)&h,sizeof(h));out.write((char*)bits,size);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);ReleaseDC(a.win,win);
}
static void verifyLinks(App& a,const Str& base){
    a.libraryPath=L"build\\tests\\links-"+to_wstring(GetCurrentProcessId())+L".dat";
    expect(GetFileAttributesW(a.libraryPath.c_str())==INVALID_FILE_ATTRIBUTES,"unique test file");
    auto create=[&](Str name){
        a.action(NewGroup);a.put(GroupName,name);a.action(AcceptGroup);
        expect(!a.editing && a.playlist().name==name && a.playlist().remember,"create group");
    };
    a.put(Url,base+L"data?temporary=1");a.action(AddLink);
    expect(GetFileAttributesW(a.libraryPath.c_str())==INVALID_FILE_ATTRIBUTES,"no implicit persistence");
    a.action(Import);a.put(Url,base+L"html\r\nnot a url");a.action(AddLink);
    expect(a.bad && a.playlist().links.size()==1,"atomic batch validation");
    a.action(CancelGroup);a.put(Url,base+L"draft");
    a.action(History);a.action(Custom);
    Nodes pending;Plan p;expect(a.prepareLinks(pending,p) && pending.size()==1 &&
        pending.front().url==base+L"data?temporary=1","draft not downloaded");
    create(L"example");
    a.action(Import);a.put(Url,base+L"repeat\r\n"+base+L"repeat2\r\n"+base+L"repeat3\r\n"+base+L"repeat\r\n");
    shot(a,"import");a.action(AddLink);
    expect(a.playlist().links.size()==3 && a.get(Url).empty(),"batch and deduplicate");
    a.action(Star);
    a.select(PlayMode,1);pump(a,100);shot(a,"playlist");
    SetFocus(a.win);a.focus=Row;
    a.navigate(false);expect(a.focus==Star && GetFocus()==a.win,"keyboard reaches favorite star");
    a.navigate(false);expect(a.focus==Remove && GetFocus()==a.win,"keyboard reaches remove action");
    a.focus=0;
    create(L"示例分组");
    a.put(Url,base+L"data?token=SECRET\r\n"+base+L"missing");a.action(AddLink);
    a.action(CheckLinks);waitIdle(a,4);
    expect(a.playlist().links[0].ms>0 && a.playlist().links[1].ms<0,"check and mark");
    a.action(StarLink);a.action(FilterLinks);expect(a.playlist().visible().size()==1,"filter favorites");
    a.action(FilterLinks);a.select(LinkChoice,1);a.action(RemoveLink);
    expect(a.playlist().links.size()==1 && a.playlist().links[0].favorite,"remove selected");
    a.action(Remember);
    auto saved=loadLibrary(a.libraryPath);
    expect(saved.size()==3 && saved[0].links.empty() && saved[1].links.size()==3 &&
        saved[1].mode==Rotation::Sequential && saved[1].name==L"example" && saved[2].links[0].favorite &&
        !saved[2].remember && saved[2].links[0].url==base+L"data?token=SECRET","group reload and favorites only");
    expect(saved[2].links[0].label(0,true).find(L"SECRET")==Str::npos,"query masked");
    a.action(RenameGroup);a.put(GroupName,L"example");a.action(AcceptGroup);
    expect(a.editing && a.bad,"duplicate group name");
    a.put(GroupName,L"示例收藏");a.action(AcceptGroup);
    expect(a.playlist().name==L"示例收藏" && a.playlist().links.size()==1,"rename retains entries");
    a.action(DeleteGroup);a.action(CancelGroup);expect(a.library.size()==3,"cancel delete");
    a.action(DeleteGroup);a.action(AcceptGroup);expect(loadLibrary(a.libraryPath).size()==2,"delete saved group");
    a.select(GroupChoice,0);expect(a.get(Url)==base+L"draft","draft isolation");
    a.select(GroupChoice,1);expect(a.get(Url).empty(),"no other group draft");
    a.put(Rate,L"100");a.put(Cap,L"0.0032");a.action(Go);auto job=a.down.job;
    expect(job && a.linkQueue.size()==3,"only selected group participates");
    a.select(GroupChoice,0);expect(a.currentGroup==1,"cannot change group while active");
    waitIdle(a,7);
    expect(!a.bad && a.total==3200000 && a.switched==3 && a.playlist().selected==0,"sequential A B C A and global cap");
    {
        std::lock_guard lock(job->guard);
        expect(job->bytes==3200000 && job->active==0,"counters across files");
    }
    a.select(PlayMode,2);a.put(Cap,L"0.0012");a.action(Go);waitIdle(a,4);
    expect(a.total==1200000 && a.switched==1 && a.playlist().selected!=0,"random excludes current");
    a.select(PlayMode,3);a.put(Seconds,L"0");a.action(Go);
    expect(a.bad && !a.running(),"invalid timed interval");
    a.put(Seconds,L"1");a.put(Rate,L"5");a.put(Cap,L"0.0015");a.action(Go);
    pump(a,1650);a.timer();
    expect(a.running() && a.switched>=1 && a.total>400000,"timed switch during response");
    a.action(Hide);waitIdle(a,5);a.restore();
    expect(!a.bad && a.total==1500000 && a.switched>=2 && a.elapsed>=2,"timed in tray");
    expect(loadLibrary(a.libraryPath)[1].seconds==L"1","interval saved");
    auto run=[&](Str path,Plan plan,double seconds=4){
        Job j({100,seconds,150000});
        Nodes ns={{{},L"A",base+path,0,Kind::Custom},{{},L"B",base+L"data",0,Kind::Custom}};
        transfer(j,ns,false,plan);
        if(path==L"deny" || path==L"busy"){
            expect(j.failed && !j.switches && !j.bytes,"rate limit stops entire group");
        }else{
            expect(!j.failed && j.bytes==150000 && j.switches==1 && j.active==1,"skip bad or timed-out source");
            if(path!=L"stall")expect(j.invalid[0],"mark bad link");
        }
    };
    for(auto path:{L"html",L"missing",L"short",L"deny",L"busy"})run(path,{Rotation::Sequential});
    run(L"stall",{Rotation::Timed,.45});
    a.library={Playlist{}};a.showGroup(0);
    a.put(Rate,L"5");a.put(Cap,L"1");a.put(Minutes,L"30");
    DeleteFileW(a.libraryPath.c_str());
    puts("PASS groups, batch, local encryption, favorites, all modes, time and traffic limits");
}
void run(Str port,Str mode){
    if(mode==L"metadata"){
        for(int n:{0,8,9}){
            Job j({100,15,0});
            try{printf("group %d: %zu\n",n,fetchCatalog(j,groups[n]).size());}
            catch(Error& e){fwprintf(stderr,L"%ls\n",e.text.c_str());throw;}
        }
        return;
    }
    if(mode==L"classic"){
        // Explicit live check; never run by the offline suite.
        for(auto n:classicNodes()){
            Job j({100,6,8192});
            probeNode(j,n,false,false);
            printf("%ls HTTP sample: %lld bytes, %d ms\n",n.key.c_str(),j.bytes.load(),n.ms);
            if(n.key==L"nj")continue;
            n.url=L"https"+n.url.substr(4);n.ms=0;
            Job compatible({100,6,8192});
            probeNode(compatible,n,false,true);
            printf("%ls HTTPS + optional HTTP: %lld bytes, %d ms, alternate=%d\n",n.key.c_str(),compatible.bytes.load(),n.ms,n.viaHttp);
        }
        return;
    }
    Str base=L"http://127.0.0.1:"+port+L"/";
    App a;expect(a.init(GetModuleHandleW(nullptr),false,true),"create window");
    expect(a.group==classicGroup && a.list().raw.size()==3,"offline classic defaults");
    shot(a,"classic");
    a.storePath=L"build\\tests\\test-favorites-"+to_wstring(GetCurrentProcessId())+L".tsv";
    expect(GetFileAttributesW(a.storePath.c_str())==INVALID_FILE_ATTRIBUTES,"clean test path");
    expect(loadFavorites(a.storePath).empty(),"no writes on startup");
    for(auto& item:a.list().raw)expect(validFavorite(item),"classic valid");
    a.action(Favorite);
    expect(a.favoriteSelected()&&loadFavorites(a.storePath).size()==1,"add favorite to persistent list");
    a.select(Server,2);a.action(Favorite);a.action(LocalSwitch);
    expect(a.group==favoriteGroup && a.list().raw.size()==2,"favorites shortcut");
    auto saved=loadFavorites(a.storePath);
    expect(saved[1].label.find(L"杜克")!=Str::npos && saved[1].url==classicNodes()[2].url,"favorite reload");
    shot(a,"saved");
    a.action(Favorite);a.action(Favorite);
    expect(a.list().raw.empty() && !a.canGo() && loadFavorites(a.storePath).empty(),"remove last favorite");
    a.action(LocalSwitch);
    expect(a.group==classicGroup && a.list().index==2,"return to classics");
    a.select(Provider,0);
    std::string data="id,active,country_code,province,city,operator,downloadUrl\n";
    for(int i=1;i<=57;i++)data+=std::to_string(i)+",1,CN,江苏,南京,电信,http://s"+std::to_string(i)+".speed.example.org:8080/download\n";
    auto& l=a.list();l.raw=parseCatalog(data,groups[0]);l.stamp=localTime(false);
    expect(l.raw.size()==57,"csv");a.redraw();pump(a,200);
    shot(a,"online");
    expect(a.hit(MAKELPARAM(a.px(930),a.px(710)))==Go,"start button position");
    a.action(Custom);pump(a,100);shot(a,"custom");
    if(mode==L"capture"){
        auto& g=a.playlist();g.name=L"example";g.mode=Rotation::Sequential;g.remember=true;
        for(int i=1;i<=7;i++)g.links.push_back({L"https://files.example.org/sample-0"+to_wstring(i)+L".bin",i==1||i==4});
        a.customHint();shot(a,"groups");
        a.action(NextPage);a.action(Row+1);expect(g.selected==5,"second page selects correct row");
        a.action(PrevPage);a.action(Row);g.mode=Rotation::Timed;a.put(Seconds,L"120");a.layout();shot(a,"timed");
        a.close();return;
    }
    expect(a.hit(MAKELPARAM(a.px(930),a.px(710)))==None,"empty group disables start");
    a.resize(144);pump(a,100);shot(a,"scaled");a.resize(96);pump(a,100);
    Config c;
    expect(!parseSettings(L"-1",L"0",L"1",c).empty() && parseSettings(L"0,1",L"0",L"0",c).empty(),"limits");
    expect(!parseUrl(L"file:///d:/data")&&!parseUrl(L"http://foo:test@server/"),"scheme and credentials");
    auto cdn=parseCatalog(R"({"cdn_sources":[{"region":"cn","name":"CDN","dl":"https://dl.test.com/file"},{"region":"global","name":"B","dl":"https://dl.site.com/file"}]})",groups[8]);
    expect(cdn.size()==1 && cdn[0].kind==Kind::Cdn,"json type");
    Nodes mixed=classicNodes();mixed.push_back(cdn[0]);
    saveFavorites(a.storePath,mixed);
    auto restored=loadFavorites(a.storePath);
    expect(restored.size()==4 && restored.back().kind==Kind::Cdn && restored[1].kind==Kind::Speed,"mixed favorites");
    mixed[0].url=L"http://127.0.0.1:8080/download?size=104857600";
    bool blocked=false;
    try{saveFavorites(a.storePath,mixed);}catch(const Error&){blocked=true;}
    expect(blocked && loadFavorites(a.storePath).size()==4,"invalid favorite does not overwrite good data");
    DeleteFileW(a.storePath.c_str());
    const Str plain=base+L"download?size=104857600",tls=L"https"+plain.substr(4);
    Node candidate{L"id",L"Test",tls};
    Job strict({100,6,8192});probeNode(strict,candidate,false,false);
    expect(strict.failed && !candidate.viaHttp && candidate.url==tls,"HTTPS failure stays strict by default");
    Node cdnTls=candidate;cdnTls.kind=Kind::Cdn;
    Job noDowngrade({100,6,8192});probeNode(noDowngrade,cdnTls,false,true);
    expect(noDowngrade.failed && !cdnTls.viaHttp,"CDN stays HTTPS");
    Job allowed({100,6,8192});probeNode(allowed,candidate,false,true);
    if(allowed.failed)fwprintf(stderr,L"%ls\n",allowed.result.c_str());
    expect(!allowed.failed && candidate.url==plain && candidate.viaHttp && allowed.bytes==8192,"HTTP compatible probe");
    Job noSwitch({100,6,8192});transfer(noSwitch,{{{},L"custom",tls,0,Kind::Custom}},false);
    expect(noSwitch.bytes==0,"custom does not fall back");
    Job local({10,5,100000});
    transfer(local,{{{},L"local",base+L"data",0,Kind::Custom}},true);
    expect(!local.failed && local.bytes==100000 && local.adapter==L"本机","direct on loopback");
    verifyLinks(a,base);
    a.action(Go);expect(!a.running()&&!a.canGo(),"empty playlist cannot run");
    a.action(Manual);expect(a.get(Cap)==L"0"&&a.get(Minutes)==L"0","manual");
    a.action(Manual);expect(a.get(Cap)==L"1"&&a.get(Minutes)==L"30","restore limits");
    a.action(Import);a.put(Url,base+L"data");a.action(AddLink);a.action(Go);pump(a,1200);
    expect(a.running() && a.total>350000 && a.total<1150000,"throughput");
    a.action(Fast+3);expect(a.down.job->settings().mbps==20,"quick change");
    a.action(Hide);expect(a.hidden&&!a.canvas.target,"tray");
    pump(a,1200);a.restore();expect(a.total>2200000&&!a.hidden,"continue when hidden");
    shot(a,"active");a.put(Cap,L"0.005");a.action(Go);waitIdle(a,4);
    expect(a.total==5000000&&!a.bad,"live cap");
    a.action(Manual);a.action(Go);pump(a,300);a.action(Stop);waitIdle(a,2);
    expect(a.status==L"已停止","stop manual");
    a.action(Online);
    pump(a,50);a.dropdown(Server);
    expect(a.popup && SendMessageW(a.popup,LB_GETCOUNT,0,0)==57,"server dropdown");
    SendMessageW(a.popup,LB_SETCURSEL,4,0);SendMessageW(a.popup,WM_KEYDOWN,VK_RETURN,0);pump(a,50);
    expect(!a.popup && l.index==4,"dropdown selection");l.index=0;
    // Deliver deterministic refresh results through the same UI-thread handoff.
    auto refreshResult=[&](Nodes fresh){
        l.pending=std::move(fresh);l.fetch.job=std::make_shared<Job>();l.fetch.job->done=true;
        a.fetchDone(0);
    };
    auto reordered=l.raw;std::swap(reordered[0],reordered[2]);refreshResult(reordered);
    expect(l.index==2 && l.nodes()[2].key==L"1","reorder by stable key");
    l.good={l.raw[2]};l.checked=true;l.index=0;refreshResult(reordered);
    expect(l.checked && l.good.size()==1,"same list retains samples");
    refreshResult({});
    expect(!l.error.empty()&&l.checked&&l.raw.size()==57&&l.due-now()>898,"outage preserves cache");
    reordered.pop_back();refreshResult(reordered);
    expect(!l.checked && l.index==2 && l.raw.size()==56,"changed list discards samples");
    a.select(Provider,1);a.select(Category,1);expect(a.group==9,"category");
    a.select(Provider,0);expect(a.group==0&&a.last[1]==9,"group restore");
    l.raw={{L"tls",L"江苏 南京  ·  电信",tls}};l.index=0;
    a.action(Compat);expect(a.compat,"opt in");
    a.action(Probe);waitIdle(a,8);
    expect(l.good.size()==1 && l.good[0].viaHttp && l.raw[0].url==tls,"compatible result isolated from original");
    a.put(Cap,L"0.0001");a.action(Go);waitIdle(a,3);
    expect(!a.bad && a.total==100000,"download uses working HTTP result");
    a.action(Compat);expect(!l.checked && l.nodes()[0].url==tls,"opt out resets sample");
    a.put(Cap,L"0");
    l.raw.clear();
    for(auto path:{L"slow",L"html",L"data",L"deny",L"short",L"data2",L"data3"})
        l.raw.push_back({path,path,base+path});
    a.action(Probe);expect(a.launched==6,"concurrency");waitIdle(a,6);
    expect(l.checked&&l.good.size()==4&&l.good.back().key==L"slow"&&l.index==0,"filter and sort");
    a.action(Probe);a.action(Probe);waitIdle(a,2);expect(l.good.size()==4,"cancel retains");
    a.action(Direct);a.action(Direct);expect(!l.checked && l.nodes().size()==7,"route reset");
    l.raw={{L"bad",L"bad",base+L"deny"}};a.action(Probe);waitIdle(a,3);
    expect(!a.canGo()&&l.nodes().empty(),"no good nodes");l.reset();
    a.action(Fallback);a.put(Cap,L"0.0015");a.action(Go);waitIdle(a,3);
    expect(a.bad && !a.retries && !a.switched && a.note.find(L"429")!=Str::npos,"HTTP 429");
    l.raw={{L"ok",L"ok",base+L"data"},{L"eof",L"eof",base+L"eof"}};
    l.index=1;a.action(Go);pump(a,800);
    expect(a.running()&&a.total==131072&&!a.retry.empty(),"early close");
    a.action(Go);waitIdle(a,22);
    expect(!a.bad&&a.retries==3&&a.switched==1&&l.index==0&&a.total==1500000,"failover");
    a.action(Custom);a.put(Url,base+L"redirect");a.action(AddLink);a.action(Go);waitIdle(a,3);
    expect(!a.bad && a.total==1500000,"redirect");
    a.put(Url,base+L"repeat");a.action(AddLink);a.action(Go);waitIdle(a,5);
    expect(!a.bad && a.total==1500000 && a.elapsed>=1 && !a.retries,"clean EOF repeats");
    a.put(Url,base+L"html");a.action(AddLink);a.action(Go);waitIdle(a,2);expect(a.bad&&a.total==0,"html");
    a.put(Url,base+L"stall");a.action(AddLink);a.put(Minutes,L"0.1");a.action(Go);waitIdle(a,8);
    expect(!a.bad&&a.elapsed>=6 && a.elapsed<7,"deadline");
    a.put(Url,base+L"eof");a.action(AddLink);a.action(Go);pump(a,330);a.action(Stop);waitIdle(a,2);
    expect(!a.bad && a.elapsed<2 && a.status==L"已停止","stop interrupts retry");
    a.put(Url,base+L"stall");a.action(AddLink);
    a.action(History);for(int i=0;i<100;i++)a.record(to_wstring(i));
    expect(SendMessageW(a.field(Log),LB_GETCOUNT,0,0)==80,"history");
    a.action(ResetLog);expect(!SendMessageW(a.field(Log),LB_GETCOUNT,0,0),"clear");
    a.action(Custom);a.action(Go);pump(a,200);auto j=a.down.job;
    a.close();a.down.join();expect(j->done&&j->elapsed<2,"close on stall");
    puts("PASS native UI, catalog, probes, failover, limits, tray and cancellation");
}
int wmain(int argc,wchar_t** argv){
    WSADATA ws;WSAStartup(MAKEWORD(2,2),&ws);CoInitialize(nullptr);
    int rc=0;
    try{run(argv[1],argc>2?argv[2]:L"test");}
    catch(std::exception& e){fprintf(stderr,"FAIL: %s\n",e.what());rc=1;}
    catch(Error&){fprintf(stderr,"FAIL: data source\n");rc=1;}
    CoUninitialize();WSACleanup();return rc;
}
