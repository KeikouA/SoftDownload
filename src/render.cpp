#include "app.hpp"
using namespace D2D1;
namespace flow {
namespace {
constexpr int ink=0x152e50,muted=0x526e90,teal=0x007e73,light=0xdef4ef,ice=0xeff4f8,
              edge=0xcbd9eb,white=0xffffff,aqua=0x60e6d2,red=0xb73442;
template<class T>void release(T*& p){if(p)p->Release();p=nullptr;}
}
bool Canvas::init(){
    return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&factory)) &&
        SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                                     reinterpret_cast<IUnknown**>(&writer)));
}
void Canvas::discard(){release(brush);release(target);release(factory);}
Canvas::~Canvas(){
    discard();
    for(auto& f:fonts)release(f.second);
    release(writer);
}
bool Canvas::begin(HDC dc,RECT area,float scale){
    if(!factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&factory)))return false;
    if(!target){
        auto props=RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        if(FAILED(factory->CreateDCRenderTarget(&props,&target)))return false;
        if(FAILED(target->CreateSolidColorBrush(ColorF(white),&brush))){discard();return false;}
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    }
    if(FAILED(target->BindDC(dc,&area)))return false;
    target->BeginDraw();target->SetTransform(Matrix3x2F::Scale(scale,scale));
    target->Clear(ColorF(0xf5f7fb));return true;
}
void Canvas::rect(float x,float y,float w,float h,float r,int fill,int border){
    auto rr=RoundedRect(RectF(x,y,x+w,y+h),r,r);
    if(fill>=0){brush->SetColor(ColorF(fill));target->FillRoundedRectangle(rr,brush);}
    if(border>=0){
        rr.rect=RectF(x+.5f,y+.5f,x+w-.5f,y+h-.5f);
        brush->SetColor(ColorF(border));target->DrawRoundedRectangle(rr,brush);
    }
}
void Canvas::line(float x,float y,float a,float b,int color,float thickness){
    brush->SetColor(ColorF(color));target->DrawLine(Point2F(x,y),Point2F(a,b),brush,thickness);
}
void Canvas::text(Str s,float x,float y,float w,float h,int size,int color,int weight,int align,bool under){
    if(s.empty())return;
    auto& f=fonts[size*10+weight];
    if(!f) {
        if(FAILED(writer->CreateTextFormat(weight==2?L"Segoe UI":L"Microsoft YaHei UI",nullptr,
          weight==2?DWRITE_FONT_WEIGHT_SEMI_BOLD:weight?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"zh-CN",&f)))return;
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        IDWriteInlineObject* dots{};
        if(SUCCEEDED(writer->CreateEllipsisTrimmingSign(f,&dots))) {
            DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
            f->SetTrimming(&t,dots);dots->Release();
        }
    }
    f->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
    brush->SetColor(ColorF(color));
    if(under){
        IDWriteTextLayout* layout{};
        if(SUCCEEDED(writer->CreateTextLayout(s.c_str(),UINT32(s.size()),f,w,h,&layout))){
            layout->SetUnderline(TRUE,{0,UINT32(s.size())});target->DrawTextLayout(Point2F(x,y),layout,brush);
            layout->Release();
        }
    }else target->DrawText(s.c_str(),UINT32(s.size()),f,RectF(x,y,x+w,y+h),brush,D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Canvas::chart(const std::deque<std::pair<double,double>>& values,double elapsed,double rate){
    for(float y:{159.5f,177.5f,194.5f})line(50,y,862,y,0x284859);
    if(values.empty()){line(50,193,862,193,aqua,2);return;}
    double peak=rate;
    for(auto p:values)peak=std::max(peak,p.second);
    float y=float(193-32*rate/peak);
    for(int i=50;i<856;i+=9)line(i,y,i+5,y,0x679ca9);
    ID2D1PathGeometry* path{};ID2D1GeometrySink* sink{};
    if(FAILED(factory->CreatePathGeometry(&path)))return;
    if(SUCCEEDED(path->Open(&sink))){
        auto pos=[&](auto p){return Point2F(float(50+812*std::clamp((p.first-std::max(0.,elapsed-60))/60.,0.,1.)),
                                            float(193-32*p.second/peak));};
        sink->BeginFigure(Point2F(50,194),D2D1_FIGURE_BEGIN_FILLED);
        for(auto p:values)sink->AddLine(pos(p));
        auto last=pos(values.back());
        sink->AddLine(Point2F(last.x,194));sink->EndFigure(D2D1_FIGURE_END_CLOSED);sink->Close();sink->Release();
        brush->SetColor(ColorF(aqua,.13f));target->FillGeometry(path,brush);
        auto prev=pos(values.front());
        for(auto p:values){
            auto next=pos(p);line(prev.x,prev.y,next.x,next.y,aqua,2);prev=next;
        }
    }
    path->Release();
}

void App::paint(HDC dc,bool overviewOnly){
    RECT area;GetClientRect(win,&area);
    if(overviewOnly)area.bottom=px(246);
    auto& c=canvas;
    if(!c.begin(dc,area,scale))return;
    dirty=false;if(!overviewOnly)hits.clear();
    auto txt=[&](Str s,int x,int y,int w,int h,int size=13,int color=ink,int weight=0,int align=0){
        c.text(s,x,y,w,h,size,color,weight,align);
    };
    auto hit=[&](int id,int x,int y,int w,int h,bool enabled=true){
        hits.push_back({id,x,y,w,h,enabled});
        if(focus==id && enabled && GetFocus()==win)c.rect(x-2,y-2,w+4,h+4,8,-1,teal);
    };
    auto btn=[&](int id,Str label,int x,int y,int w,int h,int bg=ice,int fg=ink,bool enable=true,int bold=0){
        hit(id,x,y,w,h,enable);
        if(!enable){bg=0xf2f5f8;fg=0x8b9caf;}
        else if(hover==id || press==id){
            if(bg==teal)bg=press==id?0x00564f:0x009284;
            else if(bg==red)bg=0x992738;
            else bg=press==id?0xbdebe3:0xd2efe9;
        }
        c.rect(x,y,w,h,8,bg);txt(label,x,y,w,h,13,fg,bold,1);
    };
    auto box=[&](int id,Str label,int x,int y,int w,bool checked,bool enabled=true,int fg=ink){
        hit(id,x,y,w,24,enabled);
        c.rect(x,y+5,14,14,1,checked?teal:white,enabled?(checked||hover==id?teal:0x777777):edge);
        if(checked){c.line(x+3,y+11,x+6,y+15,white,1.6f);c.line(x+6,y+15,x+11,y+8,white,1.6f);}
        txt(label,x+19,y,w-18,24,13,enabled?fg:muted);
    };
    auto combo=[&](int id,Str label,int x,int y,int w,bool enable){
        hit(id,x,y,w,42,enable);
        c.rect(x,y,w,42,8,enable?white:0xf7f9fc,(enable && (id==hover||id==drop))?teal:edge);
        txt(label,x+12,y,w-46,42,14,enable?ink:muted);
        int a=x+w-22;c.line(a-5,y+18,a,y+23,muted,1.5f);c.line(a,y+23,a+5,y+18,muted,1.5f);
    };
    Config cfg;
    bool valid=config(cfg).empty();
    Config shown=running() || !valid || status!=L"待机"?applied:cfg;
    D2D1_GRADIENT_STOP stops[]={{0,ColorF(0x10233e)},{1,ColorF(0x124154)}};
    ID2D1GradientStopCollection* colors{};ID2D1LinearGradientBrush* bg{};
    c.rect(24,22,864,217,16,0x102b42);
    if(SUCCEEDED(c.target->CreateGradientStopCollection(stops,2,&colors)) &&
       SUCCEEDED(c.target->CreateLinearGradientBrush(LinearGradientBrushProperties(Point2F(24,22),Point2F(888,230)),colors,&bg)))
        c.target->FillRoundedRectangle(RoundedRect(RectF(24,22,888,239),16,16),bg);
    release(bg);release(colors);
    c.line(59,45,59,57,aqua,2);c.line(53,51,59,57,aqua,2);c.line(59,57,65,51,aqua,2);
    c.line(51,59,51,63,aqua,2);c.line(51,63,67,63,aqua,2);c.line(67,63,67,59,aqua,2);
    txt(L"下载概览",78,38,200,30,16,white,1);
    Str state=probing?L"检测中":retry.empty()?status:L"重连中";
    int sw=34+int(state.size())*12;
    c.rect(862-sw,42,sw,25,13,0x2b5365);c.rect(872-sw,51,7,7,4,bad?0xff9776:busy()?aqua:0x95b6cb);
    txt(state,886-sw,42,sw-24,25,12,white);
    txt(L"实时速度",50,83,210,24,13,0xb6cfdf);
    txt(L"已接收",327,83,220,24,13,0xb6cfdf);
    txt(L"剩余时间",603,83,240,24,13,0xb6cfdf);
    wchar_t b[64];swprintf(b,64,L"%.2f Mbps",speed);
    txt(b,50,106,272,42,29,aqua,2);
    txt(sizeText(double(total)),327,106,270,42,29,white,2);
    txt(shown.remaining(elapsed),603,106,255,42,shown.seconds?29:24,white,2);
    c.chart(points,elapsed,shown.mbps);
    txt(L"已运行 "+timeText(floor(elapsed))+L"    ·    重试 "+to_wstring(retries)+L" 次    ·    切换 "+to_wstring(switched)+L" 次",50,199,560,26,12,0xc3dae7);
    txt(shown.mode(),620,199,242,26,12,0xc3dae7,0,2);

    if(overviewOnly){
        if(FAILED(c.target->EndDraw())){c.discard();redraw();}
        return;
    }
    c.rect(24,255,864,357,16,white,0xdde6f2);
    auto page=[&](int id,Str title,int x,int w){
        btn(id,title,x,274,w,35,tab==id?light:white,tab==id?0x00675e:muted,id==History||!busy()||mode==id,tab==id);
    };
    page(Online,L"测速节点",50,86);page(Custom,L"自定义直链",142,100);page(History,L"运行记录",248,90);
    c.line(50,325.5,862,325.5,0xe3ecf6);
    if(tab==History){
        btn(ResetLog,L"清空记录",778,274,84,35);
        txt(L"最近 80 条记录，仅在本次运行中保留",375,274,388,35,12,muted,0,2);
    }else{
        int x=tab==Online?686:778;
        txt(direct?(adapter.empty()?L"仅物理网卡":L"直连 · "+adapter):L"跟随系统分流",354,274,x-392,35,13,teal,0,2);
        c.line(x-19.5f,283,x-19.5f,300,0xdde6f2);
        box(Direct,L"仅物理网卡",x,279,86,direct,!busy());
        c.line(456.5,345,456.5,589,0xe3ecf6);
        if(tab==Online){
            auto& l=list();bool loading=bool(l.fetch.job);
            box(Fallback,L"故障切换",791,279,73,fallback,!busy()&&!loading&&l.nodes().size()>1);
            txt(L"数据源",50,343,160,24,13,ink,1);txt(L"节点分类",286,343,140,24,13,ink,1);
            combo(Provider,providers[providerOf(group)],50,374,222,!busy());
            combo(Category,groups[group].name,286,374,145,!busy());
            txt(L"测速节点",50,433,100,24,13,ink,1);
            Str count=to_wstring(l.raw.size())+L" 个节点";
            if(l.checked)count=to_wstring(l.good.size())+L" / "+to_wstring(l.raw.size())+L" 可用";
            Str counter=local()?count:l.stamp.empty()?L"尚未更新":count+L"   ·   "+l.stamp+L" 更新";
            txt(loading?L"正在更新…":counter,155,433,276,24,12,muted,0,2);
            Str empty=l.checked?L"暂无可用节点":loading?L"正在获取节点…":group==favoriteGroup?L"暂无收藏":L"请更新列表";
            bool selectable=!busy()&&!loading&&!l.nodes().empty();
            combo(Server,l.nodes().empty()?empty:l.nodes()[l.index].display(),50,464,301,selectable);
            bool saved=favoriteSelected();
            btn(Favorite,saved?(group==favoriteGroup?L"移除":L"已收藏"):L"＋ 收藏",359,464,72,42,
                saved?0xfff1d8:ice,saved?0x895504:teal,selectable);
            btn(Refresh,local()?L"全部节点":L"更新列表",50,521,80,35,ice,ink,!busy()&&!loading&&(!local()||l.checked));
            btn(Probe,probing?L"取消检测":l.checked?L"重新检测":L"检测节点",138,521,80,35,light,teal,!running()&&!loading&&!l.raw.empty()&&!cancelling);
            auto favCount=lists[favoriteGroup].raw.size();
            btn(LocalSwitch,group==favoriteGroup?L"经典节点":L"我的收藏 "+to_wstring(favCount),226,521,102,35,ice,ink,!busy());
            if(providerOf(group)==0 || group==favoriteGroup)
                box(Compat,L"HTTP 兼容",340,527,91,compat,!busy());
            else if(group==classicGroup)txt(L"HTTP 直链",330,521,101,35,12,muted,0,2);
            if(local())txt(group==classicGroup?L"内置列表  ·  无需联网更新":L"本机收藏  ·  最多 128 个",50,568,202,24,12,muted);
            else{
                txt(L"来源仓库",50,568,52,24,12,muted);
                hit(Link,102,568,group<8?185:165,24);
                c.text(groups[group].repo(),102,568,200,24,12,teal,0,0,true);
            }
            txt(probing?to_wstring(completed)+L" / "+to_wstring(l.raw.size())+L"  ·  "+to_wstring(passed.size())+L" 可用":l.checked?L"按耗时排序":L"节点未检测",295,568,136,24,12,muted,0,2);
        }else{
            txt(L"文件直链",50,343,160,24,13,ink,1);txt(L"HTTP / HTTPS",240,343,191,24,12,muted,0,2);
            c.rect(50,374,381,103,8,white,GetFocus()==field(Url)?teal:edge);
            btn(Paste,L"粘贴链接",50,492,84,35,light,teal,!busy());
            btn(Clear,L"清空",144,492,58,35,ice,ink,!busy());
            txt(L"仅使用此地址，文件读完后会重新请求。",50,536,381,29,12,muted);
        }
        txt(L"下载限速",481,343,140,24,13,ink,1);
        Config rate;
        bool ok=parseSettings(get(Rate),L"0",L"0",rate).empty();
        txt(ok?L"约 "+number(rate.mbps/8,4)+L" MB/s":L"请输入有效限速",627,343,235,24,12,ok?muted:red,0,2);
        auto input=[&](int id,int x,int y,int w,Str unit){
            c.rect(x,y,w,42,8,white,GetFocus()==field(id)?teal:edge);
            txt(unit,x+w-60,y,49,42,14,muted,0,2);
        };
        input(Rate,481,374,381,L"Mbps");
        for(int i=0;i<6;i++){
            bool selected=ok&&rates[i]==rate.mbps;
            btn(Fast+i,to_wstring(rates[i]),481+i*64,428,56,31,selected?light:ice,selected?teal:ink,!stopping,selected);
        }
        txt(L"运行时长",481,469,150,34,13,ink,1);txt(L"流量上限",678,469,150,34,13,ink,1);
        input(Minutes,481,505,183,L"分钟");input(Cap,678,505,183,L"GB");
        double estimate=cfg.seconds*cfg.mbps*125000;
        if(cfg.cap && (!estimate||estimate>cfg.cap))estimate=double(cfg.cap);
        txt(!valid?L"请检查下载设置":estimate?L"预计最多 "+sizeText(estimate)+L"   ·   时长填 0 不限时":L"不限时长和流量",481,560,290,24,12,valid?muted:red);
        box(Manual,L"仅手动停止",778,560,86,parseSettings(L"1",get(Minutes),get(Cap),rate).empty()&&!rate.seconds&&!rate.cap,true,teal);
    }
    txt(retry.empty()?note:retry,26,618,861,40,13,bad?red:muted);
    btn(Hide,L"收起到托盘",24,666,102,40,0xe2eaf4);
    txt(L"最小化后继续运行，关闭窗口时停止并退出。",142,666,400,40,12,muted);
    if(running())btn(Stop,stopping?L"停止中…":L"停止下载",590,664,128,44,red,white,!stopping,1);
    btn(Go,running()?L"应用修改":L"开始下载",730,664,158,44,teal,white,canGo(),1);
    if(FAILED(c.target->EndDraw())){c.discard();redraw();}
}
} // namespace flow
