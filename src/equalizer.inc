// Modeless channel EQ. The graph evaluates the same one-pole filters as Chain.
double& eqBand(Effects& e,int i){
    return i==0?e.lowDb:i==4?e.highDb:e.mids[i-1];
}
double response(Effects& e,double hz){
    using C=std::complex<double>;
    if(e.bypassEQ)return 0;
    auto z=std::polar(1.,-2*std::numbers::pi*hz/rate);
    C last=0,sum=1;
    double edges[]{250,650,1850,4500};
    for(int i=0;i<5;++i){
        C next=1;
        if(i<4){
            double p=std::exp(-2*std::numbers::pi*edges[i]/rate);
            next=(1.-p)/(1.-p*z);
        }
        sum+=(std::pow(10.,eqBand(e,i)/20)-1.)*(next-last);last=next;
    }
    return 20*std::log10(std::max(1e-8,std::abs(sum*Bell(e).response(z))));
}
constexpr int eqW=704,eqH=442;
int eqDrag=-1;
void drawEQ(HDC dc){
    fill(dc,0,0,eqW,eqH,eqBg);
    shade(dc,0,0,eqW,60,RGB(61,29,127),RGB(13,49,71));
    text(dc,20,13,L"VaymEQ",ink,title);
    auto t=current();
    if(!t){text(dc,20,85,bi(L"Select a track.",L"Выберите дорожку."),muted);return;}
    auto& fx=t->fx;
    RECT r{190,17,675,44};SelectObject(dc,bold);SetTextColor(dc,cyan);
    DrawTextW(dc,wide(t->name).c_str(),-1,&r,DT_SINGLELINE|DT_RIGHT|DT_END_ELLIPSIS);
    block(dc,{18,72,686,236},panel);
    for(int i=-12;i<=12;i+=6){
        int y=149-i*5;
        text(dc,26,y-8,std::to_wstring(i),muted,small);fill(dc,58,y,607,1,i?line:muted);
    }
    for(int i=0;i<4;++i){
        int x=58+202*i;fill(dc,x,85,1,128,line);
        text(dc,x-10,214,std::array{L"20",L"200",L"2k",L"20k"}[i],muted,small);
    }
    auto pen=CreatePen(PS_SOLID,2,fx.bypassEQ?muted:cyan);auto prior=SelectObject(dc,pen);
    for(int x=0;x<=606;++x){
        int y=149-int(5*std::clamp(response(fx,20*std::pow(10.,x/202.)),-13.,13.));
        if(x)LineTo(dc,58+x,y);else MoveToEx(dc,58,y,nullptr);
    }
    SelectObject(dc,prior);DeleteObject(pen);
    const wchar_t* labels[]{bi(L"Low",L"Низ"),bi(L"Low mid",L"Низ СЧ"),bi(L"Mid",L"Середина"),bi(L"Presence",L"Яркость"),bi(L"High",L"Верх")};
    for(int i=0;i<5;++i){
        int x=84+134*i;double value=eqBand(fx,i);
        COLORREF c=fx.bypassEQ?muted:colors[i];
        text(dc,x-27,244,labels[i],c,bold);
        fill(dc,x-3,275,6,84,line);
        int y=317-int(std::round(value*3.5));
        fill(dc,x-3,std::min(y,317),6,std::abs(y-317),c);
        fill(dc,x-22,317,44,1,muted);
        block(dc,{x-17,y-6,x+18,y+7},c,ink);
        text(dc,x-26,365,fmt(value)+bi(L" dB",L" дБ"),ink,small);
    }
    const wchar_t* buttons[]{bi(L"Bypass",L"Обход"),bi(L"Flat",L"Сброс"),bi(L"Vocal",L"Вокал"),bi(L"Warm",L"Тепло"),bi(L"Air",L"Воздух")};
    for(int i=0;i<5;++i){
        int x=20+134*i;
        block(dc,{x,394,x+126,426},i==0&&fx.bypassEQ?RGB(122,57,195):panel,i?line:accent);
        text(dc,x+38,401,buttons[i],i?ink:accent,bold);
    }
}
void setEqY(int y){
    if(eqDrag<0||!current())return;
    auto& fx=current()->fx;
    fx.bypassEQ=false;
    eqBand(fx,eqDrag)=std::clamp(std::round((317-y)/3.5*2)/2,-12.,12.);
    publishMix();update();
}
LRESULT CALLBACK eqProc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    int x=short(LOWORD(lp)),y=short(HIWORD(lp));
    switch(m){
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);auto mem=CreateCompatibleDC(dc);
        auto bmp=CreateCompatibleBitmap(dc,eqW,eqH);auto old=SelectObject(mem,bmp);
        drawEQ(mem);BitBlt(dc,0,0,eqW,eqH,mem,0,0,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);EndPaint(h,&ps);return 0;}
    case WM_SYSKEYDOWN:case WM_KEYDOWN:
        if(wp==VK_ESCAPE){ShowWindow(h,SW_HIDE);return 0;}
        if(keys::dispatch(h,keys::currentKey(wp,lp),lp&(1LL<<30)))return 0;
        return DefWindowProcW(h,m,wp,lp);
    case WM_LBUTTONDOWN:{
        if(!current()||player.recording()||drag.action||x<20||x>=686)return 0;
        int i=(x-20)/134;
        auto& fx=current()->fx;
        if(y>=268&&y<=365){
            rememberMix();eqDrag=i;SetCapture(h);setEqY(y);
        }else if(y>=394&&y<=426){
            rememberMix();
            if(i==0)fx.bypassEQ=!fx.bypassEQ;
            else{
                constexpr int preset[4][5]={{0,0,0,0,0},{-3,-2,1,3,2},{3,2,0,-1,-2},{0,-1,0,2,4}};
                for(int j=0;j<5;++j)eqBand(fx,j)=preset[i-1][j];
                fx.bypassEQ=false;
            }
            publishMix();finishMix();update();
        }return 0;}
    case WM_MOUSEMOVE:if(eqDrag>=0)setEqY(y);return 0;
    case WM_LBUTTONUP:if(eqDrag>=0)ReleaseCapture();return 0;
    case WM_CAPTURECHANGED:if(eqDrag>=0){eqDrag=-1;finishMix();update();}return 0;
    case WM_CLOSE:ShowWindow(h,SW_HIDE);return 0;
    case WM_DESTROY:eqWindow=nullptr;return 0;
    }
    return DefWindowProcW(h,m,wp,lp);
}
void openEQ(){
    if(!eqWindow){
        auto instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};cls.hInstance=instance;cls.lpfnWndProc=eqProc;cls.lpszClassName=L"VaymEQ";
        cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=brand;RegisterClassW(&cls);
        DWORD style=WS_CAPTION|WS_SYSMENU|WS_POPUP;
        RECT rect{0,0,eqW,eqH};AdjustWindowRect(&rect,style,FALSE);
        RECT pos{};GetWindowRect(window,&pos);
        eqWindow=CreateWindowW(cls.lpszClassName,(L"VaymEQ  "+keys::hint(EqOpen)).c_str(),style,pos.left+100,pos.top+100,
            rect.right-rect.left,rect.bottom-rect.top,window,nullptr,instance,nullptr);
        if(!eqWindow)throw std::runtime_error("Cannot open VaymEQ");
    }
    if(!hiddenTest){ShowWindow(eqWindow,SW_SHOW);SetForegroundWindow(eqWindow);}
}
