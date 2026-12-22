#include "app.hpp"
#include <windowsx.h>

namespace flow {
Str App::get(int id){
    HWND h=field(id);Str text(GetWindowTextLengthW(h)+1,L'\0');
    text.resize(GetWindowTextW(h,text.data(),int(text.size())));return text;
}
void App::record(Str text){
    auto h=field(Log);
    if(SendMessageW(h,LB_GETCOUNT,0,0)>=80)SendMessageW(h,LB_DELETESTRING,79,0);
    Str entry=localTime()+L"     "+text;
    SendMessageW(h,LB_INSERTSTRING,0,LPARAM(entry.c_str()));
    SendMessageW(h,LB_SETTOPINDEX,0,0);
}
void App::setTab(int id){
    if(id!=History && busy() && id!=mode)return;
    if(id!=Custom)editing=0;
    tab=id;
    if(tab!=History)mode=tab;
    if(!busy() && status==L"待机"){
        if(tab==Custom && !editing)customHint();
        if(tab==Online)groupHint();
    }
    layout();redraw();
    if(tab==Custom && !busy() && editing==Import)SetFocus(field(Url));
    if(tab==Online && !busy() && online && !local() && list().due<=now())refresh();
}
void App::groupHint(){
    if(!list().error.empty())say(list().error,true);
    else if(group==classicGroup)say(L"三个经典节点使用 HTTP 明文传输。点击「收藏」可保存当前节点。");
    else if(group==favoriteGroup)say(list().raw.empty()?L"还没有收藏。选择经典节点或在线节点后，点击「收藏」。":L"收藏保留实际选择的协议和地址，重新检测可更新可用性。");
    else say(L"检测后只显示可用节点。耗时包含连接和读取 8 KiB 样本的时间。");
}
bool App::favoriteSelected(){
    if(list().nodes().empty())return false;
    if(group==favoriteGroup)return true;
    auto& url=list().nodes()[list().index].url;
    auto& saved=lists[favoriteGroup].raw;
    return std::any_of(saved.begin(),saved.end(),[&](auto& n){return n.url==url;});
}
void App::toggleFavorite(){
    auto& fav=lists[favoriteGroup];
    if(busy() || list().fetch.job || list().nodes().empty())return;
    if(!fav.error.empty()){say(fav.error,true);return;}
    Node node=list().nodes()[list().index];
    Nodes next=fav.raw;
    // A compatibility sample can change the displayed URL, but removal uses the saved key.
    Str key=group==favoriteGroup?node.key:node.url;
    auto it=std::find_if(next.begin(),next.end(),[&](auto& n){return n.key==key;});
    bool remove=it!=next.end();
    if(remove)next.erase(it);
    else{
        if(next.size()>=maxFavorites){say(L"最多可收藏 128 个节点。",true);return;}
        node.key=node.url;node.ms=0;node.viaHttp=false;
        next.push_back(node);
    }
    try{saveFavorites(storePath,next);}
    catch(const Error& e){say(e.text,true);return;}
    Str old=fav.nodes().empty()?L"":fav.nodes()[fav.index].key;
    fav.raw=std::move(next);
    if(remove){
        std::erase_if(fav.good,[&](auto& n){return n.key==key;});
        if(fav.raw.empty())fav.reset();
    }else fav.reset();
    auto& visible=fav.nodes();
    fav.index=visible.empty()?0:std::min(fav.index,visible.size()-1);
    for(size_t i=0;i<visible.size();i++)if(visible[i].key==old)fav.index=i;
    say((remove?L"已取消收藏 · ":L"已收藏 · ")+node.label+L"  ·  "+node.protocol());
    record(note);
}
void App::refresh(){
    if(local()){
        if(!busy()){list().reset();groupHint();}
        return;
    }
    auto& l=list();if(busy() || l.fetch.job)return;
    say(L"正在从 "+groups[group].source()+L" 更新节点…");
    l.fetch.start({100,15,0},[&l,i=group](Job& j){
        try{l.pending=fetchCatalog(j,groups[i]);}
        catch(const Error& e){j.result=e.text;}
        catch(...){j.result=L"无法读取列表。";}
        j.done=true;
    });
    timer();
}
void App::fetchDone(int i){
    auto& l=lists[i];
    auto j=l.fetch.job;if(!j || !j->done)return;
    l.fetch.join();
    bool show=group==i && mode==Online && !busy();
    if(l.pending.empty()){
        l.due=now()+900;
        l.error=groups[i].repo()+L" 更新失败。"+j->result+(l.raw.empty()?L" 可切换数据源或使用自定义直链。":L" 已保留原列表。");
        record(l.error);if(show)say(l.error,true);
    }else{
        bool same=std::equal(l.pending.begin(),l.pending.end(),l.raw.begin(),l.raw.end(),
            [](auto& a,auto& b){return a.url==b.url && a.label==b.label && a.key==b.key;});
        if(!same){
            Str old=l.nodes().empty()?L"":l.nodes()[l.index].key;
            l.reset();l.raw=std::move(l.pending);
            for(size_t k=0;k<l.raw.size();k++)if(l.raw[k].key==old)l.index=k;
        }
        l.pending.clear();l.error.clear();l.due=now()+86400;l.stamp=localTime(false);
        record(groups[i].source()+L" 已更新，共 "+to_wstring(l.raw.size())+L" 个节点");
        if(show)say(L"检测后仅显示可用节点，耗时包含连接和读取 8 KiB 样本的时间。");
    }
    if(show)redraw();
}
void App::probeTick(){
    auto& l=list();
    for(auto& slot:slots){
        auto j=slot.work.job;
        if(j && j->done){
            slot.work.join();completed++;
            if(!j->failed && j->sampleMs){
                if(slot.node.viaHttp)record(L"HTTP 兼容检测成功 · "+slot.node.label);
                passed.push_back(slot.node);
            }else if(!cancelling)record(L"检测失败 · "+slot.node.label+L" · "+j->result);
            redraw();
        }
        if(slot.work.job || cancelling || launched>=l.raw.size())continue;
        slot.node=l.raw[launched++];
        slot.work.start({100,6,8192},[&n=slot.node,d=direct,allow=compat](Job& p){
            probeNode(p,n,d,allow);
        });
    }
    if(completed!=launched || (!cancelling && launched<l.raw.size()))return;
    probing=false;
    if(cancelling){cancelling=false;say(L"已取消检测，保留之前的列表。");}
    else{
        orderByTime(passed);
        // An explicit HTTP entry may be the same endpoint as a successful compatibility sample.
        l.good.clear();
        int alternate=0;
        for(auto& n:passed){
            if(std::any_of(l.good.begin(),l.good.end(),[&](auto& old){return old.url==n.url;}))continue;
            alternate+=n.viaHttp;l.good.push_back(std::move(n));
        }
        passed.clear();l.checked=true;l.index=0;
        say(l.good.empty()?L"没有可用节点。可重新检测、切换分类或使用自定义直链。":
            L"检测完成，"+to_wstring(l.good.size())+L" 个可用节点，已选中耗时最短的节点。"+(alternate?L"其中 "+to_wstring(alternate)+L" 个使用 HTTP 兼容地址。":Str{}),l.good.empty());
    }
    record(note);if(hidden)tray(NIM_MODIFY,note);
}
void App::go(){
    if(!canGo())return;
    Config c;Str err=config(c);
    if(!err.empty()){say(err,true);if(hidden)tray(NIM_MODIFY,err);return;}
    if(running()){
        applied=c;down.job->update(c);
        say(L"设置已应用，计时与累计流量保持不变。");
        record(L"修改设置 · "+number(c.mbps,4)+L" Mbps · "+c.mode());return;
    }
    Nodes targets;
    Str name;
    Plan plan;
    if(mode==Custom){
        if(!prepareLinks(targets,plan)){
            if(hidden)tray(NIM_MODIFY,note);
            else if(tab==Custom && playlist().links.empty())action(Import);
            return;
        }
        name=Str(playModes[int(plan.mode)])+L" · "+targets.front().label;
    }else{
        auto& ns=list().nodes();initial=list().index;name=ns[initial].display();
        for(size_t k=0;k<(fallback?ns.size():1);k++)targets.push_back(ns[(initial+k)%ns.size()]);
    }
    applied=c;total=previous=retries=switched=0;elapsed=speed=0;points={{0,0}};
    status=L"下载中";adapter.clear();retry.clear();stopping=false;
    down.start(c,[targets=std::move(targets),d=direct,plan](Job& j){transfer(j,targets,d,plan);});
    tickAt=down.job->start;
    say(L"正在下载 · "+name+L"   修改参数后点击「应用修改」。");
    record(L"开始下载 · "+name+L" · "+number(c.mbps,4)+L" Mbps · "+c.mode());
    layout();timer();
}
void App::downloadTick(){
    auto j=down.job;
    bool done=j->done.load();
    double t=now();elapsed=done?j->elapsed:t-j->start;
    total=j->bytes.load();retries=j->retries;
    bool sample=t-tickAt>=.45 || done;
    if(sample){
        speed=(total-previous)*.000008/std::max(.001,t-tickAt);
        previous=total;tickAt=t;
        points.emplace_back(elapsed,speed);
        while(points.size()>1 && points[1].first<elapsed-60)points.pop_front();
    }
    Str oldRetry=retry,oldAdapter=adapter;
    std::deque<Str> entries;
    {std::lock_guard lk(j->guard);entries.swap(j->log);retry=j->retryText;adapter=j->adapter;}
    for(auto& entry:entries)record(entry);
    if(mode==Custom){
        auto& group=playlist();
        for(size_t i=0;i<linkQueue.size();++i){
            if(j->invalid[i] && group.links[linkQueue[i]].ms>=0){
                group.links[linkQueue[i]].ms=-1;redraw();
            }
        }
        const int changes=j->switches.load();
        if(switched!=changes){
            switched=changes;group.selected=linkQueue[j->active.load()];revealSelection();
            say(L"正在下载 · "+Str(playModes[int(group.mode)])+L" · "+group.links[group.selected].label(group.selected));
        }
    }
    if(switched!=j->switches.load() && mode==Online){
        switched=j->switches;list().index=(initial+switched)%list().nodes().size();
        say(L"已切换至 "+list().nodes()[list().index].display());
    }
    if(done){
        down.join();stopping=false;speed=0;retry.clear();
        status=j->failed?L"出错":j->result.find(L"手动")!=Str::npos?L"已停止":L"已完成";
        say(j->result+L"   已接收 "+sizeText(total)+L" · 用时 "+timeText(floor(elapsed)),j->failed);
        record(note);layout();if(hidden)tray(NIM_MODIFY,note);
    }
    if(oldRetry!=retry || oldAdapter!=adapter)redraw();
    if(!hidden && !dirty && sample){
        RECT top{0,0,px(1040),px(188)};
        InvalidateRect(win,&top,FALSE);
    }
}
void App::timer(){
    if(exiting)return;
    bool loading=false;
    for(int i=0;i<int(std::size(groups));i++){
        fetchDone(i);if(lists[i].fetch.job)loading=true;
    }
    if(probing){if(mode==Custom)checkLinkTick();else probeTick();}
    if(running())downloadTick();
    if(online && !local() && !busy() && mode==Online && !list().fetch.job && now()>=list().due){refresh();return;}
    static double notifyAt=0;
    if(hidden && now()>=notifyAt){tray();notifyAt=now()+1;}
    int delay=probing?100:loading?200:running()?(hidden?1000:250):5000;
    if(delay!=interval)SetTimer(win,1,interval=delay,nullptr);
}
void App::select(int id,int index){
    if(index<0 || busy())return;
    if(id==GroupChoice){
        int extra=index-int(library.size());
        if(extra<0)showGroup(index);
        else if(extra<=2)editGroup(extra==0?NewGroup:extra==1?RenameGroup:DeleteGroup);
        return;
    }
    if(id==PlayMode && index<int(std::size(playModes))){
        auto next=library;next[currentGroup].mode=Rotation(index);
        if(saveLibraryChange(std::move(next),playlist().remember)){
            layout();
            constexpr const wchar_t* help[]={L"固定下载当前选中的直链，文件读完后重新请求。",L"从选中项开始，每读完一个文件按本组顺序换到下一条。",L"读完后随机选择本组另一条可用直链。",L"按指定秒数切换到下一条，文件提前读完会重复读取至切换时间。"};
            say(help[index]);
        }
        return;
    }
    if(id==LinkChoice){
        auto ids=playlist().visible();
        if(size_t(index)<ids.size()){
            playlist().selected=ids[index];
            say(playlist().links[ids[index]].label(ids[index],true));
        }
        return;
    }
    if(id==Server){
        if(size_t(index)<list().nodes().size()){
            list().index=index;
            const Node& n=list().nodes()[index];
            auto ep=parseUrl(n.url);
            if(ep)say(n.display()+L"   ·   "+ep->host+L":"+to_wstring(ep->port));
        }
        redraw();return;
    }
    if(id==Provider && index<int(std::size(last)))switchGroup(last[index]);
    if(id==Category && index+firstGroup[providerOf(group)]<firstGroup[providerOf(group)+1])
        switchGroup(firstGroup[providerOf(group)]+index);
}
void App::switchGroup(int n){
    if(busy() || group==n || n<0 || n>=int(std::size(groups)))return;
    group=n;last[providerOf(n)]=n;
    if(list().fetch.job)say(L"正在从 "+groups[group].source()+L" 更新节点…");
    else if(!local() && online && list().due<=now())refresh();
    else groupHint();
    redraw();
}
void App::action(int id){
    if(id>=Row && id<Remove+int(perPage)){
        if(busy() || tab!=Custom || editing)return;
        auto ids=playlist().visible();
        size_t pos=page*perPage+(id%10);
        if(pos>=ids.size())return;
        playlist().selected=ids[pos];
        if(id>=Remove)linkAction(RemoveLink);
        else if(id>=Star)linkAction(StarLink);
        else select(LinkChoice,int(pos));
        return;
    }
    if(id>=Fast && id<Fast+6){
        int r=rates[id-Fast];put(Rate,to_wstring(r));
        if(running() && !stopping){applied.mbps=r;down.job->update(applied);record(L"即时限速 · "+to_wstring(r)+L" Mbps");}
        redraw();return;
    }
    switch(id){
    case Online:case Custom:case History:setTab(id);break;
    case Provider:case Category:case Server:case PlayMode:case LinkChoice:case GroupChoice:dropdown(id);break;
    case NewGroup:case RenameGroup:case DeleteGroup:case AcceptGroup:case CancelGroup:editGroup(id);break;
    case Import:
        if(!busy()){
            editing=Import;layout();SetFocus(field(Url));
            say(L"每行填写一条获准重复下载的大文件地址，按 Ctrl + Enter 添加。");
        }
        break;
    case PrevPage:if(page>0)--page;break;
    case NextPage:if((page+1)*perPage<playlist().visible().size())++page;break;
    case AddLink:case RemoveLink:case StarLink:case FilterLinks:case Remember:case CheckLinks:linkAction(id);break;
    case Direct:
        if(busy())break;
        direct=!direct;adapter.clear();
        for(auto& l:lists)if(l.checked)l.reset();
        for(auto& g:library)for(auto& n:g.links)n.ms=0;
        say(direct?L"仅物理网卡已开启，将跳过系统代理并检查连接网卡。":L"已恢复跟随系统分流。");break;
    case Fallback:if(!busy())fallback=!fallback;break;
    case Refresh:refresh();break;
    case Favorite:toggleFavorite();break;
    case LocalSwitch:switchGroup(group==favoriteGroup?classicGroup:favoriteGroup);break;
    case Compat:
        if(!busy()){
            compat=!compat;
            for(int i=0;i<int(std::size(groups));i++){
                auto& l=lists[i];
                if(l.checked && std::any_of(l.raw.begin(),l.raw.end(),[](auto& n){
                    return n.kind==Kind::Speed && n.protocol()==L"HTTPS";
                }))l.reset();
            }
            say(compat?L"检测测速网节点时，HTTPS 连接失败后会另测同一服务器的 HTTP 明文地址。":L"已关闭 HTTP 兼容检测。已收藏的 HTTP 地址仍可使用。");
        }
        break;
    case Probe:
        if(running()||list().fetch.job||list().raw.empty())break;
        if(probing){
            for(auto& s:slots)s.work.stop();
            cancelling=true;say(L"正在取消检测…");
        }else{
            launched=completed=0;passed.clear();probing=true;
            say(L"正在并发检测当前分类，每个节点最多读取 8 KiB…");
        }
        timer();break;
    case Link:{
        if(local())break;
        auto url=L"https://github.com/"+groups[group].repo();
        ShellExecuteW(win,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL);break;
    }
    case Paste:case Clear:
        if(!busy()){
            HWND h=field(Url);SetFocus(h);
            if(id==Clear)put(Url,L"");
            else {
                Str text=trim(get(Url));
                SendMessageW(h,EM_SETSEL,0,-1);
                SendMessageW(h,WM_PASTE,0,0);
                Str extra=trim(get(Url));
                if(!text.empty() && extra!=text)put(Url,text+L"\r\n"+extra);
            }
        }
        break;
    case Manual:{
        Config c;
        if(parseSettings(L"1",get(Minutes),get(Cap),c).empty()&&!c.seconds&&!c.cap){
            put(Minutes,savedMin);put(Cap,savedCap);
        }else{
            savedMin=get(Minutes);savedCap=get(Cap);put(Minutes,L"0");put(Cap,L"0");
        }
        break;
    }
    case ResetLog:SendMessageW(field(Log),LB_RESETCONTENT,0,0);break;
    case Go:go();break;
    case Stop:if(running()){stopping=true;down.stop();say(L"正在停止…");}break;
    case Hide:minimize();break;
    case Restore:restore();break;
    case Quit:PostMessageW(win,WM_CLOSE,0,0);break;
    }
    redraw();
}

constexpr UINT trayMsg=WM_APP+1,restoreMsg=WM_APP+2,popupMsg=WM_APP+3;
static LRESULT CALLBACK listProc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    auto* app=reinterpret_cast<App*>(data);
    auto close=[&](bool accept){PostMessageW(app->win,popupMsg,accept,LPARAM(h));};
    if(msg==WM_KILLFOCUS)close(false);
    if(msg==WM_KEYDOWN && (wp==VK_RETURN||wp==VK_ESCAPE||wp==VK_TAB)){close(wp==VK_RETURN);return 0;}
    auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_LBUTTONUP && HIWORD(SendMessageW(h,LB_ITEMFROMPOINT,0,lp))==0)close(true);
    return result;
}
void App::popupClose(bool accept){
    if(!popup)return;
    HWND h=popup;popup=nullptr;
    int id=drop;drop=0;
    int item=int(SendMessageW(h,LB_GETCURSEL,0,0));
    DestroyWindow(h);if(accept){SetFocus(win);select(id,item);}
    redraw();
}
void App::dropdown(int id){
    if(popup||busy())return;
    auto a=std::find_if(hits.begin(),hits.end(),[&](Hit b){return b.id==id;});
    if(a==hits.end())return;
    std::vector<Str> items;int sel=0;
    if(id==GroupChoice){
        for(auto& g:library)items.push_back(g.name+L"  ·  "+to_wstring(g.links.size())+L" 条");
        items.push_back(L"＋  新建分组…");items.push_back(L"修改当前组名称…");items.push_back(L"删除当前分组…");
        sel=int(currentGroup);
    }else if(id==PlayMode){
        items.assign(std::begin(playModes),std::end(playModes));sel=int(playlist().mode);
    }else if(id==LinkChoice){
        for(auto idx:playlist().visible()){
            if(idx==playlist().selected)sel=int(items.size());
            items.push_back(playlist().links[idx].label(idx,true));
        }
    }else if(id==Provider){items.assign(std::begin(providers),std::end(providers));sel=providerOf(group);}
    else if(id==Category){
        int base=firstGroup[providerOf(group)];sel=group-base;
        for(int i=base;i<firstGroup[providerOf(group)+1];i++)items.emplace_back(groups[i].name);
    }else{
        for(auto& n:list().nodes())items.push_back(n.display());
        sel=int(list().index);
    }
    if(items.empty())return;
    int row=px(29),height=row*std::min(10,int(items.size()))+2;
    POINT p{px(a->x),px(a->y+a->h+2)};ClientToScreen(win,&p);
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&mi);
    if(p.y+height>mi.rcWork.bottom)p.y-=height+px(a->h+4);
    popup=CreateWindowExW(WS_EX_TOOLWINDOW,L"LISTBOX",L"",WS_POPUP|WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,
        p.x,p.y,px(id==Server||id==LinkChoice?560:id==GroupChoice?338:a->w),height,win,nullptr,instance,nullptr);
    if(!popup)return;
    drop=id;SetWindowSubclass(popup,listProc,1,DWORD_PTR(this));
    SendMessageW(popup,WM_SETFONT,WPARAM(small),0);
    SendMessageW(popup,LB_SETITEMHEIGHT,0,row);
    for(auto& s:items)SendMessageW(popup,LB_ADDSTRING,0,LPARAM(s.c_str()));
    SendMessageW(popup,LB_SETCURSEL,sel,0);
    ShowWindow(popup,SW_SHOW);SetFocus(popup);redraw();
}
void App::tray(DWORD action,Str message){
    if(testing)return;
    Str tip=L"SoftDownload（轻流）1.0.0 · "+(probing?L"检测中":status);
    if(running())tip+=L"\n"+number(speed)+L" Mbps · "+sizeText(total)+L" · "+applied.remaining(elapsed);
    icon.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    wcsncpy_s(icon.szTip,tip.c_str(),_TRUNCATE);
    if(!message.empty()){
        icon.uFlags|=NIF_INFO;icon.dwInfoFlags=bad?NIIF_WARNING:NIIF_INFO;
        wcscpy_s(icon.szInfoTitle,L"SoftDownload（轻流）");
        wcsncpy_s(icon.szInfo,message.c_str(),_TRUNCATE);
    }
    if(!Shell_NotifyIconW(action,&icon) && action==NIM_MODIFY && hidden)Shell_NotifyIconW(NIM_ADD,&icon);
}
void App::minimize(){
    if(hidden)return;
    popupClose(false);hidden=true;ShowWindow(win,SW_HIDE);canvas.discard();tray();timer();
}
void App::restore(){
    hidden=false;ShowWindow(win,SW_RESTORE);
    if(!testing)SetForegroundWindow(win);
    layout();timer();redraw();
}
void App::menu(){
    HMENU m=CreatePopupMenu(),r=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,Restore,L"显示 SoftDownload");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,(running()?!stopping:canGo())?MF_STRING:MF_GRAYED,running()?Stop:Go,running()?L"停止下载":L"开始下载");
    Config cfg;config(cfg);
    for(int i=0;i<6;i++){
        auto title=to_wstring(rates[i])+L" Mbps";
        AppendMenuW(r,(running()?applied:cfg).mbps==rates[i]?MF_CHECKED:MF_STRING,Fast+i,title.c_str());
    }
    AppendMenuW(m,MF_POPUP,UINT_PTR(r),L"快捷限速");
    AppendMenuW(m,MF_STRING,History,L"运行记录");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);AppendMenuW(m,MF_STRING,Quit,L"停止并退出");
    POINT p;GetCursorPos(&p);SetForegroundWindow(win);
    int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,win,nullptr);
    PostMessageW(win,WM_NULL,0,0);DestroyMenu(m);
    if(id==History)restore();
    if(id)action(id);
    tray();
}
void App::layout(){
    for(int i=Rate;i<=Log;i++){
        HWND h=field(i);
        bool show=tab!=History;
        if(i==Log)show=tab==History;
        if(i==Url)show=tab==Custom && editing==Import;
        if(i==Seconds)show=tab==Custom && !editing && playlist().mode==Rotation::Timed;
        if(i==GroupName)show=tab==Custom && (editing==RenameGroup || editing==NewGroup);
        ShowWindow(h,show?SW_SHOWNA:SW_HIDE);
        if(i==Url || i==Seconds)SendMessageW(h,EM_SETREADONLY,busy(),0);
    }
}
void App::resize(UINT dpi,RECT* suggested){
    popupClose(false);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(suggested?MonitorFromRect(suggested,MONITOR_DEFAULTTONEAREST):
        MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&mi);
    auto work=mi.rcWork;int w=work.right-work.left,h=work.bottom-work.top;
    RECT r{};AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(win,GWL_STYLE)),FALSE,
                                     DWORD(GetWindowLongPtrW(win,GWL_EXSTYLE)),dpi);
    scale=std::min({dpi/96.f,(w-r.right+r.left-8)/1040.f,(h-r.bottom+r.top-8)/756.f});
    int width=px(1040)+r.right-r.left,height=px(756)+r.bottom-r.top;
    int x=testing?-10000:suggested?suggested->left:work.left+(w-width)/2;
    int y=suggested?suggested->top:work.top+(h-height)/2;
    SetWindowPos(win,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
    auto make=[&](int size){return CreateFontW(-px(size),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");};
    HFONT f=make(14),s=make(13);
    auto place=[&](int id,int a,int b,int width,int height){
        HWND child=field(id);
        SendMessageW(child,WM_SETFONT,WPARAM(id>=Url?s:f),FALSE);
        MoveWindow(child,px(a),px(b),px(width),px(height),TRUE);
        if(id!=Log)SendMessageW(child,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
    };
    place(Rate,702,312,217,22);place(Minutes,702,445,85,23);place(Cap,863,445,83,23);
    place(Url,63,343,543,179);place(Seconds,317,593,55,22);
    place(GroupName,63,391,543,26);place(Log,48,282,572,345);
    if(font)DeleteObject(font);
    if(small)DeleteObject(small);
    font=f;small=s;redraw();
}
static LRESULT CALLBACK urlProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    auto result=DefSubclassProc(h,m,w,l);
    if((m==WM_PAINT || m==WM_PRINTCLIENT) && !GetWindowTextLengthW(h)){
        HDC dc=m==WM_PAINT?GetDC(h):HDC(w);
        auto old=SelectObject(dc,HFONT(SendMessageW(h,WM_GETFONT,0,0)));
        auto color=SetTextColor(dc,RGB(125,147,177));
        const Str cue=L"每行一条 HTTP / HTTPS 文件直链";
        TextOutW(dc,1,0,cue.c_str(),int(cue.size()));
        SetTextColor(dc,color);SelectObject(dc,old);
        if(m==WM_PAINT)ReleaseDC(h,dc);
    }
    return result;
}
bool App::init(HINSTANCE inst,bool autoLoad,bool test){
    instance=inst;testing=test;online=autoLoad;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    if(!canvas.init())return false;
    WNDCLASSEXW cls{sizeof(cls)};cls.hInstance=inst;cls.lpfnWndProc=proc;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=className;
    cls.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(101));
    cls.hIconSm=HICON(LoadImageW(inst,MAKEINTRESOURCEW(101),IMAGE_ICON,16,16,LR_SHARED));
    RegisterClassExW(&cls);
    if(!CreateWindowExW(test?WS_EX_TOOLWINDOW:0,className,L"SoftDownload（轻流）1.0.0  ·  下载控制台",
        WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,400,400,
        nullptr,nullptr,inst,this))return false;
    for(int i=Rate;i<=Log;i++){
        DWORD style=WS_CHILD|WS_TABSTOP;
        if(i==Log)style|=WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOSEL;
        else style|=i==Url?ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL:ES_AUTOHSCROLL;
        inputs[i-Rate]=CreateWindowExW(0,i==Log?L"LISTBOX":L"EDIT",L"",style,0,0,1,1,win,HMENU(INT_PTR(i)),instance,nullptr);
        if(!field(i))return false;
        if(i!=Log)SendMessageW(field(i),EM_SETLIMITTEXT,i==Url?int(maxLinks*8194):i==GroupName?32:20,0);
    }
    SetWindowSubclass(field(Url),urlProc,1,0);
    SendMessageW(field(Log),LB_SETHORIZONTALEXTENT,1600,0);
    put(Rate,L"5");put(Minutes,L"30");put(Cap,L"1");
    lists[classicGroup].raw=classicNodes();
    if(!testing){
        try {storePath=favoritesPath();lists[favoriteGroup].raw=loadFavorites(storePath);}
        catch(const Error& e){lists[favoriteGroup].error=e.text;record(e.text);}
    }
    if(!testing){
        try{
            auto path=favoritesPath();
            libraryPath=path.substr(0,path.find_last_of(L'\\')+1)+L"links.dat";
            library=loadLibrary(libraryPath);
        }catch(const Error&){
            libraryError=L"无法读取本地直链列表，已保留原文件。可临时使用默认分组。";
            record(libraryError);
        }
    }
    put(Seconds,playlist().seconds);
    groupHint();
    resize(GetDpiForWindow(win));layout();
    icon.hWnd=win;icon.uID=2;icon.hIcon=cls.hIconSm;icon.uCallbackMessage=trayMsg;
    explorer=RegisterWindowMessageW(L"TaskbarCreated");
    ShowWindow(win,test?SW_SHOWNOACTIVATE:SW_SHOWNORMAL);UpdateWindow(win);
    tray(NIM_ADD);timer();return true;
}
void App::close(){
    if(exiting)return;
    exiting=true;KillTimer(win,1);popupClose(false);
    down.stop();for(auto& s:slots)s.work.stop();for(auto& l:lists)l.fetch.stop();
    tray(NIM_DELETE);DestroyWindow(win);
    if(font)DeleteObject(font);
    if(small)DeleteObject(small);
}
int App::hit(LPARAM xy){
    int x=GET_X_LPARAM(xy),y=GET_Y_LPARAM(xy);
    for(auto a:hits)if(a.enabled && x>=px(a.x) && y>=px(a.y) && x<px(a.x+a.w) && y<px(a.y+a.h))return a.id;
    return 0;
}
void App::navigate(bool back){
    std::vector<int> ids;
    for(auto a:hits){
        if(a.id==Fast){ids.push_back(Rate);}
        if(a.id==Manual){ids.push_back(Minutes);ids.push_back(Cap);}
        if(a.id==Paste&&!busy())ids.push_back(Url);
        if(a.id==PlayMode && !busy() && playlist().mode==Rotation::Timed)ids.push_back(Seconds);
        if(a.id==CancelGroup && (editing==NewGroup || editing==RenameGroup))ids.push_back(GroupName);
        if(a.id==ResetLog)ids.push_back(Log);
        if(a.enabled)ids.push_back(a.id);
    }
    if(ids.empty())return;
    int current=GetFocus()==win?focus:GetDlgCtrlID(GetFocus());
    auto at=std::find(ids.begin(),ids.end(),current);
    int pos=at==ids.end()?(back?int(ids.size())-1:0):int((at-ids.begin()+ids.size()+(back?-1:1))%ids.size());
    const int id=ids[pos];
    // Only the contiguous EDIT and LISTBOX IDs have HWNDs. Drawn rows use higher IDs.
    if(id>=Rate && id<=Log){focus=0;SetFocus(field(id));}
    else{focus=id;SetFocus(win);}
    redraw();
}
bool App::pump(MSG& msg){
    if(msg.message==WM_KEYDOWN && !popup && (msg.hwnd==win || IsChild(win,msg.hwnd))){
        if(tab==Custom && !editing && msg.hwnd==win && !busy()){
            if(msg.wParam=='V' && GetKeyState(VK_CONTROL)<0){action(Import);action(Paste);return true;}
            if(msg.wParam==VK_NEXT||msg.wParam==VK_PRIOR){action(msg.wParam==VK_NEXT?NextPage:PrevPage);return true;}
        }
        if(editing && msg.wParam==VK_ESCAPE){action(CancelGroup);return true;}
        if(msg.wParam==VK_RETURN && msg.hwnd==field(GroupName)){action(AcceptGroup);return true;}
        if(msg.wParam==VK_RETURN && msg.hwnd==field(Url)){
            if(GetKeyState(VK_CONTROL)<0)action(AddLink);
            else SendMessageW(field(Url),EM_REPLACESEL,TRUE,LPARAM(L"\r\n"));
            return true;
        }
        if(msg.wParam==VK_TAB){navigate(GetKeyState(VK_SHIFT)<0);return true;}
        if(msg.wParam=='A' && GetKeyState(VK_CONTROL)<0 && msg.hwnd!=win){
            SendMessageW(msg.hwnd,EM_SETSEL,0,-1);return true;
        }
        if((msg.wParam==VK_RETURN||msg.wParam==VK_SPACE) && msg.hwnd==win && focus){
            for(auto a:hits)if(a.id==focus && a.enabled){action(focus);break;}
            return true;
        }
        if(msg.wParam==VK_RETURN && msg.hwnd!=win && msg.hwnd!=field(Log)){go();return true;}
    }
    TranslateMessage(&msg);DispatchMessageW(&msg);return true;
}
LRESULT CALLBACK App::proc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto* app=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(m==WM_NCCREATE){
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->win=h;SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(app));
    }
    if(app)return app->message(m,w,l);
    return DefWindowProcW(h,m,w,l);
}
LRESULT App::message(UINT m,WPARAM w,LPARAM l){
    if(explorer && m==explorer){tray(NIM_ADD);return 0;}
    switch(m){
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(win,&ps);
        if(!hidden && field(Log))paint(dc,!dirty && ps.rcPaint.bottom<=px(188));
        EndPaint(win,&ps);return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:if(w==SIZE_MINIMIZED)minimize();return 0;
    case WM_DPICHANGED:if(field(Log))resize(HIWORD(w),reinterpret_cast<RECT*>(l));return 0;
    case WM_TIMER:if(w==1)timer();return 0;
    case WM_COMMAND:
        if(HIWORD(w)==EN_CHANGE || HIWORD(w)==EN_SETFOCUS || HIWORD(w)==EN_KILLFOCUS){
            if(HIWORD(w)==EN_SETFOCUS)focus=0;
            if(LOWORD(w)==Url && HIWORD(w)==EN_CHANGE){
                playlist().draft=get(Url);InvalidateRect(field(Url),nullptr,TRUE);
            }
            if(LOWORD(w)==Seconds && HIWORD(w)==EN_CHANGE)playlist().seconds=get(Seconds);
            if(LOWORD(w)==Seconds && HIWORD(w)==EN_KILLFOCUS && playlist().remember && libraryError.empty()){
                try{saveLibrary(libraryPath,library);}
                catch(const Error&){say(L"无法保存轮换间隔，请检查本地目录权限。",true);}
            }
            redraw();
        }
        return 0;
    case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:case WM_CTLCOLORLISTBOX:
        SetTextColor(HDC(w),RGB(21,46,80));SetBkColor(HDC(w),RGB(255,255,255));return LRESULT(GetStockObject(WHITE_BRUSH));
    case WM_MOUSEWHEEL:
        if(tab==Custom && !editing){
            POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(win,&p);
            if(p.x<px(644) && p.y>=px(310) && p.y<=px(564))
                action(GET_WHEEL_DELTA_WPARAM(w)<0?NextPage:PrevPage);
        }
        return 0;
    case WM_MOUSEMOVE:{
        int id=hit(l);
        if(!tracking){TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,win,0};TrackMouseEvent(&t);tracking=true;}
        if(id!=hover){hover=id;redraw();}
        if(id)SetCursor(LoadCursorW(nullptr,IDC_HAND));
        return 0;
    }
    case WM_MOUSELEAVE:tracking=false;hover=0;redraw();return 0;
    case WM_LBUTTONDOWN:focus=0;SetFocus(win);press=hit(l);if(press)SetCapture(win);redraw();return 0;
    case WM_LBUTTONUP:{
        int id=press;press=0;if(GetCapture()==win)ReleaseCapture();
        if(id && id==hit(l))action(id);
        redraw();return 0;
    }
    case WM_CAPTURECHANGED:press=0;return 0;
    case trayMsg:
        if(l==WM_LBUTTONUP || l==NIN_BALLOONUSERCLICK)restore();
        if(l==WM_RBUTTONUP)menu();
        return 0;
    case restoreMsg:restore();return 0;
    case popupMsg:if(HWND(l)==popup)popupClose(w!=0);return 0;
    case WM_CLOSE:close();return 0;
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(win,m,w,l);
}
} // namespace flow
