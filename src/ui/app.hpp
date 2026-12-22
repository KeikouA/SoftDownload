#pragma once
#include "core/core.hpp"
#include <commctrl.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <map>

namespace flow {
inline constexpr wchar_t className[]=L"SoftDownload.Win32.1";
inline constexpr int rates[]={2,5,10,20,50,100};
enum Id {None,Online,Custom,History,Direct,Fallback,Provider,Category,Server,Refresh,Probe,Link,
         Paste,Clear,Manual,ResetLog,Hide,Go,Stop,Restore,Quit,Favorite,LocalSwitch,Compat,
         AddLink,RemoveLink,StarLink,FilterLinks,Remember,CheckLinks,LinkChoice,PlayMode,GroupChoice,
         NewGroup,RenameGroup,DeleteGroup,AcceptGroup,CancelGroup,Import,PrevPage,NextPage,
         Fast=50,Rate=60,Minutes,Cap,Url,Seconds,GroupName,Log,Row=100,Star=110,Remove=120};
struct Hit {int id,x,y,w,h;bool enabled;};
struct Canvas {
    ID2D1Factory* factory{};
    IDWriteFactory* writer{};
    ID2D1DCRenderTarget* target{};
    ID2D1SolidColorBrush* brush{};
    std::map<int,IDWriteTextFormat*> fonts;
    bool init();
    void discard();
    ~Canvas();
    bool begin(HDC,RECT,float);
    void rect(float x,float y,float w,float h,float radius,int fill,int border=-1);
    void line(float x,float y,float a,float b,int color,float thickness=1);
    void text(Str s,float x,float y,float w,float h,int size,int color,int weight=0,int align=0,bool under=false);
    void star(float,float,bool);
    void chart(const std::deque<std::pair<double,double>>&,double,double);
};
struct Task {
    std::shared_ptr<Job> job;
    std::thread worker;
    Task()=default;
    ~Task(){stop();join();}
    void stop(){if(job)job->stop();}
    void join(){if(worker.joinable())worker.join();job.reset();}
    template<class Fn> void start(Config c,Fn fn) {
        auto j=std::make_shared<Job>(c);
        worker=std::thread([j,fn=std::move(fn)]{fn(*j);});
        job=std::move(j);
    }
};
struct List {
    Nodes raw,good;
    bool checked=false;
    size_t index=0;
    Str stamp,error;
    double due=0;
    Nodes& nodes(){return checked?good:raw;}
    void reset(){checked=false;good.clear();index=0;}
    Nodes pending;
    Task fetch;
};
struct Slot {Node node;Task work;size_t link=0;};
inline constexpr const wchar_t* playModes[]={L"固定下载",L"顺序循环",L"随机轮换",L"定时轮换"};
struct App {
    HINSTANCE instance{};
    HWND win{},inputs[Log-Rate+1]{},popup{};
    HFONT font{},small{};
    float scale=1;
    Canvas canvas;
    NOTIFYICONDATAW icon{sizeof(icon)};
    UINT explorer=0;
    bool hidden=false,exiting=false,testing=false,online=true,tracking=false,dirty=true;
    bool direct=false,fallback=false,stopping=false,probing=false,cancelling=false,bad=false;
    bool compat=false;
    Str storePath,libraryPath,libraryError;
    Library library{Playlist{}};
    size_t currentGroup=0,page=0;
    static constexpr size_t perPage=4;
    void revealSelection();
    int editing=0;
    std::vector<size_t> linkQueue;
    std::vector<int> checkTimes;
    Playlist& playlist(){return library[currentGroup];}
    bool saveLibraryChange(Library next,bool persist);
    void showGroup(size_t index);
    void editGroup(int id);
    bool addLinks();
    void linkAction(int);
    void checkLinkTick();
    bool prepareLinks(Nodes&,Plan&);
    void customHint();

    int mode=Online,tab=Online,group=classicGroup,last[3]{0,8,classicGroup},hover=0,press=0,focus=0,drop=0;
    int switched=0,retries=0,interval=0;
    size_t launched=0,completed=0,initial=0;
    double tickAt=0,elapsed=0,speed=0;
    long long total=0,previous=0;
    Str note=L"检测后仅显示可用节点，耗时包含连接和读取 8 KiB 样本的时间。",status=L"待机",retry,adapter;
    Str savedMin=L"30",savedCap=L"1";
    Config applied;
    std::vector<Hit> hits;
    std::deque<std::pair<double,double>> points;
    List lists[std::size(groups)];
    List& list(){return lists[group];}
    Nodes passed;
    Slot slots[6];
    Task down;
    bool running()const{return bool(down.job);}
    bool busy()const{return running()||probing;}
    bool canGo(){return !editing && !probing && !stopping && (running() || (mode==Custom?!playlist().links.empty():!list().fetch.job && !list().nodes().empty()));}
    HWND field(int id){return inputs[id-Rate];}
    int px(int n)const{return int(std::lround(n*scale));}
    Str get(int id);
    void put(int id,const Str& s){
        SetWindowTextW(field(id),s.c_str());
        // Multiline EDIT does not emit EN_CHANGE for WM_SETTEXT.
        if(id==Url)playlist().draft=get(id);
        if(id==Seconds)playlist().seconds=get(id);
    }
    Str config(Config& c){return parseSettings(get(Rate),get(Minutes),get(Cap),c);}
    void paint(HDC dc,bool overviewOnly=false);
    void redraw(){dirty=true;if(!hidden && win)InvalidateRect(win,nullptr,FALSE);}
    bool init(HINSTANCE inst,bool autoLoad=true,bool test=false);
    void resize(UINT dpi,RECT* suggested=nullptr);
    void layout();
    void timer();
    void close();
    void tray(DWORD action=NIM_MODIFY,Str message={});
    void minimize();
    void restore();
    void menu();
    void dropdown(int id);
    void select(int id,int index);
    void popupClose(bool accept);
    void record(Str text);
    void say(Str text,bool error=false){note=std::move(text);bad=error;redraw();}
    bool local() const{return group>=classicGroup;}
    void switchGroup(int);
    bool favoriteSelected();
    void toggleFavorite();
    void groupHint();
    void refresh();
    void fetchDone(int i);
    void probeTick();
    void downloadTick();
    void go();
    void action(int id);
    void setTab(int id);
    void navigate(bool back);
    int hit(LPARAM xy);
    LRESULT message(UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
    bool pump(MSG& msg);
};
} // namespace flow
