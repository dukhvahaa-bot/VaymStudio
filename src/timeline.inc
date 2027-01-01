size_t cursorFrame=0,pointFrame=0,rangeStart=0,rangeEnd=0;
int rangeLane=-1,rowsTop=0,rowsBottom=0;
bool rangeTool=false;
std::optional<Track> cutBuffer;
size_t atTime(int x){
    return size_t(std::max(0.,origin+(x-timelineX)/scale)*rate+.5);
}
size_t localFrame(const Track& t,int x){
    auto start=size_t(t.startSeconds*rate),frame=atTime(x);
    return frame>start?std::min(t.audio.frames(),frame-start):0;
}
void locate(int x){
    if(player.recording())return;
    size_t end=0;
    for(auto& t:project.tracks)end=std::max(end,size_t(t.startSeconds*rate)+t.audio.frames()+tailFrames(t.fx));
    cursorFrame=end?std::min(end-1,atTime(x)):0;
    if(player.active())player.seek=cursorFrame;
    update();
}
int pointY(int y,int h,double db){
    int center=y+h/2;
    return center-int((db>0?db/12.:db/60.)*(h/2-11));
}
void drawCurve(HDC dc,const Track& t,int x,int y,int w,int h,int i){
    if(!t.audio.frames())return;
    auto px=[&](size_t f){return x+int(double(f)*scale/rate);};
    if(rangeLane==i){
        int l=px(std::min(rangeStart,rangeEnd)),r=px(std::max(rangeStart,rangeEnd));
        auto b=CreateHatchBrush(HS_BDIAGONAL,accent);RECT rect{l,y+5,r,y+h-6};
        SetBkMode(dc,TRANSPARENT);FillRect(dc,&rect,b);DeleteObject(b);
        fill(dc,l,y+4,2,h-10,ink);fill(dc,r,y+4,2,h-10,ink);
    }
    for(int width:{4,2}){
        auto pen=CreatePen(PS_SOLID,width,width==4?bg:gold);auto old=SelectObject(dc,pen);
        MoveToEx(dc,x,pointY(y,h,envelope(t,0)),nullptr);
        for(auto k:t.curve)LineTo(dc,px(k.frame),pointY(y,h,k.db));
        LineTo(dc,x+w-1,pointY(y,h,envelope(t,t.audio.frames()-1)));
        SelectObject(dc,old);DeleteObject(pen);
    }
    for(auto k:t.curve){
        int cx=px(k.frame),cy=pointY(y,h,k.db);
        block(dc,{cx-5,cy-5,cx+6,cy+6},gold,bg);
    }
}
bool editLine(const Hit& hit,POINT pt,bool menu){
    auto& t=project.tracks[hit.channel];if(!t.audio.frames()||player.recording())return false;
    auto f=std::min(localFrame(t,pt.x),t.audio.frames()-1);
    auto h=int(hit.r.bottom-hit.r.top)+2;
    if(!menu&&(rangeTool||GetKeyState(VK_SHIFT)<0)){
        rangeLane=selected;rangeStart=rangeEnd=localFrame(t,pt.x);
        drag=hit;drag.action=RangeDrag;SetCapture(window);update();return true;
    }
    bool onPoint=false;
    for(auto k:t.curve)if(std::abs(double(k.frame)-f)*scale/rate<=6&&std::abs(pt.y-pointY(hit.r.top,h,k.db))<=8){
        f=k.frame;onPoint=true;break;
    }
    if(!onPoint&&(menu||std::abs(pt.y-pointY(hit.r.top,h,envelope(t,f)))>5))return false;
    remember();rangeLane=-1;
    if(menu){
        std::erase_if(t.curve,[&](auto k){return k.frame==f;});refreshGraph();
    }else{
        pointFrame=f;initial=envelope(t,f);setKnot(t,f,initial);
        drag=hit;drag.action=PointDrag;changed=true;anchor=pt.y;
        SetCapture(window);
    }
    update();return true;
}
void editDrag(POINT pt){
    auto& t=project.tracks[drag.channel];
    if(drag.action==RangeDrag){
        rangeEnd=localFrame(t,pt.x);
        status=bi(L"Range: ",L"Фрагмент: ")+fmt(std::abs(double(rangeEnd)-rangeStart)/rate,3)+bi(L" s    ",L" с    ")+keys::hint(CutPart);
    }else{
        double half=(drag.r.bottom-drag.r.top+2)*.5-11;
        double v=(initial>=0?initial/12:initial/60)+(anchor-pt.y)/half;
        double db=std::round(std::clamp(v*(v>0?12:60),-60.,12.)*10)/10;
        setKnot(t,pointFrame,db);
        status=bi(L"Volume: ",L"Громкость: ")+fmt(db)+bi(L" dB",L" дБ");
    }
    update();
}
