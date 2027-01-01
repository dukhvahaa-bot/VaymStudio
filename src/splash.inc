// Startup artwork is generated locally. Only the original app icon is sampled.
namespace splash {
constexpr int W=800,H=450,S=2;
using Pixel=uint32_t;
struct Surface {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP image=nullptr;HGDIOBJ old=nullptr;Pixel* pixels=nullptr;
    int w,h;
    Surface(int width,int height):w(width),h(height){
        BITMAPINFO info{};auto& b=info.bmiHeader;b.biSize=sizeof(b);b.biWidth=w;b.biHeight=-h;
        b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        if(dc&&image)old=SelectObject(dc,image);
        if(!old){release();throw std::runtime_error("Startup graphics unavailable");}
        SetBkMode(dc,TRANSPARENT);
    }
    Surface(const Surface&)=delete;
    void release(){if(old)SelectObject(dc,old);if(image)DeleteObject(image);if(dc)DeleteDC(dc);}
    ~Surface(){release();}
    void type(int x,int y,int size,int weight,int align,COLORREF color,const std::wstring& string){
        auto f=CreateFontW(-size*S,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto previous=SelectObject(dc,f);SetTextAlign(dc,align|TA_TOP);SetTextColor(dc,color);
        TextOutW(dc,x*S,y*S,string.c_str(),int(string.size()));SelectObject(dc,previous);DeleteObject(f);
    }
    void blit(HDC target,int width,int height){
        SetStretchBltMode(target,HALFTONE);SetBrushOrgEx(target,0,0,nullptr);
        StretchBlt(target,0,0,width,height,dc,0,0,w,h,SRCCOPY);
    }
};
Pixel rgb(double r,double g,double b){
    return (int(std::clamp(r,0.,255.))<<16)|(int(std::clamp(g,0.,255.))<<8)|int(std::clamp(b,0.,255.));
}
void add(Pixel& p,double r,double g,double b){p=rgb(((p>>16)&255)+r,((p>>8)&255)+g,(p&255)+b);}
struct Art {
    Surface backdrop{W*S,H*S},frame{W*S,H*S};
    Art(){
        auto sq=[](double x){return x*x;};
        for(int j=0;j<H*S;++j)for(int i=0;i<W*S;++i){
            double x=i/double(W*S),y=j/double(H*S);
            double violet=std::exp(-13*sq(x-.39)-6*sq(y-.38));
            double blue=std::exp(-31*sq(x-.92)-14*sq(y-.68));
            double pink=std::exp(-28*sq(x-.07)-14*sq(y-.64));
            double halo=std::exp(-100*sq(x-.5)-43*sq(y-.3));
            backdrop.pixels[j*W*S+i]=rgb(7+30*violet+47*pink+32*halo,6+6*violet+33*blue+7*halo,20+55*violet+45*blue+43*pink+62*halo);
        }
        uint32_t seed=5921;
        auto random=[&](){seed=seed*1664525u+1013904223u;return (seed>>8)/16777216.;};
        for(int k=0;k<410;k++){
            int x=int(random()*(W*S-2)),y=int(random()*368*S);
            double a=10+85*random();
            for(int t=0;t<(k%7?1:4);t++)add(backdrop.pixels[(y+t/2)*W*S+x+t%2],a*.78,a*.78,a);
        }
        Surface logo(256,256);PatBlt(logo.dc,0,0,256,256,BLACKNESS);
        DrawIconEx(logo.dc,0,0,brand,256,256,0,nullptr,DI_NORMAL);GdiFlush();
        for(int y=40;y<167;y++)for(int x=32;x<224;x++){
            Pixel p=logo.pixels[256*y+x];
            int r=(p>>16)&255,g=(p>>8)&255,b=p&255;
            double mask=std::clamp((std::max({r,g,b})-48)/100.,0.,1.);
            double u=(x-128)*1.42+W,v=(y-104)*1.42+260;
            for(int yy=int(v);yy<int(v+1.42);yy++)for(int xx=int(u);xx<int(u+1.42);xx++){
                auto& d=backdrop.pixels[yy*W*S+xx];
                d=rgb(((d>>16)&255)*(1-mask)+r*mask,((d>>8)&255)*(1-mask)+g*mask,(d&255)*(1-mask)+b*mask);
            }
        }
        backdrop.type(32,23,12,650,TA_LEFT,RGB(211,202,247),L"V A Y M   A U D I O");
        backdrop.type(768,23,12,500,TA_RIGHT,RGB(184,181,222),L"0.9.1   /   x64");
        backdrop.type(400,179,59,700,TA_CENTER,RGB(251,249,255),L"VaymStudio");
        backdrop.type(400,258,11,600,TA_CENTER,RGB(195,184,243),L"M U S I C    P R O D U C T I O N");
        GdiFlush();
    }
    void draw(double time,int stage,bool ru){
        GdiFlush();std::copy_n(backdrop.pixels,W*H*S*S,frame.pixels);
        for(int x=0;x<W*S;++x){
            double t=x/double(W*S),u=2*t-1;
            double red=216*(1-t)+16,green=43+202*t*t,blue=240;
            double env=16+46*std::pow(std::abs(u),.85);
            for(int k=0;k<36;++k){
                double a=k/35.;
                double phase=14*t+time*1.35+2.6*a;
                double y=320+env*(.76*std::sin(phase)+.28*std::sin(phase*1.7-time-a*2.7))+
                    10*std::cos(time*.75+21*t+4*a);
                int iy=int(S*y);
                double intensity=(.10+.17*(1-a))*(.48+.52*std::abs(u));
                if(k==0||k==35||k==18)intensity=.8;
                double fade=std::clamp((394-y)/24.,0.,1.)*std::clamp((y-272+105*std::abs(u))/18.,0.,1.);
                intensity*=fade;
                for(int d=-2;d<=2;d++){
                    double f=intensity*std::max(0.,1-std::abs(iy+d-S*y)/2.);
                    add(frame.pixels[(iy+d)*W*S+x],red*f,green*f,blue*f);
                }
                if(k==0||k==35)for(int d=-24;d<=24;d++){
                    double f=.15*fade/(1+.08*d*d);
                    add(frame.pixels[(iy+d)*W*S+x],red*f,green*f,blue*f);
                }
            }
        }
        constexpr const wchar_t* labels[][2]={
            {L"Loading preferences",L"Загрузка настроек"},{L"Preparing the workspace",L"Подготовка рабочего пространства"},
            {L"Creating the session",L"Создание проекта"},{L"Analyzing audio",L"Анализ звука"},{L"Studio ready",L"Студия готова"}};
        frame.type(32,390,14,500,TA_LEFT,RGB(237,235,255),labels[stage][ru]);
        frame.type(768,390,13,600,TA_RIGHT,RGB(104,246,231),std::to_wstring(stage*25)+L" %");
        GdiFlush();
        for(int i=0;i<736*S;i++){
            double t=i/(736.*S);
            double glint=std::max(0.,1-std::abs(t-std::fmod(time*.67,1.3)+.15)*10);
            auto color=t<stage*.25?rgb(216*(1-t)+28+glint*65,52+188*t+glint*98,254):rgb(48,42,76);
            for(int j=0;j<3*S;j++)frame.pixels[(419*S+j)*W*S+32*S+i]=color;
        }
    }
};
bool skip=false;
Art* active=nullptr;
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PAINT){
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        if(active)active->frame.blit(dc,r.right,r.bottom);
        EndPaint(h,&ps);return 0;
    }
    if(m==WM_LBUTTONDOWN||m==WM_KEYDOWN||m==WM_CLOSE){skip=true;return 0;}
    return DefWindowProcW(h,m,wp,lp);
}
bool preview(){
    Art art;art.draw(.65,3,true);Surface bitmap(W,H);art.frame.blit(bitmap.dc,W,H);GdiFlush();
    if(bitmap.pixels[420*W+40]==bitmap.pixels[420*W+760])return false;
    BITMAPINFOHEADER b{};b.biSize=sizeof(b);b.biWidth=W;b.biHeight=-H;b.biPlanes=1;b.biBitCount=32;
    BITMAPFILEHEADER f{};f.bfType=0x4d42;f.bfOffBits=sizeof(f)+sizeof(b);f.bfSize=f.bfOffBits+4*W*H;
    std::ofstream out("SplashPreview.bmp",std::ios::binary);
    out.write((char*)&f,sizeof(f));out.write((char*)&b,sizeof(b));out.write((char*)bitmap.pixels,4*W*H);
    art.draw(1.6,4,false);return bool(out);
}
void start(HINSTANCE instance,bool test){
    Art art;auto screen=GetDC(nullptr);double dpi=GetDeviceCaps(screen,LOGPIXELSX)/96.;ReleaseDC(nullptr,screen);
    MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTOPRIMARY),&monitor);
    RECT r=monitor.rcWork;double scale=std::min({dpi,.9*(r.right-r.left)/W,.9*(r.bottom-r.top)/H});
    int w=int(W*scale),h=int(H*scale);
    WNDCLASSW c{};c.lpfnWndProc=proc;c.hInstance=instance;c.lpszClassName=L"VaymStartup";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    RegisterClassW(&c);
    auto popup=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW,c.lpszClassName,L"VaymStudio",WS_POPUP,
        (r.left+r.right-w)/2,(r.top+r.bottom-h)/2,w,h,nullptr,nullptr,instance,nullptr);
    if(!popup)throw std::runtime_error("Splash unavailable");
    struct Close { HWND h;~Close(){active=nullptr;DestroyWindow(h);} } close{popup};
    active=&art;auto clip=CreateRoundRectRgn(0,0,w+1,h+1,26,26);if(!SetWindowRgn(popup,clip,FALSE))DeleteObject(clip);
    auto begin=GetTickCount64();
    auto paint=[&](int stage,double opacity){
        art.draw((GetTickCount64()-begin)*.001,stage,russian);
        SetLayeredWindowAttributes(popup,0,BYTE(opacity*255),LWA_ALPHA);
        InvalidateRect(popup,nullptr,FALSE);UpdateWindow(popup);
    };
    paint(0,1);if(!test)ShowWindow(popup,SW_SHOW);UpdateWindow(popup);
    keys::init();theme(-1);keys::read(keys::path());paint(1,1);
    language(russian,false);DragAcceptFiles(window,TRUE);paint(2,1);
    std::atomic<int> stage{2};
    auto task=std::async(std::launch::async,[&](){
        auto session=demo();stage=3;auto levels=measureSession(session);
        return std::make_pair(std::move(session),levels);
    });
    ULONGLONG ready=0;bool revealed=false;
    for(;;){
        MSG message;
        while(PeekMessageW(&message,popup,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
        auto now=GetTickCount64();
        if(!ready&&task.wait_for(std::chrono::milliseconds(0))==std::future_status::ready){
            auto loaded=task.get();project=std::move(loaded.first);meters=loaded.second;pendingMeters=false;
            stage=4;ready=now;
        }
        if(skip){ShowWindow(popup,SW_HIDE);if(ready)break;}
        auto finish=std::max(begin+1650,ready+350);
        if(ready&&!test&&!skip&&!revealed&&now+250>=finish){
            // Draw the completed workspace behind the fading artwork.
            SetWindowPos(window,popup,0,0,0,0,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
            UpdateWindow(window);revealed=true;
        }
        if(ready&&now>=finish)break;
        if(!skip)paint(stage.load(),ready?std::min(1.,double(finish-now)/230):1.);
        Sleep(20);
    }
}
}
