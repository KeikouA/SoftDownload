#include "app.hpp"
using namespace D2D1;
namespace flow {
namespace {
constexpr int ink=0x192f46,muted=0x64798d,teal=0x007e70,light=0xe5f6f1,ice=0xf1f5f8,
              edge=0xd7e1ea,white=0xffffff,aqua=0x60e6d2,red=0xb73442;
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
void Canvas::star(float x,float y,bool filled){
    ID2D1PathGeometry* path{};ID2D1GeometrySink* sink{};
    if(FAILED(factory->CreatePathGeometry(&path)))return;
    if(SUCCEEDED(path->Open(&sink))){
        for(int i=0;i<10;++i){
            float r=i%2?4.7f:9,angle=i*.62831853f;
            auto p=Point2F(x+sin(angle)*r,y-cos(angle)*r);
            if(!i)sink->BeginFigure(p,D2D1_FIGURE_BEGIN_FILLED);
            else sink->AddLine(p);
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);sink->Close();sink->Release();
        brush->SetColor(ColorF(filled?0xe4a12d:0x8295a7));
        if(filled)target->FillGeometry(path,brush);
        target->DrawGeometry(path,brush,1.4f);
    }
    path->Release();
}
void Canvas::chart(const std::deque<std::pair<double,double>>& values,double elapsed,double rate){
    for(float y:{88.5f,115.5f,142.5f})line(730,y,987,y,0x2c5360);
    if(values.empty()){line(730,142,987,142,aqua,2);return;}
    double peak=rate;
    for(auto p:values)peak=std::max(peak,p.second);
    float y=float(142-51*rate/peak);
    for(int i=730;i<984;i+=9)line(i,y,i+5,y,0x679ca9);
    ID2D1PathGeometry* path{};ID2D1GeometrySink* sink{};
    if(FAILED(factory->CreatePathGeometry(&path)))return;
    if(SUCCEEDED(path->Open(&sink))){
        auto pos=[&](auto p){return Point2F(float(730+257*std::clamp((p.first-std::max(0.,elapsed-60))/60.,0.,1.)),
                                            float(142-51*p.second/peak));};
        sink->BeginFigure(Point2F(730,143),D2D1_FIGURE_BEGIN_FILLED);
        for(auto p:values)sink->AddLine(pos(p));
        auto last=pos(values.back());
        sink->AddLine(Point2F(last.x,143));sink->EndFigure(D2D1_FIGURE_END_CLOSED);sink->Close();sink->Release();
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
    if(overviewOnly)area.bottom=px(188);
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
    auto toggle=[&](int id,Str label,int x,int y,int w,bool checked,bool enabled=true){
        hit(id,x,y,w,30,enabled);
        int color=enabled?(hover==id?teal:ink):muted;
        txt(label,x,y,w-38,30,13,color);
        int a=x+w-32;
        c.rect(a,y+6,32,18,9,checked?(enabled?teal:0x7fbaaf):0xc7d3dd);
        c.rect(a+(checked?16:2),y+8,14,14,7,white);
    };
    auto combo=[&](int id,Str label,int x,int y,int w,bool enable){
        hit(id,x,y,w,42,enable);
        c.rect(x,y,w,42,8,enable?white:0xf7f9fc,(enable && (id==hover||id==drop))?teal:edge);
        txt(label,x+12,y,w-46,42,14,enable?ink:muted);
        int a=x+w-22;c.line(a-5,y+18,a,y+23,muted,1.5f);c.line(a,y+23,a+5,y+18,muted,1.5f);
    };
    Config cfg,rate;
    bool valid=config(cfg).empty();
    Config shown=running() || !valid || status!=L"待机"?applied:cfg;
    D2D1_GRADIENT_STOP stops[]={{0,ColorF(0x10273e)},{1,ColorF(0x114651)}};
    ID2D1GradientStopCollection* colors{};ID2D1LinearGradientBrush* bg{};
    c.rect(24,20,992,157,18,0x102b42);
    if(SUCCEEDED(c.target->CreateGradientStopCollection(stops,2,&colors)) &&
       SUCCEEDED(c.target->CreateLinearGradientBrush(LinearGradientBrushProperties(Point2F(24,20),Point2F(1016,177)),colors,&bg)))
        c.target->FillRoundedRectangle(RoundedRect(RectF(24,20,1016,177),18,18),bg);
    release(bg);release(colors);
    c.line(60,43,60,55,aqua,2);c.line(54,49,60,55,aqua,2);c.line(60,55,66,49,aqua,2);
    c.line(52,57,52,61,aqua,2);c.line(52,61,68,61,aqua,2);c.line(68,61,68,57,aqua,2);
    txt(L"下载概览",79,36,96,30,17,white,1);
    Str state=probing?L"检测中":retry.empty()?status:L"重连中";
    int sw=35+int(state.size())*12;
    c.rect(161,39,sw,25,13,0x2b4a5c);c.rect(171,48,7,7,4,bad?0xff9776:busy()?aqua:0x95b6cb);
    txt(state,185,39,sw-24,25,12,white);
    txt(L"已运行 "+timeText(floor(elapsed))+L"     ·     重试 "+to_wstring(retries)+L" 次     ·     切换 "+to_wstring(switched)+L" 次",254,37,400,28,12,0xb9d0dd,0,2);
    txt(L"实时速度",51,79,210,24,13,0xb6cfdf);
    txt(L"已接收",284,79,195,24,13,0xb6cfdf);
    txt(L"剩余时间",487,79,145,24,13,0xb6cfdf);
    wchar_t b[64];swprintf(b,64,L"%.2f Mbps",speed);
    txt(b,50,101,231,47,speed>=1000?25:29,aqua,2);
    txt(sizeText(double(total)),283,101,200,47,29,white,2);
    txt(shown.remaining(elapsed),486,101,197,47,shown.seconds?29:24,white,2);
    c.line(693.5,43,693.5,151,0x305763);
    txt(L"近 60 秒",730,37,114,29,13,0xc3dae7);
    txt(L"限速 "+number(shown.mbps,3)+L" Mbps",840,37,147,29,12,0xc3dae7,0,2);
    c.chart(points,elapsed,shown.mbps);
    if(overviewOnly){
        if(FAILED(c.target->EndDraw())){c.discard();redraw();}
        return;
    }

    constexpr int rule=0xe5ecf2;
    c.rect(24,197,620,454,16,white,rule);
    c.rect(664,197,352,454,16,white,rule);
    c.line(25,256.5,643,256.5,rule);
    c.line(665,256.5,1015,256.5,rule);
    auto nav=[&](int id,Str title,int x,int w){
        bool enabled=id==History||!busy()||mode==id;
        hit(id,x,206,w,47,enabled);
        txt(title,x,206,w,43,15,tab==id || (hover==id&&enabled)?teal:enabled?muted:0xaab7c4,tab==id,1);
        if(tab==id)c.rect(x+6,254,w-12,3,1.5f,teal);
    };
    nav(Online,L"测速节点",42,72);nav(Custom,L"自定义直链",137,88);nav(History,L"运行记录",248,72);
    auto link=[&](int id,Str label,int x,int y,int w,bool enable=true){
        hit(id,x,y,w,32,enable);
        if(enable && id==hover)c.rect(x,y,w,32,7,ice);
        txt(label,x,y,w,32,13,enable?teal:0x99abba,0,1);
    };
    bool idle=!busy();
    if(tab==History){
        link(ResetLog,L"清空记录",530,211,92);
    }else if(tab==Online){
        auto& l=list();bool loading=bool(l.fetch.job);
        link(LocalSwitch,group==favoriteGroup?L"经典节点":L"我的收藏  "+to_wstring(lists[favoriteGroup].raw.size()),495,211,125,idle);
        txt(L"数据源",49,277,200,24,13,ink,1);
        txt(L"节点分类",365,277,210,24,13,ink,1);
        combo(Provider,providers[providerOf(group)],48,309,299,idle);
        combo(Category,groups[group].name,364,309,256,idle);
        txt(L"测速节点",49,372,130,24,13,ink,1);
        Str count=l.checked?to_wstring(l.good.size())+L" / "+to_wstring(l.raw.size())+L" 可用":to_wstring(l.raw.size())+L" 个节点";
        if(!local() && !l.stamp.empty())count+=L"    ·    "+l.stamp+L" 更新";
        txt(loading?L"正在更新…":count,188,372,432,24,12,muted,0,2);
        Str empty=l.checked?L"暂无可用节点":loading?L"正在获取节点…":group==favoriteGroup?L"暂无收藏":L"请更新列表";
        bool selectable=idle&&!loading&&!l.nodes().empty();
        combo(Server,l.nodes().empty()?empty:l.nodes()[l.index].display(),48,404,473,selectable);
        bool saved=favoriteSelected();
        hit(Favorite,533,404,87,42,selectable);
        c.rect(533,404,87,42,8,hover==Favorite?ice:white,edge);
        c.star(551,425,saved);
        txt(saved?(group==favoriteGroup?L"移除":L"已收藏"):L"收藏",565,404,51,42,13,selectable?ink:muted,0,1);
        btn(Probe,probing?L"取消检测":l.checked?L"重新检测":L"检测节点",48,470,110,39,light,teal,!running()&&!loading&&!l.raw.empty()&&!cancelling,1);
        if(!local()||l.checked)link(Refresh,local()?L"全部节点":L"更新列表",168,474,90,idle&&!loading);
        Str check=probing?to_wstring(completed)+L" / "+to_wstring(l.raw.size())+L"    ·    "+to_wstring(passed.size())+L" 可用":l.checked?L"按耗时排序":L"尚未检测";
        txt(check,300,470,320,39,13,muted,0,2);
        c.line(48,534.5,620,534.5,rule);
        toggle(Fallback,L"故障切换",48,550,113,fallback,idle&&!loading&&l.nodes().size()>1);
        if(providerOf(group)==0||group==favoriteGroup)toggle(Compat,L"HTTP 兼容",216,550,119,compat,idle);
        if(local())txt(group==classicGroup?L"本地内置   ·   100 MiB / 文件   ·   HTTP":L"收藏保存在本机，最多 128 个节点",48,591,510,34,12,muted);
        else{
            txt(L"来源仓库",48,591,60,34,12,muted);
            hit(Link,106,592,210,32);
            c.text(groups[group].repo(),106,591,295,34,12,teal,0,0,true);
        }
    }else{
        auto& g=playlist();auto ids=g.visible();
        bool has=!ids.empty();
        if(editing==Import){
            txt(L"添加到「"+g.name+L"」",48,272,450,34,16,ink,1);
            link(Paste,L"从剪贴板粘贴",505,273,115);
            c.rect(48,329,572,207,10,white,GetFocus()==field(Url)?teal:edge);
            txt(L"每行一个地址，重复项会自动跳过。",49,540,540,30,12,muted);
            link(CancelGroup,L"取消",400,587,85);
            btn(AddLink,L"添加到分组",494,582,126,42,teal,white,true,1);
        }else if(editing){
            bool deleting=editing==DeleteGroup;
            txt(deleting?L"删除分组":editing==NewGroup?L"新建分组":L"修改分组名称",48,282,558,35,18,ink,1);
            if(deleting){
                txt(L"确定删除「"+g.name+L"」？",48,347,560,36,16,ink,1);
                txt(L"本组 "+to_wstring(g.links.size())+L" 条直链及组内收藏将一起删除。",48,387,550,32,13,red);
            }else{
                txt(L"分组名称",48,342,560,25,13,muted);
                c.rect(48,381,572,45,8,white,GetFocus()==field(GroupName)?teal:edge);
                txt(editing==NewGroup?L"新分组默认记住直链，可随时关闭「记住本组」。":L"修改名称会保留本组的直链和收藏。",48,436,560,30,13,muted);
            }
            link(CancelGroup,L"取消",400,587,85);
            btn(AcceptGroup,deleting?L"确认删除":editing==NewGroup?L"创建分组":L"保存名称",494,582,126,42,deleting?red:teal,white,true,1);
        }else{
            if(has)btn(Import,g.draft.empty()?L"＋  添加直链":L"继续添加",504,209,116,36,light,teal,idle,1);
            // The folder heading selects groups. Less frequent commands live in the dropdown.
            hit(GroupChoice,45,268,188,39,idle);
            if(hover==GroupChoice)c.rect(43,268,187,39,7,ice);
            c.rect(49,280,10,7,2,teal);
            c.rect(49,283,20,13,3,teal);
            c.line(50,285,68,285,0x64b2a7,1);
            txt(g.name,78,267,123,40,15,ink,1);
            c.line(205,285,210,290,muted,1.5f);c.line(210,290,215,285,muted,1.5f);
            c.line(232.5,278,232.5,297,edge);
            link(NewGroup,L"新建分组",241,271,84,idle);
            if(has){
                link(FilterLinks,g.onlyFavorites?L"查看全部":L"只看收藏",432,271,84,idle);
                link(CheckLinks,probing?L"取消检测":L"检测直链",527,271,93,!running()&&!cancelling);
                const size_t start=page*perPage;
                for(size_t row=0;row<perPage && row+start<ids.size();++row){
                    size_t i=ids[start+row];int y=314+int(row)*52;
                    const auto& n=g.links[i];bool selected=i==g.selected;
                    auto ep=parseUrl(n.url);
                    if(!ep)continue;
                    auto path=ep->path.substr(0,ep->path.find(L'?'));
                    Str title=path.substr(path.rfind(L'/')+1);
                    if(title.empty())title=ep->host;
                    int id=Row+int(row);
                    bool hot=hover==id || hover==Star+int(row)||hover==Remove+int(row);
                    c.rect(42,y,584,49,8,selected?light:hot?ice:white);
                    hit(id,42,y,490,49,idle);
                    c.rect(56,y+18,14,14,7,white,selected?teal:0xb9c8d6);
                    if(selected)c.rect(59,y+21,8,8,4,teal);
                    txt(title,84,y+3,307,23,14,selected?0x086657:ink,selected);
                    txt(to_wstring(i+1)+L"   ·   "+(ep->secure?L"HTTPS":L"HTTP")+L"   ·   "+ep->host,84,y+24,326,20,11,muted);
                    Str state=n.ms<0?L"失效":n.ms?to_wstring(n.ms)+L" ms":L"未检测";
                    if(selected && running())state=retry.empty()?L"下载中":L"重连中";
                    txt(state,405,y,114,49,12,n.ms<0?red:n.ms||(selected&&running())?teal:muted,0,2);
                    hit(Star+int(row),535,y+8,36,34,idle);
                    hit(Remove+int(row),579,y+8,36,34,idle);
                    c.star(553,y+25,n.favorite);
                    int cross=hover==Remove+int(row)?red:0x8b9dae;
                    c.line(592,y+20,602,y+30,cross,1.5f);c.line(592,y+30,602,y+20,cross,1.5f);
                }
                int failures=0;for(auto i:ids)failures+=g.links[i].ms<0;
                Str count=to_wstring(ids.size())+L" 条直链"+(failures?L"   ·   "+to_wstring(failures)+L" 条失效":Str{});
                if(probing)count=L"正在检测   "+to_wstring(completed)+L" / "+to_wstring(linkQueue.size());
                txt(count,49,526,330,32,12,muted);
                size_t pages=(ids.size()+perPage-1)/perPage;
                if(pages>1){
                    link(PrevPage,L"上一页",439,526,64,page>0);
                    txt(to_wstring(page+1)+L" / "+to_wstring(pages),503,526,54,32,12,muted,0,1);
                    link(NextPage,L"下一页",557,526,64,page+1<pages);
                }
            }else{
                c.rect(306,342,56,56,18,light);
                c.rect(323,361,22,11,5,-1,teal);c.rect(316,369,22,11,5,-1,teal);
                txt(L"这个分组还没有直链",55,408,558,30,16,ink,1,1);
                txt(L"一次粘贴多个文件地址，每行一条",55,440,558,22,13,muted,0,1);
                btn(Import,g.draft.empty()?L"＋  添加直链":L"继续添加",264,478,140,40,light,teal,idle,1);
            }
            c.line(48,566.5,620,566.5,rule);
            txt(L"下载模式",48,581,74,43,13,ink,1);
            combo(PlayMode,playModes[int(g.mode)],120,582,170,idle);
            if(g.mode==Rotation::Timed){
                c.rect(305,582,104,42,8,white,GetFocus()==field(Seconds)?teal:edge);
                txt(L"秒",376,582,27,42,13,muted,0,1);
            }
            toggle(Remember,L"记住本组",507,588,113,g.remember,idle);
        }
    }

    txt(L"下载设置",689,205,156,44,16,ink,1);
    txt(shown.mode(),815,205,176,44,12,muted,0,2);
    txt(L"下载限速",689,270,138,24,13,ink,1);
    bool ok=parseSettings(get(Rate),L"0",L"0",rate).empty();
    txt(ok?L"约 "+number(rate.mbps/8,4)+L" MB/s":L"请输入有效限速",815,270,176,24,12,ok?muted:red,0,2);
    auto input=[&](int id,int x,int y,int w,Str unit){
        c.rect(x,y,w,42,8,white,GetFocus()==field(id)?teal:edge);
        txt(unit,x+w-60,y,49,42,13,muted,0,2);
    };
    input(Rate,689,301,302,L"Mbps");
    c.rect(689,353,302,34,8,ice);
    for(int i=0;i<6;i++){
        bool selected=ok&&rates[i]==rate.mbps;
        int x=690+50*i;
        hit(Fast+i,x,354,50,32,!stopping);
        if(selected || hover==Fast+i)c.rect(x+1,355,48,30,7,selected?white:light,selected?edge:-1);
        txt(to_wstring(rates[i]),x,354,50,32,13,selected?teal:muted,selected,1);
    }
    txt(L"运行时长",689,403,143,24,13,ink,1);
    txt(L"流量上限",850,403,140,24,13,ink,1);
    input(Minutes,689,435,142,L"分钟");input(Cap,850,435,141,L"GB");
    double estimate=cfg.seconds*cfg.mbps*125000;
    if(cfg.cap && (!estimate||estimate>cfg.cap))estimate=double(cfg.cap);
    txt(!valid?L"请检查下载设置":estimate?L"预计最多接收 "+sizeText(estimate)+L"    ·    填 0 取消限制":L"不限时长和流量",689,484,302,26,12,valid?muted:red);
    c.line(689,524.5,991,524.5,rule);
    toggle(Manual,L"仅手动停止",689,539,302,parseSettings(L"1",get(Minutes),get(Cap),rate).empty()&&!rate.seconds&&!rate.cap);
    toggle(Direct,L"仅物理网卡",689,583,302,direct,idle);
    txt(direct?(adapter.empty()?L"验证实际网卡":adapter):L"跟随系统分流",804,583,138,30,12,muted,0,2);
    txt(retry.empty()?note:retry,27,654,988,34,13,bad?red:muted);
    btn(Hide,L"收起到托盘",24,692,118,42,0xe2eaf4);
    txt(L"最小化后继续运行，关闭窗口时停止并退出。",159,692,440,42,12,muted);
    if(running())btn(Stop,stopping?L"停止中…":L"停止下载",683,690,135,46,red,white,!stopping,1);
    btn(Go,running()?L"应用修改":L"开始下载",836,690,180,46,teal,white,canGo(),1);
    if(FAILED(c.target->EndDraw())){c.discard();redraw();}
}
} // namespace flow
