// Mouse editing is one history operation per gesture.
void dragTo(POINT pt){
    if(!drag.action)return;
    if(drag.action==PointDrag||drag.action==RangeDrag){editDrag(pt);return;}
    try{
        if(!changed){
            if(drag.action==Clip&&std::abs(pt.x-anchor)<3)return;
            if(drag.action==Balance||drag.action==Fader)rememberMix();else remember();changed=true;
        }
        auto r=drag.r;
        if(drag.action==Clip){
            auto& t=project.tracks.at(drag.channel);
            t.startSeconds=moveStart(initial+(pt.x-anchor)/dragScale,t.audio.frames(),bpm,snap);
            status=bi(L"Clip start    /    ",L"Начало клипа    /    ")+fmt(t.startSeconds,3)+bi(L" s",L" с");
        }else if(drag.action==Balance){
            auto& t=project.tracks.at(drag.channel);
            t.pan=std::clamp(2.*(pt.x-r.left)/(r.right-r.left)-1,-1.,1.);
            if(std::abs(t.pan)<.04)t.pan=0;
        }else{
            double pos=std::clamp(double(pt.y-r.top-8)/std::max(1L,r.bottom-r.top-17),0.,1.);
            if(drag.action==MasterFader){
                project.master.enabled=true;project.master.outputDb=12-36*pos;
            }else project.tracks.at(drag.channel).gainDb=12-72*pos;
        }
        if(drag.action==Balance||drag.action==Fader)publishMix();
    }catch(...){status=bi(L"Edit failed. Check available memory.",L"Ошибка правки. Проверьте доступную память.");drag={};ReleaseCapture();}
    update();
}
void endDrag(){
    if(!changed&&drag.action==Clip)locate(anchor);
    bool rebuild=drag.action==PointDrag||drag.action==Clip||drag.action==MasterFader;
    drag={};
    if(GetCapture()==window)ReleaseCapture();
    if(changed){
        changed=false;
        try{if(rebuild)refreshGraph();else finishMix();}catch(...){status=bi(L"Cannot refresh meters.",L"Не удалось обновить индикаторы.");}
    }
    update();
}
void pointerDown(POINT pt,bool menu){
    bool timeline=pt.x>=timelineX&&pt.x<timelineEnd&&pt.y>=rowsTop-22&&pt.y<rowsBottom;
    if(timeline&&!menu&&pt.y<rowsTop){locate(pt.x);return;}
    for(auto it=hits.rbegin();it!=hits.rend();++it){
        if(!PtInRect(&it->r,pt))continue;
        auto hit=*it;
        if(hit.action==FileRow){fileIndex=hit.channel;if(!menu&&!player.recording()){drag=hit;SetCapture(window);}update();return;}
        if(hit.channel>=int(project.tracks.size()))return;
        if(hit.channel>=0)selected=hit.channel;
        if(hit.action==Clip){
            auto& t=project.tracks[selected];
            double target=origin+(pt.x-timelineX)/scale;
            if(snap)target=std::round(target*bpm/60)*60/bpm;
            cutFrame=size_t(std::max(0.,(target-t.startSeconds)*rate)+.5);
            if(!menu&&scissors){action(Split);return;}
            if(editLine(hit,pt,menu))return;

        }
        if(menu&&hit.channel>=0&&!player.recording()){
            HMENU popup=CreatePopupMenu();
            AppendMenuW(popup,0,ClearLine,bi(L"Clear volume points",L"Сбросить линию громкости"));
            AppendMenuW(popup,0,Duplicate,keys::label(Duplicate,bi(L"Duplicate track",L"Дублировать дорожку")).c_str());
            if(hit.action==Clip)AppendMenuW(popup,0,Split,bi(L"Split here to next lane",L"Разрезать здесь"));
            if(adjacent(project,selected))AppendMenuW(popup,0,Glue,bi(L"Join next lane",L"Склеить со следующей"));
            AppendMenuW(popup,0,FadeIn,bi(L"Fade in    250 ms",L"Нарастание    250 мс"));
            AppendMenuW(popup,0,FadeOut,bi(L"Fade out    250 ms",L"Затухание    250 мс"));
            AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
            AppendMenuW(popup,0,Mute,bi(L"Toggle mute",L"Заглушить / включить"));
            AppendMenuW(popup,0,Solo,bi(L"Toggle solo",L"Соло"));
            AppendMenuW(popup,0,Del,bi(L"Remove track",L"Удалить дорожку"));
            ClientToScreen(window,&pt);
            int id=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);
            DestroyMenu(popup);if(id)action(id);update();return;
        }
        if(menu)return;
        if(hit.action==Lane){update();return;}
        if(hit.action>=Clip&&hit.action<=MasterFader){
            if(player.recording())return;
            drag=hit;anchor=pt.x;dragScale=scale;changed=false;
            if(hit.action==Clip)initial=project.tracks[selected].startSeconds;
            SetCapture(window);dragTo(pt);update();return;
        }
        action(hit.action);return;
    }
    if(timeline&&!menu)locate(pt.x);
}
HMENU mainMenu(){
    auto bar=CreateMenu();
    auto add=[&](const wchar_t* name,std::initializer_list<std::pair<int,const wchar_t*>> items){
        auto sub=CreatePopupMenu();
        for(auto [id,label]:items)AppendMenuW(sub,0,id,keys::label(id,label).c_str());
        AppendMenuW(bar,MF_POPUP,UINT_PTR(sub),name);
    };
    add(bi(L"File",L"Файл"),{{NewSession,bi(L"New\tCtrl+N",L"Новый\tCtrl+N")},{Open,bi(L"Open\tCtrl+L",L"Открыть\tCtrl+L")},{SaveProject,bi(L"Save",L"Сохранить")},{Save,bi(L"Save as\tCtrl+S",L"Сохранить как\tCtrl+S")},{Import,bi(L"Import WAV / MP3\tCtrl+O",L"Импорт WAV / MP3\tCtrl+O")},{ExportMenu,bi(L"Export WAV / MP3\tCtrl+E",L"Экспорт WAV / MP3\tCtrl+E")}});
    add(bi(L"Edit",L"Правка"),{{SelectRange,bi(L"Select range",L"Выделить фрагмент")},{DeleteSelection,bi(L"Delete range",L"Удалить фрагмент")},{CopyPart,bi(L"Copy range",L"Копировать фрагмент")},{CutPart,bi(L"Cut range   Ctrl+X",L"Вырезать   Ctrl+X")},{PastePart,bi(L"Paste to new track   Ctrl+V",L"Вставить на новую дорожку   Ctrl+V")},{ClearLine,bi(L"Reset volume points",L"Сброс громкости")},{Undo,bi(L"Undo\tCtrl+Z",L"Отменить\tCtrl+Z")},{Redo,bi(L"Redo\tCtrl+Y",L"Повторить\tCtrl+Y")},{Duplicate,bi(L"Duplicate\tCtrl+D",L"Дублировать\tCtrl+D")},{Del,bi(L"Remove track",L"Удалить дорожку")}});
    add(bi(L"Audio",L"Аудио"),{{FadeIn,bi(L"Fade in 250 ms",L"Нарастание 250 мс")},{FadeOut,bi(L"Fade out 250 ms",L"Затухание 250 мс")},{Mute,bi(L"Mute",L"Заглушить")},{Solo,bi(L"Solo",L"Соло")}});
    add(bi(L"Tools",L"Инструменты"),{{Pointer,bi(L"Move",L"Сдвиг")},{Blade,bi(L"Cut",L"Резать")},{Glue,bi(L"Join next lane",L"Склеить со следующей")},{Snap,bi(L"Toggle beat snap",L"Привязка к сетке")}});
    add(bi(L"Effects",L"Эффекты"),{{Plugins,bi(L"Plugins",L"Плагины")},{Synth,bi(L"Instruments",L"Инструменты")},{Channel,bi(L"Channel   E",L"Канал   E")},{EqOpen,L"VaymEQ\tF3"},{Comp,bi(L"Toggle compressor",L"Компрессор")},{Sat,bi(L"Toggle saturation",L"Сатурация")},{Delay,bi(L"Toggle delay",L"Задержка")}});
    add(bi(L"Transport",L"Транспорт"),{{PlayToggle,bi(L"Play / pause",L"Пуск / пауза")},{Play,bi(L"Play",L"Воспроизвести")},{Pause,bi(L"Pause / Resume",L"Пауза / Продолжить")},{Loop,bi(L"Toggle full session loop",L"Повтор всего проекта")},{Stop,bi(L"Stop",L"Стоп")},{Record,bi(L"Record…",L"Запись…")}});
    add(bi(L"Studio",L"Студия"),{{Devices,bi(L"Audio I/O…",L"Вход и выход…")},{ToggleMixer,L"Vaym MixConsole\tF2"},{CompactMixer,bi(L"Bottom mixer",L"Нижний микшер")},{ToggleBrowser,bi(L"Audio browser\tF4",L"Браузер аудио\tF4")}});
    add(bi(L"Mastering",L"Мастеринг"),{{MasterToggle,bi(L"Toggle master processing",L"Включить / выключить обработку")},{MasterGainPlus,bi(L"Output +1 dB",L"Выход +1 дБ")},{MasterGainMinus,bi(L"Output -1 dB",L"Выход −1 дБ")}});
    add(bi(L"Copilot",L"Помощник"),{{AutoMix,bi(L"Auto Mix",L"Автомикс")},{AutoMaster,bi(L"Auto Master",L"Автомастеринг")}});
    add(bi(L"Settings",L"Настройки"),{
        {KeySettings,bi(L"Keyboard shortcuts…",L"Горячие клавиши…")},{CommandSearch,bi(L"Find command…",L"Поиск команд…")},
        {ColorBase+0,bi(L"Workspace",L"Рабочая область")},
        {ColorBase+1,bi(L"Panels",L"Панели")},
        {ColorBase+2,bi(L"Channel E",L"Канал E")},
        {ColorBase+3,bi(L"EQ",L"Эквалайзер")},
        {ColorBase+4,bi(L"Mixer",L"Микшер")},
        {ColorBase+5,bi(L"Browser",L"Браузер")},
        {ColorBase+6,bi(L"Inspector",L"Инспектор")},
        {ColorBase+7,bi(L"Timeline",L"Монтаж")},
        {ColorBase+8,bi(L"Text",L"Текст")},
        {ColorBase+9,bi(L"Secondary text",L"Подписи")},
        {ColorBase+10,bi(L"Borders",L"Рамки")},
        {ColorBase+11,bi(L"Accent",L"Акцент")},
        {ColorBase+12,bi(L"Signal",L"Сигнал")},
        {ColorBase+13,bi(L"Envelope",L"Громкость")},
        {ColorBase+14,bi(L"Track color 1",L"Цвет дорожек 1")},
        {ColorBase+15,bi(L"Track color 2",L"Цвет дорожек 2")},
        {ColorBase+16,bi(L"Track color 3",L"Цвет дорожек 3")},
        {ColorBase+17,bi(L"Track color 4",L"Цвет дорожек 4")},
        {ColorBase+18,bi(L"Track color 5",L"Цвет дорожек 5")},
        {ColorBase+19,bi(L"Track color 6",L"Цвет дорожек 6")},
        {DefaultColors,bi(L"Restore colors",L"Вернуть исходные цвета")}});
    add(bi(L"Help",L"Справка"),{{Help,bi(L"Workspace shortcuts",L"Клавиши управления")}});
    add(L"RU / EN",{{ToRussian,L"Русский"},{ToEnglish,L"English"}});
    return bar;
}
