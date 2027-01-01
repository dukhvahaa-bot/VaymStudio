namespace console {
HWND search,numeric;
WNDPROC oldEdit;
int offset=0,width=142,first=0,page=0,slot=0,tab=0,field=0,channel=0;
bool pinned=false,linked=false;
double scale=1;
std::wstring query;
struct Item {RECT box;int ch,id;};
std::vector<Item> items;
Item moving{};
std::vector<bool> hidden,link;
int armed=-1,writing=-1;
double baseline=0;
size_t lastFrame=SIZE_MAX;
std::optional<Rack> clipboard;
Insert single;
struct Setting {double db,pan;bool mute,solo;Effects fx;Strip strip;std::string name;std::vector<Knot> curve;};
struct Snapshot {Master master;std::vector<Setting> rows;};
std::vector<Snapshot> past,future;
std::optional<Snapshot> scenes[4];
Snapshot capture(){
    Snapshot a{project.master,{}};
    for(auto& t:project.tracks)a.rows.push_back({t.gainDb,t.pan,t.mute,t.solo,t.fx,t.strip,t.name,t.curve});
    return a;
}
void save(){
    if(past.size()>=32)past.erase(past.begin());
    past.push_back(capture());future.clear();dirty=true;
    mixUndo.reset();undo.reset();undoTake=false;removedTake.reset();redo=false;
}
bool compatible(const Snapshot& a){
    if(a.rows.size()!=project.tracks.size())return false;
    for(size_t i=0;i<a.rows.size();i++)if(a.rows[i].name!=project.tracks[i].name)return false;
    return true;
}
void restore(const Snapshot& a){
    if(!compatible(a))return;
    project.master=a.master;
    for(size_t i=0;i<a.rows.size();i++){
        auto& t=project.tracks[i];auto& r=a.rows[i];
        t.gainDb=r.db;t.pan=r.pan;t.mute=r.mute;t.solo=r.solo;t.fx=r.fx;t.strip=r.strip;t.curve=r.curve;
    }
    dirty=true;refreshGraph();update();
}
void history(bool forward){
    auto& from=forward?future:past;auto& to=forward?past:future;
    if(from.empty()||!compatible(from.back()))return;
    to.push_back(capture());restore(from.back());from.pop_back();
}
void clear(){
    past.clear();future.clear();for(auto& a:scenes)a.reset();
    armed=writing=-1;hidden.clear();link.clear();field=0;moving={};offset=first=0;
}
COLORREF tint(int i){return project.tracks[i].strip.color?project.tracks[i].strip.color:colors[i%6];}
constexpr int mainBus=-1;
int count(){return int(project.tracks.size());}
std::wstring name(int i){
    if(i==-1)return bi(L"Master",L"Мастер");
    if(i<0)return (i>=-5?bi(L"Group ",L"Группа "):L"FX ")+std::to_wstring(i>=-5?-1-i:-5-i);
    return wide(project.tracks[i].name);
}
Rack& rack(int i){return i==-1?project.master.rack:project.tracks.at(i).strip.rack;}
auto effect(int i){
    return std::array{L"—",bi(L"Gate",L"Гейт"),bi(L"Comp",L"Компр."),bi(L"De-ess",L"Деэссер"),bi(L"Drive",L"Сатур."),bi(L"Delay",L"Эхо"),L"EQ +3",bi(L"Limit",L"Лимит"),L"HP 80 Hz",L"LP 12 kHz",bi(L"Attack",L"Атака")}[i];
}
double db(double v){return 20*std::log10(std::max(.00001,v));}
std::wstring level(double x){return x<=-99?L"−∞":fmt(x);}
constexpr int volume=1,pan=2,trim=3,spread=4;
double value(int i,int id){
    if(i==-1)return project.master.outputDb;
    if(i<0)return project.master.buses[-2-i].db;
    auto& t=project.tracks.at(i);
    return id==volume?t.gainDb:id==pan?t.pan*100:id==trim?t.strip.trim:t.strip.width*100;
}
void set(int i,int id,double x){
    if(i==-1){bool enable=!project.master.enabled;project.master.enabled=true;project.master.outputDb=std::clamp(x,-24.,12.);if(enable&&player.active())refreshGraph();}
    else if(i<0)project.master.buses[-2-i].db=std::clamp(x,-60.,12.);
    else{
        double delta=x-value(i,id);
        for(int j=0;j<count();j++)if(i==j||(writing<0&&linked&&link.at(i)&&link.at(j))){
            auto& t=project.tracks[j];double v=value(j,id)+delta;
            if(id==volume)t.gainDb=std::clamp(v,-60.,12.);
            if(id==pan)t.pan=std::clamp(v,-100.,100.)/100;
            if(id==trim)t.strip.trim=std::clamp(v,-24.,24.);
            if(id==spread)t.strip.width=std::clamp(v,0.,200.)/100;
        }
    }
    publishMix();update();
}
void label(HDC d,int x,int y,int w,int h,std::wstring s,COLORREF c,HFONT font=nullptr){
    RECT r{x,y,x+w,y+h};SelectObject(d,font?font:small);SetTextColor(d,c);
    DrawTextW(d,s.c_str(),-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
}
void key(HDC d,int x,int y,int w,int h,std::wstring s,int ch,int id,bool on=false,COLORREF c=0){
    RECT r{x,y,x+w,y+h};
    block(d,r,on?(c?c:RGB(111,49,220)):RGB(32,26,54),on?(c?c:accent):line);
    label(d,x+2,y,w-4,h,s,on&&c?bg:ink);items.push_back({r,ch,id});
}
void meter(HDC d,int x,int y,int h,float v){
    double p=std::clamp((db(v)+60)/66.,0.,1.);
    for(int k=0;k<h;k+=5)fill(d,x,y+h-k-4,8,4,k>=h*p?RGB(40,38,61):k>h*.9?red:k>h*.76?gold:cyan);
}
void spectrum(HDC d,int x,int y,int w,int h,MixMeter* m){
    constexpr int n=1024;
    std::array<std::complex<double>,n> bins{};
    if(m){
        for(int i=0;i<n;++i)bins[i]=m->wave[i].load(std::memory_order_relaxed)*(.5-.5*std::cos(2*std::numbers::pi*i/n));
        for(int i=1,j=0;i<n;++i){
            int k=n/2;while(j&k){j^=k;k>>=1;}j^=k;
            if(i<j)std::swap(bins[i],bins[j]);
        }
        for(int len=2;len<=n;len*=2){
            auto step=std::polar(1.,-2*std::numbers::pi/len);
            for(int i=0;i<n;i+=len){
                std::complex<double> z=1;
                for(int k=0;k<len/2;++k){
                    auto a=bins[i+k],b=z*bins[i+k+len/2];
                    bins[i+k]=a+b;bins[i+k+len/2]=a-b;z*=step;
                }
            }
        }
    }
    block(d,{x,y,x+w,y+h},bg);
    for(int j=0;j<28;j++){
        int lo=int(std::pow(450.,j/28.)),hi=int(std::pow(450.,(j+1)/28.));
        double peak=0;for(int k=lo;k<std::max(lo+1,hi);k++)peak=std::max(peak,std::abs(bins[k])/256);
        int height=int((h-6)*std::clamp((db(peak)+84)/84,0.,1.));
        if(height)fill(d,x+3+j*(w-6)/28,y+h-3-height,3,height,j<20?cyan:gold);
    }
}
void strip(HDC d,int x,int w,int h,int i){
    auto t=i>=0?&project.tracks[i]:nullptr;auto& m=project.master;
    auto c=t?tint(i):i==-1?gold:accent;
    bool master=i==-1;
    int a=x+6,b=w-12,half=(b-4)/2;
    block(d,{x,62,x+w-2,h-7},master?RGB(37,27,32):RGB(18,15,34),selected==i?c:line);
    fill(d,x+1,63,w-4,4,c);
    label(d,a,69,b,25,(t?std::to_wstring(i+1)+L"  ":L"")+name(i),c,bold);
    items.push_back({{a,68,a+b,94},i,10});
    int y=98;
    if(t){
        key(d,a,y,b,23,t->strip.group?name(-1-t->strip.group):name(-1),i,11);y+=26;
        key(d,a,y,half,23,L"G "+fmt(t->strip.trim),i,trim);
        key(d,a+half+4,y,half,23,L"Ø",i,12,t->strip.invert);y+=26;
        key(d,a,y,half,23,L"P "+fmt(t->pan*100,0),i,pan);
        key(d,a+half+4,y,half,23,L"W "+fmt(t->strip.width*100,0),i,spread);y+=27;
        key(d,a,y,half,22,L"EQ",i,13,!t->fx.bypassEQ);key(d,a+half+4,y,half,22,L"e",i,14);y+=26;
    }else if(master){
        key(d,a,y,b,23,L"VaymMaster X",i,15,m.enabled,gold);y+=26;
        key(d,a,y,b,23,bi(L"Mono",L"Моно"),i,16,m.mono);y+=26;
        key(d,a,y,b,23,L"Max "+fmt(m.ceilingDb)+L" dB",i,17);y+=26;
        label(d,a,y,b,22,bi(L"Corr  ",L"Корр  ")+fmt(player.correlation.load(),2),gold);y+=27;
    }else{
        auto& bus=m.buses[-2-i];
        key(d,a,y,b,25,std::array{i<=-6?L"Room":bi(L"Dry",L"Сухой"),L"Room",L"Plate",L"Hall",L"Delay"}[bus.effect],i,18);
        y+=32;label(d,a,y,b,22,L"→ "+name(-1),muted);
        y+=28;key(d,a,y,b,24,L"M",i,5,bus.mute,red);y+=40;
    }
    if(i>=-1&&page){
        int rows=std::clamp((h-510)/25,1,6);
        for(int j=0;j<rows;j++){
            int k=slot+j;
            if(page==1&&k<16){
                auto p=rack(i)[k];
                key(d,a,y,b,22,std::to_wstring(k+1)+(p.post?L" ↑ ":L"  ")+effect(p.type),i,100+k,p.type&&!p.bypass);
            }else if(page==2&&t&&k<8){
                auto f=t->strip.sends[k];key(d,a,y,b,22,L"FX "+std::to_wstring(k+1)+L"  "+fmt(f.db),i,130+k,f.on);
            }else if(page==3&&t&&k<6){
                auto& f=t->fx;
                key(d,a,y,b,22,std::array{effect(1),effect(2),effect(3),effect(4),effect(5),bi(L"Reverb",L"Реверб")}[k],i,150+k,
                    std::array<bool,6>{f.gate,f.ratio>1,f.deess,f.drive>0,f.delayMix>0,f.space>0}[k]);
            }
            y+=25;
        }
    }
    float l=0,r=0,rms=0;bool clip=false;
    if(master){l=player.masterL;r=player.masterR;rms=player.masterRms;clip=player.masterClip;}
    if(t&&size_t(i)<player.levels.size()){auto& v=player.levels[i];l=v.peakL;r=v.peakR;rms=v.rms;clip=v.clip;}
    if(master&&page!=1&&h>=670){
        auto analyzer=player.mixStream?&player.mixStream->analyzer:nullptr;
        spectrum(d,a,210,b,54,analyzer);
        label(d,a,267,b,20,L"LUFS   M / S / I",muted);
        label(d,a,287,b,21,analyzer?level(analyzer->moment)+L"  "+level(analyzer->shortTerm)+L"  "+level(analyzer->integrated):L"—   —   —",cyan);
        label(d,a,308,b,21,L"TP  "+(analyzer?level(db(analyzer->truePeak)):L"—")+L" dBTP",gold);
    }
    if(t){
        int q=(b-9)/4;
        key(d,a,h-68,q,23,L"M",i,5,t->mute,red);key(d,a+q+3,h-68,q,23,L"S",i,6,t->solo,gold);
        key(d,a+2*q+6,h-68,q,23,L"R",i,7,t->strip.read,cyan);
        key(d,a+3*q+9,h-68,q,23,L"W",i,22,armed==i,red);
        key(d,a,h-41,b,23,bi(L"Link",L"Связать"),i,8,link[i]);
    }else if(master){
        key(d,a,h-68,b,23,bi(L"Auto Mix",L"Автомикс"),i,19);
        key(d,a,h-41,b,23,bi(L"Auto Master",L"Автомастеринг"),i,20);
    }
    int top=215+(page?25*std::clamp((h-510)/25,1,6):0),low=h-135;
    if(master&&page!=1&&h>=670)top=std::max(top,334);
    key(d,a,top,b,24,fmt(value(i,volume))+L" dB",i,9);
    top+=40;int len=low-top;
    if(i<-1&&player.mixStream){auto& v=player.mixStream->meters[-2-i];l=v.l;r=v.r;rms=v.rms;clip=v.clip;}
    if(master&&player.mixStream)clip=player.mixStream->meters[12].clip;
    {
        meter(d,a+2,top,len,l);meter(d,a+13,top,len,r);
        label(d,a,low+10,b,19,clip?L"CLIP":L"PK "+level(db(std::max(l,r)))+L"   RMS "+level(db(rms)),clip?red:muted);
        items.push_back({{a,low+8,a+b,low+31},i,21});
    }
    int cx=a+b/2;
    auto pos=[&](double v){return low-int(len*std::clamp((v+60)/72,0.,1.));};
    fill(d,cx-3,top,6,len,bg);
    int fy=pos(value(i,volume));fill(d,cx-2,fy,4,low-fy,c);
    for(int db:{12,6,0,-6,-12,-24,-36,-48,-60}){
        if(len<220&&(db==6||db==-6))continue;
        int py=pos(db);fill(d,cx+17,py,6,1,db?line:ink);
        label(d,cx+23,py-9,28,18,std::to_wstring(db),db?muted:ink);
    }
    block(d,{cx-15,fy-9,cx+16,fy+10},c,ink);fill(d,cx-13,fy,27,2,bg);
    items.push_back({{cx-19,top,cx+20,low+1},i,volume});
}
int visibleRows=1;
void draw(HDC d,int w,int h){
    SetBkMode(d,TRANSPARENT);items.clear();hidden.resize(count());link.resize(count());
    fill(d,0,0,w,h,bg);shade(d,0,0,w,55,RGB(56,24,106),RGB(12,28,47));
    text(d,14,16,L"VAYM  MixConsole",cyan,bold);
    int x=192;
    auto tool=[&](int size,std::wstring s,int id,bool active=false){key(d,x,13,size,29,s,-1,id,active);x+=size+4;};
    tool(32,L"‹",30);tool(32,L"›",31);tool(30,L"−",32);tool(30,L"+",33);
    tool(92,bi(L"Inserts",L"Вставки"),34,page==1);tool(82,bi(L"Sends",L"Посылы"),35,page==2);
    tool(76,bi(L"Strip",L"Канал"),36,page==3);tool(28,L"↑",37);tool(28,L"↓",38);
    tool(62,L"Q-Link",39,linked);tool(63,bi(L"Pin",L"Поверх"),40,pinned);
    if(w>990){tool(55,bi(L"Play",L"Пуск"),41);tool(55,bi(L"Stop",L"Стоп"),42);}
    block(d,{7,62,185,h-7},panel);
    key(d,13,70,78,26,bi(L"Tracks",L"Треки"),-1,43,tab==0);
    key(d,96,70,82,26,bi(L"Buses",L"Шины"),-1,44,tab==1);
    label(d,12,101,166,19,bi(L"Search",L"Поиск"),muted);
    first=std::clamp(first,0,std::max(0,count()-1));int y=154;
    visibleRows=std::max(1,(h-412)/26);
    for(int k=first;k<std::min(first+visibleRows,count());k++,y+=26)
        key(d,13,y,165,23,(hidden[k]?L"○  ":L"●  ")+name(k),k,45,k==selected);
    key(d,13,h-245,78,24,L"↑",-1,46);key(d,96,h-245,82,24,L"↓",-1,47);
    label(d,12,h-216,166,22,bi(L"Mix snapshots",L"Снимки микса"),accent,bold);
    for(int i=0;i<4;i++)key(d,13+42*i,h-188,39,26,std::wstring(1,wchar_t('A'+i)),-1,50+i,bool(scenes[i]));
    label(d,11,h-160,168,22,bi(L"Right click to overwrite",L"ПКМ — перезапись"),muted);
    key(d,13,h-133,78,25,L"↶ "+std::to_wstring(past.size()),-1,54);
    key(d,96,h-133,82,25,L"↷ "+std::to_wstring(future.size()),-1,55);
    label(d,10,h-102,170,23,bi(L"Enter value",L"Ввод значения"),cyan);
    key(d,13,h-44,165,26,bi(L"Apply",L"Применить"),-1,56);
    std::vector<int> list;
    for(int j=0;j<(tab?12:count());j++){
        int i=tab?-2-j:j;
        if(!tab&&hidden[i])continue;
        if(query.empty()||FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,name(i).c_str(),-1,query.c_str(),-1,nullptr,nullptr,nullptr,0)>=0)list.push_back(i);
    }
    int master=w-159,capacity=std::max(1,(master-192)/width);
    offset=std::clamp(offset,0,std::max(0,int(list.size())-capacity));
    for(int j=0;j<capacity&&offset+j<int(list.size());j++)strip(d,192+width*j,width,h,list[offset+j]);
    if(!tab&&query.empty()){
        for(int j=int(list.size());j<capacity&&j<int(list.size())+12;j++){
            int k=j-int(list.size());
            strip(d,192+width*j,width,h,k>=8?-6-(k-4):k%2?-6-k/2:-2-k/2);
        }
    }
    strip(d,master,154,h,-1);
}
int menu(std::vector<std::wstring> rows){
    auto h=CreatePopupMenu();int n=0;for(auto& row:rows)AppendMenuW(h,0,++n,row.c_str());
    POINT p;GetCursorPos(&p);int id=TrackPopupMenu(h,TPM_RETURNCMD,p.x,p.y,0,mixWindow,nullptr);
    DestroyMenu(h);return id;
}
void writePoint(){
    if(writing<0||writing>=count()||past.empty()||!player.active()||player.paused)return;
    auto& t=project.tracks[writing];
    auto pos=player.position.load(),start=size_t(t.startSeconds*rate);
    if(pos<start||pos-start>=t.audio.frames())return;
    size_t f=pos-start;
    if(lastFrame!=SIZE_MAX&&lastFrame<f&&f-lastFrame<240){
        setKnot(t,lastFrame,std::clamp(t.gainDb-baseline,-60.,12.));return;
    }
    if(lastFrame!=SIZE_MAX&&lastFrame<f){
        auto lo=std::upper_bound(t.curve.begin(),t.curve.end(),lastFrame,[](size_t n,Knot k){return n<k.frame;});
        auto hi=std::lower_bound(lo,t.curve.end(),f,[](Knot k,size_t n){return k.frame<n;});
        t.curve.erase(lo,hi);
    }
    lastFrame=f;setKnot(t,f,std::clamp(t.gainDb-baseline,-60.,12.));
}
void apply(){
    wchar_t buf[48]{};GetWindowTextW(numeric,buf,48);for(auto& c:buf)if(c==',')c='.';
    wchar_t* end;double v=wcstod(buf,&end);
    if(end==buf||*end||!std::isfinite(v)||channel>=count()||!field)return;
    save();set(channel,field,v);finishMix();
    SetFocus(mixWindow);
}
void selectNumber(int i,int id){
    field=id;channel=i;SetWindowTextW(numeric,fmt(value(i,id),2).c_str());SetFocus(numeric);SendMessageW(numeric,EM_SETSEL,0,-1);
}
void click(Item it,bool right,bool twice){
    int i=it.ch,id=it.id;auto& m=project.master;
    if(i>=count())return;hidden.resize(count());link.resize(count());
    if(i>=0)selected=i;
    auto t=i>=0?current():nullptr;
    if(id==9)id=volume;
    if(id<=4){
        if(twice){save();set(i,id,id==spread?100:0);finishMix();}
        else selectNumber(i,id);
    }else if(id>=100&&id<116){
        auto& r=rack(i);auto& p=r[id-100];
        if(right){
            int a=menu({bi(L"Bypass",L"Обход"),bi(L"Pre / Post fader",L"До / после фейдера"),bi(L"Copy",L"Копировать"),bi(L"Paste",L"Вставить"),bi(L"Copy chain",L"Копировать цепь"),bi(L"Paste chain",L"Вставить цепь"),bi(L"Remove",L"Удалить"),bi(L"Save rack preset",L"Сохранить цепь"),bi(L"Load rack preset",L"Загрузить цепь")});
            if(a==8||a==9){
                int n=menu({L"A",L"B",L"C",L"D"});if(!n)return;
                auto file=languageFile();if(file.empty())return;
                auto key=std::to_wstring(n);
                if(a==8){
                    std::filesystem::create_directories(file.parent_path());
                    std::wstring data;
                    for(auto v:r)data+=wchar_t('A'+v.type+11*v.post+22*v.bypass);
                    if(!WritePrivateProfileStringW(L"Racks",key.c_str(),data.c_str(),file.c_str()))throw std::runtime_error("Preset");
                }else{
                    wchar_t data[40]{};
                    if(GetPrivateProfileStringW(L"Racks",key.c_str(),L"",data,40,file.c_str())!=16){MessageBeep(MB_ICONWARNING);return;}
                    Rack next{};
                    for(int j=0;j<16;++j){int code=data[j]-'A';if(code<0||code>=44)return;next[j]={code%11,code>=22,bool(code/11%2)};}
                    save();r=next;if(i==-1)m.enabled=true;refreshGraph();update();
                }
                return;
            }
            if(a==3){single=p;return;}if(a==5){clipboard=r;return;}if(!a||(a==6&&!clipboard))return;
            save();if(a==1)p.bypass=!p.bypass;if(a==2)p.post=!p.post;if(a==4)p=single;if(a==6)r=*clipboard;if(a==7)p={};
        }else{
            std::vector<std::wstring> rows;for(int j=0;j<=10;j++)rows.push_back(effect(j));
            int a=menu(rows);if(!a)return;save();p={a-1,false,p.post};
        }
        if(i==-1)m.enabled=true;refreshGraph();
    }else if(id>=130&&id<138){
        auto& f=t->strip.sends[id-130];
        int a=menu({f.on?bi(L"Disable",L"Отключить"):bi(L"Enable",L"Включить"),f.pre?L"→ Post":L"→ Pre",L"−6 dB",L"+6 dB",L"−1 dB",L"+1 dB",L"Pan L",L"Pan C",L"Pan R"});
        if(!a)return;save();f.on=a==1?!f.on:true;
        if(a==2)f.pre=!f.pre;if(a>=3&&a<=6)f.db=std::clamp(f.db+std::array{-6,6,-1,1}[a-3],-60.,12.);
        if(a>=7)f.pan=a-8;refreshGraph();
    }else if(id>=150){
        save();action(std::array{NoiseGate,Comp,DeEss,Sat,Delay,Spaces}[id-150]);
    }else switch(id){
    case 5:case 6:save();if(!t){auto& b=m.buses[-2-i];b.mute=!b.mute;publishMix();finishMix();}
        else{bool v=id==5?!t->mute:!t->solo;for(int j=0;j<count();j++)if(i==j||(linked&&link[i]&&link[j]))(id==5?project.tracks[j].mute:project.tracks[j].solo)=v;publishMix();finishMix();}break;
    case 22:armed=armed==i?-1:i;break;
    case 7:save();t->strip.read=!t->strip.read;refreshGraph();break;
    case 8:link[i]=!link[i];break;
    case 10:if(right&&t){
        static COLORREF custom[16]{};CHOOSECOLORW cc{sizeof(cc)};cc.hwndOwner=mixWindow;cc.rgbResult=tint(i);cc.lpCustColors=custom;cc.Flags=CC_RGBINIT|CC_FULLOPEN;
        if(ChooseColorW(&cc)){save();t->strip.color=cc.rgbResult;}
    }break;
    case 11:{int a=menu({name(-1),name(-2),name(-3),name(-4),name(-5)});if(a){save();t->strip.group=a-1;refreshGraph();}break;}
    case 12:save();t->strip.invert=!t->strip.invert;publishMix();finishMix();break;
    case 13:action(EqOpen);break;
    case 14:action(Channel);break;
    case 15:save();action(MasterToggle);break;
    case 16:save();m.mono=!m.mono;refreshGraph();break;
    case 17:save();action(right?MasterCeilMinus:MasterCeilPlus);break;
    case 18:{int a=menu({L"Room",L"Plate",L"Hall",L"Delay",i<=-6?L"Reset":L"Dry"});if(a){save();m.buses[-2-i].effect=a%5;refreshGraph();}break;}
    case 19:save();action(AutoMix);break;case 20:save();action(AutoMaster);break;
    case 21:if(i<0){if(player.mixStream)player.mixStream->meters[i==-1?12:-2-i].clip=false;}else if(i<int(player.levels.size()))player.levels[i].clip=false;break;
    case 30:--offset;break;case 31:++offset;break;
    case 32:width=std::max(116,width-12);break;case 33:width=std::min(212,width+12);break;
    case 34:case 35:case 36:page=page==id-33?0:id-33;slot=0;break;
    case 37:slot=std::max(0,slot-1);break;case 38:slot=std::min(page==1?15:page==2?7:5,slot+1);break;
    case 39:linked=!linked;break;
    case 40:pinned=!pinned;SetWindowPos(mixWindow,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE);break;
    case 41:action(Play);break;case 42:action(Stop);break;
    case 43:case 44:tab=id-43;offset=0;break;
    case 45:if(right)link[i]=!link[i];else hidden[i]=!hidden[i];break;
    case 46:first=std::max(0,first-visibleRows);break;case 47:first=std::max(0,std::min(count()-1,first+visibleRows));break;
    case 50:case 51:case 52:case 53:{auto& a=scenes[id-50];if(right||!a||!compatible(*a))a=capture();else{save();restore(*a);}break;}
    case 54:history(false);break;case 55:history(true);break;case 56:apply();break;
    }
    update();
}
void persist(){
    if(!mixWindow||hiddenTest)return;
    WINDOWPLACEMENT wp{sizeof(wp)};GetWindowPlacement(mixWindow,&wp);auto r=wp.rcNormalPosition;
    auto file=languageFile();if(file.empty())return;
    std::error_code ec;std::filesystem::create_directories(file.parent_path(),ec);
    int k=0;
    for(int v:std::array<int,7>{int(r.left),int(r.top),int(r.right-r.left),int(r.bottom-r.top),width,page,int(pinned)})
        WritePrivateProfileStringW(L"MixConsole",std::to_wstring(k++).c_str(),std::to_wstring(v).c_str(),file.c_str());
}
LRESULT CALLBACK editProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_KEYDOWN&&(wp==VK_ESCAPE||wp==VK_RETURN)){
        if(wp==VK_RETURN&&h==numeric)SendMessageW(mixWindow,WM_COMMAND,56,0);
        SetFocus(mixWindow);return 0;
    }
    return CallWindowProcW(oldEdit,h,msg,wp,lp);
}
int GetDpiForSystemValue(){auto dc=GetDC(nullptr);int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);return dpi;}
void layout(HWND h){
    RECT r;GetClientRect(h,&r);
    if(!search)return;
    scale=std::max(.5,std::min({GetDpiForSystemValue()/96.,r.right/835.,r.bottom/570.}));
    MoveWindow(search,int(14*scale),int(122*scale),int(162*scale),int(25*scale),TRUE);
    MoveWindow(numeric,int(14*scale),r.bottom-int(75*scale),int(162*scale),int(25*scale),TRUE);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    try{
    POINT pt{LONG(short(LOWORD(lp))/scale),LONG(short(HIWORD(lp))/scale)};
    auto hit=[&](){for(auto a:items)if(PtInRect(&a.box,pt))return a;return Item{};};
    switch(msg){
    case WM_GETMINMAXINFO:reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={860,620};return 0;
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:if(wp!=SIZE_MINIMIZED)layout(h);InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;auto dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        if(r.right&&r.bottom){
            auto mem=CreateCompatibleDC(dc);auto bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);auto old=SelectObject(mem,bmp);
            auto state=SaveDC(mem);SetMapMode(mem,MM_ANISOTROPIC);SetWindowExtEx(mem,1000,1000,nullptr);SetViewportExtEx(mem,int(scale*1000),int(scale*1000),nullptr);
            draw(mem,int(r.right/scale),int(r.bottom/scale));RestoreDC(mem,state);
            BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);
        }EndPaint(h,&ps);return 0;}
    case WM_COMMAND:
        if(LOWORD(wp)==56&&!player.recording())apply();
        if(HWND(lp)==search&&HIWORD(wp)==EN_CHANGE){wchar_t txt[256]{};GetWindowTextW(search,txt,256);query=txt;offset=0;update();}
        return 0;
    case WM_MOUSEWHEEL:offset+=short(HIWORD(wp))>0?-1:1;update();return 0;
    case WM_LBUTTONDBLCLK:case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:{
        SetFocus(h);auto a=hit();if(!a.id||a.ch>=count()||player.recording())return 0;
        if(msg==WM_LBUTTONDOWN&&(a.id==volume||(a.id>=100&&a.id<116))){
            moving=a;SetCapture(h);
            if(a.id==volume){if(a.ch>=0)selected=a.ch;save();
                if(a.ch>=0&&armed==a.ch&&player.active()&&!player.paused&&current()->strip.read){
                    writing=a.ch;baseline=current()->gainDb;lastFrame=SIZE_MAX;SetTimer(h,2,40,nullptr);
                }
                SendMessageW(h,WM_MOUSEMOVE,MK_LBUTTON,lp);}
        }else if(msg!=WM_LBUTTONDBLCLK||a.id<=4||a.id==9)click(a,msg==WM_RBUTTONDOWN,msg==WM_LBUTTONDBLCLK);
        return 0;}
    case WM_TIMER:if(wp==2){writePoint();update();}return 0;
    case WM_MOUSEMOVE:if(moving.id==volume){
        auto r=moving.box;set(moving.ch,volume,12.-72.*(pt.y-r.top)/std::max(1L,r.bottom-r.top-1));writePoint();
    }return 0;
    case WM_LBUTTONUP:case WM_CAPTURECHANGED:if(moving.id){
        auto a=moving;moving={};if(GetCapture()==h)ReleaseCapture();
        if(a.id==volume){
            if(writing>=0){
                KillTimer(h,2);writePoint();
                if(writing<count())project.tracks[writing].gainDb=baseline;
                writing=-1;refreshGraph();
            }else finishMix();
        }
        else if(msg==WM_LBUTTONUP){
            auto b=hit();if(b.id>=100&&b.id<116){
                if(a.id==b.id&&a.ch==b.ch)click(a,false,false);
                else{save();auto& src=rack(a.ch)[a.id-100];auto& dest=rack(b.ch)[b.id-100];
                    if(a.ch!=b.ch||wp&MK_CONTROL)dest=src;else std::swap(src,dest);
                    if(b.ch==-1)project.master.enabled=true;refreshGraph();}
            }
        }
        update();
    }return 0;
    case WM_SYSKEYDOWN:case WM_KEYDOWN:
        if(moving.id)return 0;
        if(wp==VK_ESCAPE){SendMessageW(h,WM_CLOSE,0,0);return 0;}
        if(keys::dispatch(h,keys::currentKey(wp,lp),lp&(1LL<<30)))return 0;
        return DefWindowProcW(h,msg,wp,lp);
    case WM_CLOSE:persist();ShowWindow(h,SW_HIDE);update();return 0;
    case WM_DESTROY:mixWindow=search=numeric=nullptr;return 0;
    }
    }catch(...){status=bi(L"Mixer operation failed",L"Ошибка микшера");update();return 0;}
    return DefWindowProcW(h,msg,wp,lp);
}
void toggle(){
    if(!mixWindow){
        auto instance=GetModuleHandleW(nullptr);WNDCLASSW c{};c.style=CS_DBLCLKS;c.hInstance=instance;c.hIcon=brand;
        c.lpfnWndProc=proc;c.lpszClassName=L"VaymMixConsole";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&c);
        auto get=[](int k,int v){return int(GetPrivateProfileIntW(L"MixConsole",std::to_wstring(k).c_str(),v,languageFile().c_str()));};
        int x=get(0,40),y=get(1,36),w=std::clamp(get(2,1180),860,10000),h=std::clamp(get(3,760),620,6000);
        if(!MonitorFromPoint({x+32,y+16},MONITOR_DEFAULTTONULL)){x=30;y=25;}
        width=std::clamp(get(4,142),116,212);page=std::clamp(get(5,3),0,3);pinned=get(6,0)!=0;
        mixWindow=CreateWindowExW(pinned?WS_EX_TOPMOST:0,c.lpszClassName,L"Vaym MixConsole",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,x,y,w,h,nullptr,nullptr,instance,nullptr);
        if(!mixWindow)throw std::runtime_error("MixConsole");
        auto edit=[&](){return CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,0,0,1,1,mixWindow,nullptr,instance,nullptr);};
        search=edit();numeric=edit();oldEdit=(WNDPROC)SetWindowLongPtrW(search,GWLP_WNDPROC,LONG_PTR(editProc));
        SetWindowLongPtrW(numeric,GWLP_WNDPROC,LONG_PTR(editProc));layout(mixWindow);
    }
    if(hiddenTest)return;
    if(IsWindowVisible(mixWindow)&&!IsIconic(mixWindow))SendMessageW(mixWindow,WM_CLOSE,0,0);
    else{ShowWindow(mixWindow,IsIconic(mixWindow)?SW_RESTORE:SW_SHOW);SetForegroundWindow(mixWindow);}
}
}
