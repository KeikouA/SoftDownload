#include "app.hpp"
#include <set>

namespace flow {
bool validGroupName(const Str& name){
    return !name.empty() && name.size()<=32 && trim(name)==name &&
        std::none_of(name.begin(),name.end(),[](wchar_t c){return c<32 || (c>=0x202a && c<=0x202e);});
}
Str LinkEntry::label(size_t number,bool detail) const {
    auto ep=parseUrl(url);
    if(!ep)return L"无效地址";
    auto path=ep->path.substr(0,ep->path.find(L'?'));
    if(!detail && path.size()>24)path=L"/…"+path.substr(path.size()-18);
    Str state=ms<0?L"失效  ":ms>0?to_wstring(ms)+L" ms  ":L"";
    Str port=ep->port==(ep->secure?443:80)?L"":L":"+to_wstring(ep->port);
    return (favorite?L"★ ":L"")+to_wstring(number+1)+L"  "+state+
        (detail?(ep->secure?L"https://":L"http://"):L"")+ep->host+port+path;
}
std::vector<size_t> Playlist::visible() const {
    std::vector<size_t> ids;
    for(size_t i=0;i<links.size();++i)if(!onlyFavorites || links[i].favorite)ids.push_back(i);
    return ids;
}
void Playlist::normalize(){
    auto ids=visible();
    if(ids.empty()){onlyFavorites=false;selected=0;}
    else if(std::find(ids.begin(),ids.end(),selected)==ids.end())selected=ids.front();
}
size_t Playlist::add(const Str& text){
    std::set<Str> seen;
    for(auto& n:links)seen.insert(n.url);
    size_t line=0,old=links.size(),first=old;
    std::vector<LinkEntry> pending;
    for(size_t pos=0;pos<text.size();){
        auto end=text.find(L'\n',pos);
        auto url=trim(text.substr(pos,end-pos));
        pos=end==Str::npos?text.size():end+1;
        ++line;
        if(url.empty())continue;
        if(auto hash=url.find(L'#');hash!=Str::npos)url.resize(hash);
        if(!parseUrl(url) || url.find(L' ')!=Str::npos || std::any_of(url.begin(),url.end(),[](wchar_t c){return c<32;}))
            throw Error{L"第 "+to_wstring(line)+L" 行无效。请每行填写一个 HTTP 或 HTTPS 文件地址。"};
        if(pending.empty() && first==old){
            for(size_t i=0;i<old;++i)if(links[i].url==url){first=i;break;}
        }
        if(seen.insert(url).second)pending.push_back({std::move(url)});
        if(old+pending.size()>maxLinks)throw Error{L"每组最多 128 条直链，请分组添加。"};
    }
    if(!line || (pending.empty() && first==old))throw Error{L"请输入文件直链，每行一个地址。"};
    if(!pending.empty())first=old;
    links.insert(links.end(),pending.begin(),pending.end());
    selected=first;
    if(!links[selected].favorite)onlyFavorites=false;
    return pending.size();
}

bool App::saveLibraryChange(Library next,bool persist){
    size_t total=0;for(auto& group:next)total+=group.links.size();
    if(total>maxTotalLinks){say(L"所有分组合计最多 512 条直链。",true);return false;}
    if(persist){
        if(!libraryError.empty()){say(libraryError,true);return false;}
        try{saveLibrary(libraryPath,next);}
        catch(const Error&){say(L"无法保存直链分组，原列表未改动。请检查本地应用数据目录权限。",true);return false;}
    }
    library=std::move(next);redraw();return true;
}
void App::customHint(){
    if(!libraryError.empty()){say(libraryError,true);return;}
    auto& g=playlist();
    if(!g.draft.empty())say(L"本组有尚未添加的草稿。点击「继续添加」确认后才能参与下载。");
    else if(g.links.empty())say(L"点击「添加直链」可批量导入，也可以使用 Ctrl + V 粘贴。");
    else if(g.onlyFavorites)say(L"只对本组收藏的直链进行检测和下载。");
    else say(L"当前分组 · "+g.name+L"   已添加 "+to_wstring(g.links.size())+L" 条直链。"+(g.remember?L"本组会自动保存。":L"仅保存收藏的直链。"));
}
void App::revealSelection(){
    auto ids=playlist().visible();
    auto it=std::find(ids.begin(),ids.end(),playlist().selected);
    page=it==ids.end()?0:size_t(it-ids.begin())/perPage;
}
void App::showGroup(size_t index){
    if(busy() || index>=library.size())return;
    currentGroup=index;editing=0;
    auto& g=playlist();g.normalize();revealSelection();
    put(Url,g.draft);put(Seconds,g.seconds);
    layout();customHint();redraw();
}
void App::editGroup(int id){
    if(busy())return;
    if(id==CancelGroup){if(editing==Import)put(Url,L"");editing=0;layout();customHint();SetFocus(win);return;}
    if(id!=AcceptGroup){
        if(id==NewGroup && library.size()>=maxGroups){say(L"最多可创建 32 个分组。",true);return;}
        editing=id;
        put(GroupName,id==RenameGroup?playlist().name:L"");
        layout();redraw();
        if(id!=DeleteGroup){
            SetFocus(field(GroupName));SendMessageW(field(GroupName),EM_SETSEL,0,-1);
            say(L"分组名称最多 32 个字符，同名分组只能存在一个。");
        }else say(L"删除后无法恢复，请确认分组和链接数量。");
        return;
    }
    if(!editing)return;
    auto next=library;size_t index=currentGroup;
    if(editing==DeleteGroup){
        next.erase(next.begin()+index);
        if(next.empty())next.emplace_back();
        index=std::min(index,next.size()-1);
    }else{
        Str name=trim(get(GroupName));
        if(!validGroupName(name)){say(L"请输入有效的分组名称，最多 32 个字符。",true);return;}
        for(size_t i=0;i<next.size();++i)
            if((editing!=RenameGroup || i!=index) && lower(next[i].name)==lower(name)){
                say(L"分组名称已存在，请换一个名称。",true);return;
            }
        if(editing==NewGroup){index=next.size();next.emplace_back();next.back().remember=true;}
        next[index].name=name;
    }
    if(saveLibraryChange(std::move(next),true)){showGroup(index);SetFocus(win);}
}
bool App::addLinks(){
    auto next=library;
    try{
        auto& g=next[currentGroup];
        size_t count=g.add(get(Url));g.draft.clear();
        bool persist=count && g.remember;
        if(!saveLibraryChange(std::move(next),persist))return false;
        put(Url,L"");revealSelection();
        if(editing==Import){editing=0;layout();SetFocus(win);}
        say(count?L"已添加 "+to_wstring(count)+L" 条直链，重复地址已跳过。":L"地址已存在，已选中该直链。");
        return true;
    }catch(const Error& e){say(e.text,true);return false;}
}
void App::linkAction(int id){
    if(id==CheckLinks && probing){
        cancelling=true;for(auto& slot:slots)slot.work.stop();say(L"正在取消直链检测…");timer();return;
    }
    if(busy())return;
    if(id==AddLink){addLinks();return;}
    if(id==CheckLinks){
        linkQueue=playlist().visible();
        if(linkQueue.empty()){say(L"请先添加要检测的直链。",true);return;}
        checkTimes.assign(linkQueue.size(),0);
        launched=completed=0;probing=true;layout();
        say(L"正在检测本组直链，每条最多读取 8 KiB。再次点击可取消。");
        timer();return;
    }
    auto next=library;auto& g=next[currentGroup];
    bool persist=g.remember;
    if(id==Remember){
        g.remember=!g.remember;
        bool remember=g.remember;
        if(saveLibraryChange(std::move(next),true)){
            say(remember?L"已开启本组保存。完整直链将使用当前 Windows 账户加密保存。":
                L"已移除未收藏直链的本地副本，本次运行仍可使用。");
        }
        return;
    }
    if(g.links.empty())return;
    auto& item=g.links[g.selected];
    if(id==FilterLinks){
        if(!g.onlyFavorites && std::none_of(g.links.begin(),g.links.end(),[](auto& n){return n.favorite;})){
            say(L"请先收藏本组中的直链。");return;
        }
        g.onlyFavorites=!g.onlyFavorites;persist=false;
    }else if(id==RemoveLink){
        persist|=item.favorite;g.links.erase(g.links.begin()+g.selected);
        if(g.selected && g.selected>=g.links.size())--g.selected;
    }else if(id==StarLink){
        item.favorite=!item.favorite;persist=true;
    }else return;
    g.normalize();
    if(saveLibraryChange(std::move(next),persist)){revealSelection();customHint();}
}
void App::checkLinkTick(){
    auto& g=playlist();
    for(auto& slot:slots){
        auto j=slot.work.job;
        if(j && j->done){
            slot.work.join();++completed;
            checkTimes[slot.link]=j->failed?-1:j->sampleMs;
            if(j->failed && !cancelling)record(L"直链 "+to_wstring(linkQueue[slot.link]+1)+L" · "+j->result);
            redraw();
        }
        if(slot.work.job || cancelling || launched>=linkQueue.size())continue;
        slot.link=launched++;
        auto& entry=g.links[linkQueue[slot.link]];
        slot.node={{},{},entry.url,0,Kind::Custom};
        slot.work.start({100,6,8192},[&n=slot.node,d=direct](Job& j){probeNode(j,n,d,false);});
    }
    if(completed!=launched || (!cancelling && launched<linkQueue.size()))return;
    probing=false;
    if(cancelling){cancelling=false;say(L"已取消直链检测，保留上次结果。");}
    else{
        size_t good=0;
        for(size_t i=0;i<linkQueue.size();++i){
            auto& n=g.links[linkQueue[i]];n.ms=checkTimes[i];if(n.ms>0)++good;
        }
        if(good && g.links[g.selected].ms<0)
            for(auto idx:linkQueue)if(g.links[idx].ms>0){g.selected=idx;break;}
        say(L"检测完成 · "+to_wstring(good)+L" 条可用，"+to_wstring(linkQueue.size()-good)+L" 条失效。轮换时会跳过失效项。",!good);
    }
    revealSelection();layout();record(note);if(hidden)tray(NIM_MODIFY,note);
}
bool App::prepareLinks(Nodes& targets,Plan& plan){
    auto& g=playlist();auto ids=g.visible();
    if(ids.empty()){say(L"请先点击「添加直链」并确认导入。",true);return false;}
    plan.mode=g.mode;
    if(g.mode==Rotation::Timed){
        if(g.seconds.empty() || g.seconds.size()>5 || g.seconds.find_first_not_of(L"0123456789")!=Str::npos ||
           _wtoi(g.seconds.c_str())<1 || _wtoi(g.seconds.c_str())>86400){
            say(L"轮换间隔请输入 1 至 86400 的整数秒。",true);return false;
        }
        plan.seconds=_wtoi(g.seconds.c_str());
        if(g.remember && libraryError.empty()){
            try{saveLibrary(libraryPath,library);}
            catch(const Error&){say(L"无法保存本组的轮换间隔。",true);return false;}
        }
    }
    std::rotate(ids.begin(),std::find(ids.begin(),ids.end(),g.selected),ids.end());
    linkQueue.clear();
    for(auto i:ids){
        auto& n=g.links[i];
        if(plan.mode!=Rotation::Fixed && n.ms<0)continue;
        linkQueue.push_back(i);
        targets.push_back({{},L"直链 "+to_wstring(i+1)+L" · "+parseUrl(n.url)->host,n.url,0,Kind::Custom});
        if(plan.mode==Rotation::Fixed)break;
    }
    if(targets.empty()){say(L"本组没有可轮换的直链，请重新检测或添加地址。",true);return false;}
    g.selected=linkQueue.front();revealSelection();
    if(plan.mode==Rotation::Fixed && g.links[g.selected].ms<0)g.links[g.selected].ms=0;
    return true;
}
} // namespace flow
