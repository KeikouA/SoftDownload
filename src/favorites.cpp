#include "core.hpp"
#include <shlobj.h>
#include <set>

namespace flow {
namespace {
struct File {
    HANDLE handle=INVALID_HANDLE_VALUE;
    ~File(){close();}
    void close(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);handle=INVALID_HANDLE_VALUE;}
};
constexpr DWORD maxFile=2*1024*1024;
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
Nodes loadFavorites(const Str& path){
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
    Str data(n,0);
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(n),data.data(),int(n));
    if(!size)throw invalid;
    data.resize(size);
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
} // namespace flow
