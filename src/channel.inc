constexpr int channelWidth=700,channelHeight=624;
std::vector<Hit> channelHits;
void waveform(HDC,const Track&,int,int,int,int,COLORREF);
void parameter(HDC,int,int,int,const std::wstring&,const std::wstring&,int,int);
struct Setting {int id;const wchar_t* en;const wchar_t* ru;};
constexpr Setting patches[]{
    {Clean,L"Clean",L"Чистый звук"},{Vocal,L"Vocal",L"Вокал"},{Warm,L"Warm",L"Тепло"},
    {Punch,L"Punch",L"Атака"},{Air,L"Air",L"Воздух"},{ResetFX,L"Reset FX",L"Сброс эффектов"}};
void channelPanel(HDC dc){
    fill(dc,0,0,channelWidth,channelHeight,channelBg);
    shade(dc,0,0,channelWidth,63,RGB(81,27,161),RGB(14,32,70));
    text(dc,20,19,bi(L"CHANNEL",L"КАНАЛ"),ink,bold);
    auto t=current();
    if(!t){text(dc,20,90,bi(L"Select a track",L"Выберите дорожку"),muted);return;}
    auto tint=colors[selected%colors.size()];
    RECT titleBox{145,14,554,47};
    SelectObject(dc,title);SetTextColor(dc,tint);
    DrawTextW(dc,wide(t->name).c_str(),-1,&titleBox,DT_SINGLELINE|DT_END_ELLIPSIS);
    button(dc,559,15,120,33,bi(L"Samples",L"Семплы"),Samples);
    block(dc,{12,77,312,397},panel);
    block(dc,{323,77,496,397},panel);
    block(dc,{506,77,688,397},panel);
    text(dc,26,91,bi(L"Signal",L"Сигнал"),tint,bold);
    waveform(dc,*t,26,128,270,71,tint);
    parameter(dc,26,225,270,bi(L"Gain",L"Усиление"),fmt(t->gainDb)+bi(L" dB",L" дБ"),GainMinus,GainPlus);
    parameter(dc,26,266,270,bi(L"Pan",L"Панорама"),fmt(t->pan*100,0)+L"%",PanLeft,PanRight);
    button(dc,26,306,131,32,bi(L"Mute",L"Заглушить"),Mute,t->mute);
    button(dc,166,306,131,32,bi(L"Solo",L"Соло"),Solo,t->solo);
    button(dc,26,350,271,30,bi(L"Duplicate",L"Дублировать"),Duplicate);
    button(dc,335,87,149,32,bi(L"Effects",L"Эффекты"),FxRack);
    button(dc,335,132,149,34,L"VaymEQ  "+keys::hint(EqOpen),EqOpen,!t->fx.bypassEQ);
    button(dc,335,179,149,34,bi(L"Compressor",L"Компрессор"),Comp,t->fx.ratio>1);
    button(dc,335,226,149,34,bi(L"Saturation",L"Сатурация"),Sat,t->fx.drive>0);
    button(dc,335,273,149,34,bi(L"Delay",L"Задержка"),Delay,t->fx.delayMix>0);
    button(dc,335,350,149,30,bi(L"Undo",L"Отменить"),Undo);
    text(dc,520,91,bi(L"Presets",L"Пресеты"),gold,bold);
    int y=128;
    auto& fx=t->fx;
    button(dc,335,315,149,29,bi(L"Plugins",L"Плагины"),Plugins,true);
    button(dc,14,407,125,32,std::array{bi(L"Reverb",L"Реверб"),bi(L"Room",L"Комната"),bi(L"Plate",L"Пластина"),bi(L"Hall",L"Зал")}[fx.space],Spaces,fx.space!=0);
    button(dc,146,407,110,32,bi(L"De-esser",L"Деэссер"),DeEss,fx.deess);
    button(dc,263,407,92,32,bi(L"Gate",L"Гейт"),NoiseGate,fx.gate);
    button(dc,362,407,158,32,bi(L"Ratio  ",L"Сжатие  ")+fmt(fx.ratio,1)+L":1",Strength);
    button(dc,527,407,159,32,bi(L"Synth",L"Синтезатор"),Synth);
    text(dc,20,450,L"VaymEQ   "+fmt(fx.bellHz,0)+bi(L" Hz    ",L" Гц    ")+fmt(fx.bellDb)+bi(L" dB    Q ",L" дБ    Q ")+fmt(fx.q,2),cyan,bold);
    text(dc,403,452,bi(L"Drag • wheel Q • right-click reset",L"Тяните • колесо Q • ПКМ сброс"),muted,small);
    block(dc,{15,479,686,611},panel);
    for(int i=0;i<4;i++){int x=36+i*210;fill(dc,x,486,1,100,line);text(dc,x-10,591,std::array{L"20",L"200",L"2k",L"20k"}[i],muted,small);}
    fill(dc,36,536,630,1,line);
    auto pen=CreatePen(PS_SOLID,2,fx.bypassEQ?muted:cyan);auto prior=SelectObject(dc,pen);
    for(int x=0;x<=630;++x){
        int sy=536-int(4*std::clamp(response(fx,20*std::pow(10.,x/210.)),-12.,12.));
        if(x)LineTo(dc,x+36,sy);else MoveToEx(dc,36,sy,nullptr);
    }
    SelectObject(dc,prior);DeleteObject(pen);
    int nx=36+int(210*std::log10(fx.bellHz/20)),ny=536-int(fx.bellDb*4);
    block(dc,{nx-6,ny-6,nx+7,ny+7},gold,ink);
    for(auto p:patches){button(dc,518,y,158,33,bi(p.en,p.ru),p.id);y+=43;}
}
LRESULT CALLBACK channelProc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    static bool tracking=false;
    int x=short(LOWORD(lp)),y=short(HIWORD(lp));
    auto t=current();
    if(t&&!player.recording()&&!drag.action&&eqDrag<0){
        bool inside=x>=26&&x<=676&&y>=480&&y<=590;
        auto& fx=t->fx;
        if((m==WM_LBUTTONDOWN&&inside)||(m==WM_MOUSEMOVE&&tracking)){
            if(!tracking){rememberMix();tracking=true;SetCapture(h);}
            fx.bypassEQ=false;fx.bellHz=20*std::pow(10.,std::clamp(x-36,0,630)/210.);
            fx.bellDb=std::clamp((536-y)/4.,-12.,12.);publishMix();update();return 0;
        }
        if((m==WM_RBUTTONDOWN&&inside)||m==WM_MOUSEWHEEL){
            rememberMix();
            if(m==WM_RBUTTONDOWN){fx.bellDb=0;fx.bellHz=1600;fx.q=1;}
            else fx.q=std::clamp(fx.q*std::pow(1.15,short(HIWORD(wp))/120.),.25,12.);
            publishMix();finishMix();update();return 0;
        }
    }
    if(tracking&&(m==WM_LBUTTONUP||m==WM_CAPTURECHANGED)){
        tracking=false;if(GetCapture()==h)ReleaseCapture();
        publishMix();finishMix();update();return 0;
    }
    if(tracking&&m==WM_KEYDOWN)return 0;
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);auto mem=CreateCompatibleDC(dc);
        auto bmp=CreateCompatibleBitmap(dc,channelWidth,channelHeight);auto old=SelectObject(mem,bmp);
        channelHits.clear();hits.swap(channelHits);channelPanel(mem);hits.swap(channelHits);
        BitBlt(dc,0,0,channelWidth,channelHeight,mem,0,0,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(h,&ps);return 0;}
    case WM_LBUTTONDOWN:{
        POINT pt{short(LOWORD(lp)),short(HIWORD(lp))};
        for(auto hit:channelHits)if(PtInRect(&hit.r,pt)){action(hit.action);break;}
        return 0;}
    case WM_SYSKEYDOWN:case WM_KEYDOWN:
        if(wp==VK_ESCAPE){ShowWindow(h,SW_HIDE);return 0;}
        if(keys::dispatch(h,keys::currentKey(wp,lp),lp&(1LL<<30)))return 0;
        return DefWindowProcW(h,m,wp,lp);
    case WM_CLOSE:ShowWindow(h,SW_HIDE);return 0;
    case WM_DESTROY:channelWindow=nullptr;return 0;
    }
    return DefWindowProcW(h,m,wp,lp);
}
void openChannel(){
    if(!channelWindow){
        auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=channelProc;cls.lpszClassName=L"VaymChannel";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=brand;RegisterClassW(&cls);
        DWORD style=WS_CAPTION|WS_SYSMENU|WS_POPUP;
        RECT rect{0,0,channelWidth,channelHeight};AdjustWindowRect(&rect,style,FALSE);
        RECT pos{};GetWindowRect(window,&pos);
        channelWindow=CreateWindowW(cls.lpszClassName,bi(L"VaymStudio · Channel",L"VaymStudio · Канал"),style,
            pos.left+45,pos.top+60,rect.right-rect.left,rect.bottom-rect.top,window,nullptr,instance,nullptr);
        if(!channelWindow)throw std::runtime_error("Cannot open channel");
    }
    if(!hiddenTest){ShowWindow(channelWindow,SW_SHOW);SetForegroundWindow(channelWindow);}
}
