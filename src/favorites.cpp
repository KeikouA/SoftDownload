#include "core.hpp"
#include <shlobj.h>
#include <wincrypt.h>
#include <dpapi.h>
#include <set>

namespace flow {
namespace {
struct File {
    HANDLE handle=INVALID_HANDLE_VALUE;
    ~File(){close();}
    void close(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);handle=INVALID_HANDLE_VALUE;}
};
constexpr DWORD maxFile=16*1024*1024;
constexpr wchar_t header[]=L"SoftDownload favorites 1\n";
const Error invalid{L"收藏文件格式有误，原文件已保留。"};
const Error inaccessible{L"无法访问收藏文件，请检查本地应用数据目录的权限。"};
std::string encode(const Str& s){
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    if(n<=0 || DWORD(n)>maxFile)throw invalid;
    std::string data(n,0);
    WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),data.data(),n,nullptr,nullptr);
    return data;
}
}
Str favoritesPath(){
    PWSTR p=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DONT_VERIFY,nullptr,&p)))throw inaccessible;
    Str root=p;CoTaskMemFree(p);
    return root+L"\\SoftDownload\\favorites.tsv";
}
static std::string readFile(const Str& path){
    File input{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(input.handle==INVALID_HANDLE_VALUE){
        DWORD code=GetLastError();
        if(code==ERROR_FILE_NOT_FOUND || code==ERROR_PATH_NOT_FOUND)return {};
        throw inaccessible;
    }
    LARGE_INTEGER length{};
    if(!GetFileSizeEx(input.handle,&length) || length.QuadPart<=0 || length.QuadPart>maxFile)throw invalid;
    std::string bytes(size_t(length.QuadPart),0);DWORD n=0;
    if(!ReadFile(input.handle,bytes.data(),DWORD(bytes.size()),&n,nullptr) || n!=bytes.size())throw inaccessible;
    return bytes;
}
static Str decode(const std::string& bytes){
    DWORD n=DWORD(bytes.size());
    Str data(n,0);
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(n),data.data(),int(n));
    if(!size)throw invalid;
    data.resize(size);
    return data;
}
static void writeFile(const Str& path,const std::string& bytes){
    auto folder=path.substr(0,path.find_last_of(L"\\/"));
    if(!CreateDirectoryW(folder.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)throw inaccessible;
    auto temp=path+L"."+to_wstring(GetCurrentProcessId())+L"."+to_wstring(GetTickCount64())+L".tmp";
    File out{CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(out.handle==INVALID_HANDLE_VALUE)throw inaccessible;
    DWORD n=0;
    bool ok=WriteFile(out.handle,bytes.data(),DWORD(bytes.size()),&n,nullptr) && n==bytes.size() && FlushFileBuffers(out.handle);
    out.close();
    if(!ok || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temp.c_str());throw inaccessible;
    }
}
Nodes loadFavorites(const Str& path){
    auto bytes=readFile(path);
    if(bytes.empty())return {};
    Str data=decode(bytes);
    if(!data.starts_with(header) || !data.ends_with(L'\n') || data.find(L'\0')!=Str::npos)throw invalid;
    Nodes result;std::set<Str> urls;
    for(size_t pos=std::size(header)-1;pos<data.size();){
        auto end=data.find(L'\n',pos);
        auto line=data.substr(pos,end-pos);pos=end+1;
        auto split=line.find(L'\t',2);
        if(split==Str::npos || (!line.starts_with(L"S\t")&&!line.starts_with(L"C\t")))throw invalid;
        auto url=line.substr(split+1);
        Node node{url,line.substr(2,split-2),url,0,line[0]==L'S'?Kind::Speed:Kind::Cdn};
        if(!validFavorite(node) || !urls.insert(url).second || result.size()>=maxFavorites)throw invalid;
        result.push_back(std::move(node));
    }
    return result;
}
void saveFavorites(const Str& path,const Nodes& nodes){
    if(path.empty() || nodes.size()>maxFavorites)throw invalid;
    Str data=header;
    std::set<Str> urls;
    for(auto& n:nodes){
        if(!validFavorite(n)||!urls.insert(n.url).second)throw invalid;
        data+=(n.kind==Kind::Cdn?L"C\t":L"S\t")+n.label+L"\t"+n.url+L"\n";
    }
    auto bytes=encode(data);
    writeFile(path,bytes);
}

namespace {
constexpr wchar_t listHeader[]=L"SoftDownload links 1\n";
struct ProtectedBytes{
    DATA_BLOB data{};
    ~ProtectedBytes(){LocalFree(data.pbData);}
};
std::string protect(std::string& input,bool encrypt){
    DATA_BLOB in{DWORD(input.size()),reinterpret_cast<BYTE*>(input.data())};
    ProtectedBytes out;
    BOOL ok=encrypt?
        CryptProtectData(&in,L"SoftDownload",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.data):
        CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.data);
    if(!ok || out.data.cbData>maxFile)throw Error{L"无法使用当前 Windows 账户保护或读取直链列表。"};
    return std::string(reinterpret_cast<char*>(out.data.pbData),out.data.cbData);
}
}
void saveLibrary(const Str& path,const Library& library){
    if(path.empty())throw Error{L"无法定位自定义列表存储目录。"};
    Str data=listHeader;
    size_t total=0;
    if(library.empty()||library.size()>maxGroups)throw invalid;
    for(const auto& group:library){
        if(!validGroupName(group.name) || group.links.size()>maxLinks)throw invalid;
        Str sec=group.seconds;
        if(sec.empty() || sec.size()>5 || sec.find_first_not_of(L"0123456789")!=Str::npos ||
           _wtoi(sec.c_str())<1 || _wtoi(sec.c_str())>86400)sec=L"60";
        data+=Str(group.remember?L"G1":L"G0")+to_wstring(int(group.mode))+L"\t"+sec+L"\t"+group.name+L"\n";
        for(auto& entry:group.links){
            if(!group.remember && !entry.favorite)continue;
            if(++total>maxTotalLinks || !parseUrl(entry.url))throw invalid;
            data+=(entry.favorite?L"F\t":L"L\t")+entry.url+L"\n";
        }
    }
    auto bytes=encode(data);
    writeFile(path,protect(bytes,true));
}
Library loadLibrary(const Str& path){
    auto bytes=readFile(path);
    if(bytes.empty())return {Playlist{}};
    auto data=decode(protect(bytes,false));
    if(!data.starts_with(listHeader)||!data.ends_with(L'\n')||data.find(L'\0')!=Str::npos)throw invalid;
    Library result;
    size_t total=0;
    std::set<Str> names;
    for(size_t pos=std::size(listHeader)-1;pos<data.size();){
        size_t end=data.find(L'\n',pos);
        auto line=data.substr(pos,end-pos);pos=end+1;
        if(line.starts_with(L"G")){
            size_t split=line.find(L'\t',4);
            if(result.size()>=maxGroups || split==Str::npos || line[3]!=L'\t' ||
               (line[1]!=L'0' && line[1]!=L'1') || line[2]<L'0'||line[2]>L'3')throw invalid;
            Playlist group;
            group.name=line.substr(split+1);group.seconds=line.substr(4,split-4);
            group.remember=line[1]==L'1';group.mode=Rotation(line[2]-L'0');
            if(!validGroupName(group.name) || !names.insert(lower(group.name)).second ||
               group.seconds.size()>5 || group.seconds.find_first_not_of(L"0123456789")!=Str::npos ||
               _wtoi(group.seconds.c_str())<1 || _wtoi(group.seconds.c_str())>86400)throw invalid;
            result.push_back(std::move(group));
        }else{
            if(result.empty() || ++total>maxTotalLinks || (!line.starts_with(L"F\t")&&!line.starts_with(L"L\t")))throw invalid;
            auto& group=result.back();
            auto url=line.substr(2);
            if(group.links.size()>=maxLinks || !parseUrl(url) || (!group.remember && line[0]!=L'F'))throw invalid;
            group.links.push_back({std::move(url),line[0]==L'F'});
        }
    }
    if(result.empty())throw invalid;
    return result;
}
} // namespace flow
