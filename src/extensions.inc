void theme(int id){
    static std::array<COLORREF,16> custom{};
    static const auto defaults=[](){std::array<COLORREF,std::size(palette)> d{};for(size_t i=0;i<d.size();++i)d[i]=*palette[i];return d;}();
    auto file=languageFile();
    if(file.empty())return;
    if(id!=-1)std::filesystem::create_directories(file.parent_path());
    for(int i=0;i<int(defaults.size());++i){
        auto key=std::to_wstring(i);
        auto& c=*palette[i];
        if(id==-1){c=GetPrivateProfileIntW(L"Colors",key.c_str(),defaults[i],file.c_str())&0xffffff;continue;}
        if(id==DefaultColors)c=defaults[i];
        else if(id==ColorBase+i){
            CHOOSECOLORW cc{sizeof(cc)};cc.hwndOwner=window;cc.rgbResult=c;cc.lpCustColors=custom.data();cc.Flags=CC_FULLOPEN|CC_RGBINIT;
            if(!ChooseColorW(&cc))return;
            c=cc.rgbResult;
        }else continue;
        if(!WritePrivateProfileStringW(L"Colors",key.c_str(),std::to_wstring(c).c_str(),file.c_str()))throw std::runtime_error("Color settings unavailable");
    }
}
void newLane(Track track,bool replace){
    if(!track.audio.frames()||track.startSeconds+double(track.audio.frames())/rate>3600)throw std::runtime_error("Expected audio up to one hour");
    remember();
    int source=selected;
    project.tracks.push_back(std::move(track));
    if(replace){project.tracks[source].mute=true;project.tracks[source].solo=false;}
    selected=int(project.tracks.size())-1;scroll=std::max(0,selected-2);rangeLane=-1;refreshGraph();
}
void offlineInsert(const Track& t){
    namespace fs=std::filesystem;
    wchar_t file[32768]{},exe[32768]{};
    OPENFILENAMEW dialog{sizeof(dialog)};dialog.hwndOwner=window;dialog.lpstrFile=file;dialog.nMaxFile=std::size(file);
    dialog.lpstrFilter=L"VST3 x64\0*.vst3\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&dialog))return;
    auto msg=std::wstring(bi(L"Run this effect with your user privileges? Only use trusted files. A separate process is not a sandbox.\n",L"Запустить эффект с вашими правами? Выбирайте только доверенные файлы. Отдельный процесс не защищает от вредоносного кода.\n"))+file;
    if(MessageBoxW(window,msg.c_str(),L"VST x64",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return;
    auto dir=fs::temp_directory_path()/(L"VaymFX-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(dir))throw std::runtime_error("Temp folder unavailable");
    struct Cleanup{fs::path d;~Cleanup(){std::error_code ec;fs::remove(d/L"in.wav",ec);fs::remove(d/L"out.wav",ec);fs::remove(d,ec);}} cleanup{dir};
    writeFloat(dir/L"in.wav",t.audio);
    GetModuleFileNameW(nullptr,exe,std::size(exe));
    auto cmd=std::wstring(L"\"")+exe+L"\" --render-plugin \""+file+L"\" \""+(dir/L"in.wav").wstring()+L"\" \""+(dir/L"out.wav").wstring()+L"\"";
    STARTUPINFOW si{sizeof(si)};PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,dir.c_str(),&si,&pi))throw std::runtime_error("Cannot launch VST worker");
    CloseHandle(pi.hThread);
    if(WaitForSingleObject(pi.hProcess,120000)!=WAIT_OBJECT_0){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,1000);}
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    if(code)throw std::runtime_error("VST x64: stereo effect unavailable / "+std::to_string(code));
    Track copy=t;copy.audio=readWav(dir/L"out.wav");copy.name+=" · "+utf8(fs::path(file).stem().wstring());
    newLane(std::move(copy),true);
}
bool extension(int id,Track* t){
    if(id==DefaultColors||(id>=ColorBase&&id<ColorBase+int(std::size(palette)))){theme(id);return true;}
    if(id<Plugins||id>Up200)return false;
    switch(id){
    case Plugins:options({{Tune,bi(L"Vocal pitch · selection",L"Высота вокала · выделение")},{InsertFX,bi(L"VST3 x64 · render a copy…",L"VST3 x64 · обработать копию…")},{Melody,bi(L"Melodyne · send WAV…",L"Melodyne · отправить WAV…")},{ReturnVoice,bi(L"Import edited vocal…",L"Вернуть вокал…")},{EqOpen,L"VaymEQ"},{Spaces,bi(L"Reverb",L"Реверберация")},{Strength,bi(L"Compression",L"Компрессия")},{DeEss,bi(L"De-esser",L"Деэссер")},{NoiseGate,bi(L"Noise gate",L"Гейт")},{Synth,bi(L"Instruments",L"Инструменты")}});return true;
    case Synth:options({{Piano,bi(L"Electric piano",L"Электропиано")},{Pad,bi(L"Pad",L"Пэд")},{Pluck,bi(L"Pluck",L"Щипок")},{Bass,bi(L"Bass",L"Бас")}});return true;
    case Piano:case Pad:case Pluck:case Bass:{
        HMENU menu=CreatePopupMenu();
        for(int i=0;i<24;i++){
            int n=(id==Bass?36:60)+i;
            auto label=std::wstring(std::array{L"C",L"C#",L"D",L"D#",L"E",L"F",L"F#",L"G",L"G#",L"A",L"A#",L"B"}[n%12])+std::to_wstring(n/12-1);
            AppendMenuW(menu,0,n,label.c_str());
        }
        POINT p;GetCursorPos(&p);int note=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,window,nullptr);DestroyMenu(menu);
        if(note){Track tr;tr.name=std::string(std::array{"Piano","Pad","Pluck","Bass"}[id-Piano])+" "+std::to_string(note);tr.startSeconds=double(cursorFrame)/rate;
            tr.audio=instrument(id-Piano,note,240./bpm);newLane(std::move(tr),false);}
        return true;}
    }
    if(!t){status=bi(L"Select a track",L"Выберите дорожку");return true;}
    switch(id){
    case Tune:options({{Down200,L"−200 ct"},{Down100,L"−100 ct"},{Down50,L"−50 ct"},{Up50,L"+50 ct"},{Up100,L"+100 ct"},{Up200,L"+200 ct"}});return true;
    case Down200:case Down100:case Down50:case Up50:case Up100:case Up200:{
        if(rangeLane!=selected)throw std::runtime_error("Select one note with Shift");
        auto copy=t->audio;
        auto pitch=tuneNote(copy,std::min(rangeStart,rangeEnd),std::max(rangeStart,rangeEnd),std::array{-200,-100,-50,50,100,200}[id-Down200]);
        remember();t->audio=std::move(copy);refreshGraph();
        status=bi(L"Original pitch ≈ ",L"Исходная высота ≈ ")+fmt(pitch)+bi(L" Hz",L" Гц");return true;}
    case InsertFX:offlineInsert(*t);return true;
    case Melody:{
        auto app=LR"(C:\Program Files\Celemony\Melodyne 5\Melodyne.exe)";
        if(!std::filesystem::exists(app))throw std::runtime_error("Melodyne 5 not found");
        if(auto f=choose(true)){
            writeFloat(*f,t->audio);
            if(INT_PTR(ShellExecuteW(window,L"open",app,(L"\""+f->wstring()+L"\"").c_str(),nullptr,SW_SHOWNORMAL))<=32)throw std::runtime_error("Cannot launch Melodyne");
        }return true;}
    case ReturnVoice:if(auto f=choose(false)){Track tr=*t;tr.audio=readWav(*f);tr.name+=" · Voice";tr.curve.clear();newLane(std::move(tr),true);}return true;
    case Spaces:options({{DryRoom,bi(L"Dry",L"Без реверберации")},{Room,bi(L"Room",L"Комната")},{Plate,bi(L"Plate",L"Пластина")},{Hall,bi(L"Hall",L"Зал")}});return true;
    case Strength:options({{Soft,L"2:1   −14 dB"},{Medium,L"3:1   −18 dB"},{Hard,L"5:1   −22 dB"}});return true;
    }
    rememberMix();auto& fx=t->fx;
    if(id==NoiseGate)fx.gate=!fx.gate;
    else if(id==DeEss)fx.deess=!fx.deess;
    else if(id>=Soft){fx.thresholdDb=-14-4*(id-Soft);fx.ratio=std::array{2.,3.,5.}[id-Soft];}
    else fx.space=id-DryRoom;
    refreshGraph();return true;
}
