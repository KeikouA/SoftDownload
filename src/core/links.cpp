#include "core.hpp"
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

} // namespace flow
