// Win32 panels, included inside the workspace namespace.
void toolsBar(HDC dc,int w){
    int x=14;
    auto tool=[&](int width,std::wstring name,int id,bool on=false){
        button(dc,x,84,width,28,name,id,on);x+=width+4;
    };
    tool(56,bi(L"Move",L"Сдвиг"),Pointer,!scissors);tool(50,bi(L"Cut",L"Резать"),Blade,scissors);
    tool(58,bi(L"Join",L"Склеить"),Glue);tool(58,bi(L"Redo",L"Повтор"),Redo);x+=8;
    tool(58,bi(L"Snap",L"Сетка"),Snap,snap);tool(28,L"−",TempoDown);
    text(dc,x+4,90,std::to_wstring(bpm)+L" BPM",cyan,small);x+=68;tool(28,L"+",TempoUp);x+=10;
    tool(32,L"‹",Earlier);tool(32,L"›",Later);
    tool(42,L"− X",ZoomOut);tool(42,L"+ X",ZoomIn);
    tool(42,L"− Y",Shorter);tool(42,L"+ Y",Taller);
    tool(60,player.paused?bi(L"Resume",L"Далее"):bi(L"Pause",L"Пауза"),Pause,player.paused);
    tool(54,bi(L"Loop",L"Цикл"),Loop,settings.loop);
    if(w>1270)text(dc,x+10,90,std::to_wstring(zoom)+L"×   /   "+std::to_wstring(rowHeight)+bi(L" px",L" пкс"),muted,small);
    x=w-299;if(w>=1150)tool(90,bi(L"Duplicate",L"Копия"),Duplicate);else x+=94;tool(82,bi(L"Mixer ",L"Микшер ")+keys::hint(ToggleMixer),ToggleMixer,mixWindow&&IsWindowVisible(mixWindow));
    tool(106,bi(L"Browser ",L"Браузер ")+keys::hint(ToggleBrowser),ToggleBrowser,showBrowser);
}
void browserPanel(HDC dc,int x,int top,int bottom){
    fill(dc,x,top,218,bottom-top,browserBg);
    int tab=x+4;
    for(auto label:{bi(L"Media",L"Медиа"),bi(L"Plugins",L"Плагины"),bi(L"Presets",L"Пресеты")}){
        int i=(tab-x-4)/71;
        button(dc,tab,top+4,68,31,label,Media+i,mediaTab==i);tab+=71;
    }
    int y=top+50;
    auto t=current();
    if(t){
        block(dc,{x+8,bottom-164,x+210,bottom-80},bg);
        waveform(dc,*t,x+14,bottom-156,188,47,colors[selected%colors.size()]);
        RECT titleBox{x+15,bottom-107,x+207,bottom-82};
        SelectObject(dc,small);SetTextColor(dc,muted);
        DrawTextW(dc,wide(t->name).c_str(),-1,&titleBox,DT_SINGLELINE|DT_END_ELLIPSIS);
    }
    if(mediaTab||files.empty()){
        if(!mediaTab){
            button(dc,x+9,y,200,34,bi(L"Open audio folder",L"Открыть папку аудио"),Folder);y+=43;
            button(dc,x+9,y,200,34,bi(L"Import WAV / MP3",L"Импорт WAV / MP3"),Import);y+=58;
        }
        if(!t){text(dc,x+12,y,bi(L"Select a track",L"Выберите дорожку"),muted,small);return;}
        if(mediaTab==2){
            for(auto p:patches){button(dc,x+9,y,200,34,bi(p.en,p.ru),p.id);y+=43;}
        }else{
            if(mediaTab==1){
                button(dc,x+9,y,200,30,L"VST3  x64",InsertFX);y+=36;
                button(dc,x+9,y,200,30,bi(L"All plugins",L"Все плагины"),Plugins);y+=36;
            }
            text(dc,x+12,y,bi(L"BUILT-IN EFFECTS",L"ВСТРОЕННЫЕ ЭФФЕКТЫ"),accent,small);y+=26;
            button(dc,x+9,y,200,30,L"VaymEQ   "+keys::hint(EqOpen),EqOpen);y+=36;
            button(dc,x+9,y,200,30,bi(L"Compressor",L"Компрессор"),Comp,t->fx.ratio>1);y+=36;
            button(dc,x+9,y,200,30,bi(L"Saturation",L"Сатурация"),Sat,t->fx.drive>0);y+=36;
            button(dc,x+9,y,200,30,bi(L"Delay",L"Задержка"),Delay,t->fx.delayMix>0);
        }
        button(dc,x+9,bottom-63,200,35,bi(L"Channel settings  ",L"Настройки канала  ")+keys::hint(Channel),Channel);
        return;
    }
    button(dc,x+9,y,200,28,bi(L"Choose folder",L"Выбрать папку"),Folder);y+=36;
    for(int i=firstFile;i<int(files.size())&&y+31<bottom-170;++i,y+=32){
        button(dc,x+6,y,206,29,files[i].filename().wstring(),FileRow,fileIndex==i);
        hits.back().channel=i;
    }
    button(dc,x+9,bottom-78,42,29,L"↑",FilesUp);
    button(dc,x+56,bottom-78,42,29,L"↓",FilesDown);
    text(dc,x+108,bottom-72,std::to_wstring(fileIndex+1)+L" / "+std::to_wstring(files.size()),muted,small);
    button(dc,x+9,bottom-40,94,30,previewing?bi(L"Stop sample",L"Стоп семпл"):bi(L"Preview",L"Слушать"),previewing?StopCue:Listen,previewing);
    button(dc,x+109,bottom-40,100,30,bi(L"+ Track",L"+ Трек"),AddFile);
}
void mixerPanel(HDC dc,int x,int top,int w,int h){
    fill(dc,x,top,w,h,mixerBg);
    shade(dc,x,top,w,32,RGB(55,34,111),RGB(18,47,75));
    text(dc,x+12,top+6,bi(L"VAYM MIXER",L"МИКШЕР"),ink,bold);
    text(dc,x+160,top+8,bi(L"Live mix    /    ",L"Живой микс    /    ")+keys::hint(EqOpen)+L"   VaymEQ",muted,small);
    button(dc,x+w-86,top+3,36,26,L"‹",ScrollUp);
    button(dc,x+w-44,top+3,36,26,L"›",ScrollDown);
    int slots=std::max(1,(w-128)/132);
    int width=std::min(204,(w-128)/std::max(1,std::min(slots,int(project.tracks.size())-scroll)));
    auto strip=[&](int px,int width,int i){
        bool master=i<0;
        auto t=master?nullptr:&project.tracks[i];
        COLORREF tint=master?gold:console::tint(i);
        int y=top+37,low=top+h-12;
        block(dc,{px,y,px+width-4,low+7},mixColor(bg,tint,10),i==selected?tint:line);
        fill(dc,px+6,y+2,width-16,3,tint);
        RECT titleBox{px+10,y+8,px+width-9,y+29};
        auto label=master?bi(L"Master",L"Мастер"):wide(t->name);
        SelectObject(dc,bold);SetTextColor(dc,tint);DrawTextW(dc,label.c_str(),-1,&titleBox,DT_SINGLELINE|DT_END_ELLIPSIS);
        if(t)hits.push_back({titleBox,Lane,i});
        int a=y+40,b=low-10;
        double db=t?t->gainDb:project.master.outputDb;
        double range=t?72.:36.;
        int fy=a+int(std::clamp((12.-db)/range,0.,1.)*(b-a));
        fill(dc,px+23,a,5,b-a,bg);fill(dc,px+23,fy,5,b-fy,tint);
        for(int k=0;k<=6;++k)fill(dc,px+9,a+(b-a)*k/6,k==2?10:6,1,muted);
        block(dc,{px+13,fy-6,px+39,fy+7},tint,ink);fill(dc,px+17,fy,18,1,bg);
        hits.push_back({{px+6,a-8,px+43,b+9},t?Fader:MasterFader,i});
        if(t&&width>=150){
            auto pk=player.active()&&size_t(i)<player.levels.size()?player.levels[i].peak.load():0.f;
            double norm=std::clamp(1.+std::log10(std::max(double(pk),1e-8))/3,0.,1.);
            int steps=(b-a)/6;
            for(int j=0;j<steps;++j)fill(dc,px+width-18,b-j*6,7,4,
                j>=norm*steps?line:j>steps*.92?red:j>steps*.72?gold:RGB(75,255,133));
        }
        int rx=px+47,rw=width-(t&&width>=150?72:59);
        text(dc,rx,y+32,fmt(db)+bi(L" dB",L" дБ"),ink,small);
        if(master){
            button(dc,rx,y+57,rw,27,project.master.enabled?bi(L"ON",L"Вкл"):bi(L"Bypass",L"Обход"),MasterToggle,project.master.enabled);
            text(dc,rx,low-22,bi(L"Output",L"Выход"),gold,small);
        }else{
            int py=y+63;
            fill(dc,rx,py,rw,3,line);fill(dc,rx+rw/2,py-4,1,11,muted);
            fill(dc,rx+int((t->pan+1)*.5*(rw-5)),py-4,5,11,tint);
            hits.push_back({{rx,py-9,rx+rw,py+10},Balance,i});
            if(low-y>=119){
                float pk=0,rms=0;
                if(player.active()&&size_t(i)<player.levels.size()){
                    pk=player.levels[i].peak.load();rms=player.levels[i].rms.load();
                }
                auto bar=[&](int y,float level,const wchar_t* label){
                    text(dc,rx,y-6,label,muted,small);
                    fill(dc,rx+20,y,rw-20,5,line);
                    int n=int((rw-20)*std::clamp(1.+std::log10(std::max(1e-8,double(level)))/3,0.,1.));
                    if(n)fill(dc,rx+20,y,n,5,level>1?red:tint);
                };
                bar(y+81,pk,L"P");
                if(low-y>=135)bar(y+97,rms,L"R");
            }
            button(dc,rx,low-27,rw/2-2,27,L"M",Mute,t->mute);hits.back().channel=i;
            button(dc,rx+rw/2+2,low-27,rw/2-2,27,L"S",Solo,t->solo);hits.back().channel=i;
        }
    };
    for(int j=0;j<slots&&j+scroll<int(project.tracks.size());++j)strip(x+j*width,width,j+scroll);
    strip(x+w-128,128,-1);
}
