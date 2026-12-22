#include "core.hpp"
#include "vendor/picojson.h"
#include <map>
#include <set>
#ifndef _WIN32
#include <arpa/inet.h>
#endif

namespace flow {
Str Group::repo() const {
    return kind==Kind::Cdn ? L"Gaimoydev/better-speedtest" : L"spiritLHLS/speedtest.cn-CN-ID";
}
Str Group::url() const {return L"https://raw.githubusercontent.com/"+repo()+L"/main/"+file;}

#ifdef _WIN32
static Str utf8(const std::string& input) {
    if(input.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),nullptr,0);
    if(n<=0) throw Error{L"节点列表不是有效的 UTF-8。"};
    Str s(n,0);
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),s.data(),n);
    return s;
}
#else
Str utf8(const std::string& input);
#endif
static bool validLabel(const Str& s) {
    return !s.empty() && s.size()<=128 && std::none_of(s.begin(),s.end(),[](wchar_t c){
        return c<32 || (c>=0x7f && c<0xa0) || (c>=0x200B && c<=0x200F) ||
               (c>=0x2028 && c<=0x202E) || (c>=0x2066 && c<=0x2069) || c==0xfeff;
    });
}
static Str shortHost(const Str& s) {return s.size()>25?L"…"+s.substr(s.size()-23):s;}
static std::optional<Endpoint> endpoint(const Str& raw,const Group& group) {
    if(raw.size()>4096 || raw.find_first_of(L"{}\\# ")!=Str::npos || raw.find(L"REPLACE")!=Str::npos) return {};
    auto e=parseUrl(raw);
    if(!e) return {};
    bool normal=e->port==(e->secure?443:80);
    if(group.kind==Kind::Cdn) {
        if(!normal || e->path==L"/")return {};
    } else if(e->path!=L"/download" || !(normal||e->port==8080||e->port==8088||e->port==51090))return {};
    auto& h=e->host;
    if(h.size()>253 || h.find(L'.')==Str::npos || h.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-.")!=Str::npos)return {};
    sockaddr_in addr{}; addr.sin_family=AF_INET;
#ifdef _WIN32
    if(InetPtonW(AF_INET,h.c_str(),&addr.sin_addr)==1) {
#else
    std::string ascii(h.begin(),h.end()); // Host characters were checked above.
    if(inet_pton(AF_INET,ascii.c_str(),&addr.sin_addr)==1) {
#endif
        if(privateIp(reinterpret_cast<sockaddr*>(&addr))) return {};
    } else {
        auto suffix=h.substr(h.rfind(L'.')+1);
        if(suffix.size()<2 || suffix.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz")!=Str::npos)return {};
        for(auto bad:{L"localhost",L"local",L"lan",L"home",L"internal",L"arpa",L"onion",L"invalid",L"test",L"example"})
            if(suffix==bad)return {};
        if(lower(group.code)==L"cn" && (suffix==L"hk"||suffix==L"tw"||suffix==L"mo"))return {};
    }
    return e;
}
bool validFavorite(const Node& n) {
    if(!validLabel(n.label) || n.url.empty() || n.url.size()>4096 ||
       n.url.find_first_of(L"\n\r\t")!=Str::npos)return false;
    if(n.kind==Kind::Cdn)return bool(endpoint(n.url,groups[9]));
    const Str tail=L"?size=104857600";
    return n.kind==Kind::Speed && n.url.ends_with(tail) &&
        endpoint(n.url.substr(0,n.url.size()-tail.size()),groups[6]).has_value();
}

Nodes classicNodes(){
    return {
        {L"sh",L"上海  ·  上海电信",L"http://speedtest1.online.sh.cn:8080/download?size=104857600"},
        {L"nj",L"南京  ·  江苏电信",L"http://5gnanjing.speedtest.jsinfo.net:8080/download?size=104857600"},
        {L"ks",L"昆山  ·  昆山杜克大学",L"http://speedtest.dukekunshan.edu.cn:8080/download?size=104857600"}
    };
}
// Read one CSV record, including quotes, escaped double quotes and embedded newlines.
static std::vector<Str> row(const Str& csv,size_t& pos) {
    std::vector<Str> fields;
    Str cell;
    bool quoted=false;
    while(pos<csv.size()) {
        wchar_t c=csv[pos++];
        if(c==L'"') {
            if(quoted && pos<csv.size() && csv[pos]==L'"') {cell+=c; ++pos;}
            else quoted=!quoted;
        } else if(!quoted && c==L',') {
            fields.push_back(trim(std::move(cell))); cell.clear();
            if(fields.size()>128) throw Error{L"CSV 列数异常。"};
        } else if(!quoted && c==L'\n')break;
        else cell+=c;
    }
    if(quoted) throw Error{L"CSV 内容不完整。"};
    fields.push_back(trim(std::move(cell)));
    return fields;
}

Nodes parseCatalog(std::string data,const Group& g) {
    if(data.empty() || data.size()>maxMetadata || data.find('\0')!=std::string::npos)
        throw Error{L"节点列表为空或格式不正确。"};
    if(data.starts_with("\xef\xbb\xbf"))data.erase(0,3);
    Nodes nodes;
    std::set<Str> seen,keys;
    if(g.kind==Kind::Cdn) {
        picojson::value root;
        std::string error;
        auto pos=picojson::parse(root,data.begin(),data.end(),&error);
        if(!error.empty() || std::any_of(pos,data.end(),[](unsigned char c){return !std::isspace(c);}) ||
            !root.is<picojson::object>() || !root.get("cdn_sources").is<picojson::array>())
            throw Error{L"CDN 列表格式不正确。"};
        for(const auto& entry:root.get("cdn_sources").get<picojson::array>()) {
            if(!entry.is<picojson::object>()) continue;
            auto field=[&](const char* k){const auto& v=entry.get(k);return v.is<std::string>()?utf8(v.get<std::string>()):Str{};};
            if(field("region")!=g.code)continue;
            auto name=trim(field("name")),url=field("dl");
            auto ep=endpoint(url,g);
            if(!ep || !validLabel(name) || !seen.insert(url).second)continue;
            nodes.push_back({url,name+L"  ·  "+shortHost(ep->host),url,0,Kind::Cdn});
            if(nodes.size()>=128)break;
        }
    } else {
        Str input=utf8(data);
        size_t i=0;
        auto header=row(input,i);
        std::map<Str,size_t> indices;
        for(size_t j=0;j<header.size();j++)indices[lower(header[j])]=j;
        for(auto key:{L"id",L"active",L"country_code",L"province",L"city",L"operator",L"downloadurl"})
            if(!indices.contains(key))throw Error{L"测速网分表格式有变。"};
        while(i<input.size() && nodes.size()<128) {
            auto cells=row(input,i);
            if(cells.size()!=header.size())continue;
            auto get=[&](const wchar_t* key)->const Str&{return cells[indices.at(key)];};
            auto id=get(L"id"),url=get(L"downloadurl");
            auto positive=[](const Str& s){ return s.size()<=10 && s.find_first_not_of(L"0123456789")==Str::npos && s.find_first_not_of(L"0")!=Str::npos; };
            if(get(L"country_code")!=g.code || !positive(id) || !positive(get(L"active")))continue;
            auto ep=endpoint(url,g);
            if(!ep || seen.contains(url) || keys.contains(id))continue;
            auto city=get(L"city"),province=get(L"province"),carrier=get(L"operator");
            if(city.empty() || lower(city)==L"unknown")city=g.name;
            if(!province.empty() && province!=city)city=province+L" "+city;
            Str label=city+L"  ·  #"+id+L"  ·  "+(carrier.empty()?shortHost(ep->host):carrier);
            if(!validLabel(label)) continue;
            seen.insert(url);keys.insert(id);
            nodes.push_back({id,label,url+L"?size=104857600"});
        }
    }
    if(nodes.empty())throw Error{L"当前分类没有符合条件的节点。"};
    return nodes;
}
} // namespace flow
