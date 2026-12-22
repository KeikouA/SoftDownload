#include "app.hpp"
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
    std::ofstream out(std::string("build/native/")+name+".bmp",std::ios::binary);
    out.write((char*)&header,sizeof(header));out.write((char*)&h,sizeof(h));out.write((char*)bits,size);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);ReleaseDC(a.win,win);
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
    a.storePath=L"build\\native\\test-favorites-"+to_wstring(GetCurrentProcessId())+L".tsv";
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
    shot(a,"online");a.action(Custom);pump(a,100);shot(a,"custom");
    if(mode==L"capture"){a.close();return;}
    expect(a.hit(MAKELPARAM(a.px(800),a.px(680)))==Go,"start button position");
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
    a.action(Go);expect(!a.running()&&a.bad,"invalid url");
    a.action(Manual);expect(a.get(Cap)==L"0"&&a.get(Minutes)==L"0","manual");
    a.action(Manual);expect(a.get(Cap)==L"1"&&a.get(Minutes)==L"30","restore limits");
    a.put(Url,base+L"data");a.action(Go);pump(a,1200);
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
    a.action(Custom);a.put(Url,base+L"redirect");a.action(Go);waitIdle(a,3);
    expect(!a.bad && a.total==1500000,"redirect");
    a.put(Url,base+L"repeat");a.action(Go);waitIdle(a,5);
    expect(!a.bad && a.total==1500000 && a.elapsed>=1 && !a.retries,"clean EOF repeats");
    a.put(Url,base+L"html");a.action(Go);waitIdle(a,2);expect(a.bad&&a.total==0,"html");
    a.put(Url,base+L"stall");a.put(Minutes,L"0.1");a.action(Go);waitIdle(a,8);
    expect(!a.bad&&a.elapsed>=6 && a.elapsed<7,"deadline");
    a.put(Url,base+L"eof");a.action(Go);pump(a,330);a.action(Stop);waitIdle(a,2);
    expect(!a.bad && a.elapsed<2 && a.status==L"已停止","stop interrupts retry");
    a.put(Url,base+L"stall");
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
