#include "playback.hpp"
#include "edit.hpp"
#include <fstream>
#include <future>
#include <string_view>
#include "studio_fx.hpp"
#include "pitch.hpp"
int pluginWorker(int,wchar_t**);
#include <shlobj.h>
#include <shellapi.h>
#include <windows.h>
#include <objbase.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <optional>
#include <vector>
#include <string>
using namespace vaym;
namespace {
bool russian=true;
const wchar_t* bi(const wchar_t* en,const wchar_t* ru){return russian?ru:en;}
COLORREF bg=RGB(8,4,24),panel=RGB(23,12,51),line=RGB(66,40,113),ink=RGB(249,248,255),muted=RGB(197,195,231),accent=RGB(184,143,255),cyan=RGB(65,247,211),gold=RGB(255,201,96);
std::array<COLORREF,6> colors{RGB(0,242,241),RGB(213,123,255),RGB(255,169,74),RGB(255,99,174),RGB(90,183,255),RGB(186,242,94)};
constexpr std::array<COLORREF,6> washes{RGB(0,97,128),RGB(98,35,162),RGB(164,69,26),RGB(175,35,111),RGB(26,80,170),RGB(77,118,25)};
COLORREF mixColor(COLORREF a,COLORREF b,int percent){
    auto f=[&](int x,int y){return (x*(100-percent)+y*percent)/100;};
    return RGB(f(GetRValue(a),GetRValue(b)),f(GetGValue(a),GetGValue(b)),f(GetBValue(a),GetBValue(b)));
}
int hovered=0;
Project project;
std::optional<Project> undo;
int selected=0, scroll=0;
HWND mixWindow,window,eqWindow,channelWindow;
int mediaTab=0,timelineX=404,timelineEnd=0;
HMENU mainMenu();
struct MixState {int index;Effects fx;double gain,pan;bool mute,solo;};
std::optional<MixState> mixUndo;
bool pendingMeters=false;
HICON brand;
HFONT regular,bold,small,title;
std::wstring status=bi(L"Demo session",L"Демопроект");
Playback player,cue;
Settings settings;
bool undoTake=false,redo=false,showMixer=true,showBrowser=true,snap=true,scissors=false;
std::optional<Track> removedTake;
int bpm=120,rowHeight=84,zoom=1,firstFile=0,fileIndex=-1;
double origin=0,scale=1,span=8;
size_t cutFrame=0;
std::vector<std::filesystem::path> files;
Project audition;
bool previewing=false,hiddenTest=false;
enum Handle {Lane=500,Clip,Fader,Balance,MasterFader,FileRow,PointDrag,RangeDrag};

constexpr COLORREF red=RGB(250,91,117);
Analysis meters{-200,-200,0};
bool dirty=false;
enum Action { Import=1,Demo,Play,Stop,Export,Undo,AutoMix,AutoMaster,MasterToggle,Del,GainMinus,GainPlus,PanLeft,PanRight,Mute,Solo,LowMinus,LowPlus,HighMinus,HighPlus,Comp,Sat,Delay,StartMinus,StartPlus,MasterGainMinus,MasterGainPlus,MasterCeilMinus,MasterCeilPlus,ScrollUp,ScrollDown,Save,Open,NewSession,Devices,Record,Redo,Duplicate,Split,Glue,FadeIn,FadeOut,ToggleMixer,ToggleBrowser,Snap,TempoDown,TempoUp,ZoomIn,ZoomOut,Taller,Shorter,Earlier,Later,Pointer,Blade,Folder,Listen,AddFile,FilesUp,FilesDown,Pause,Loop,Help,EqOpen,FxRack,Samples,Mp128,Mp192,Mp320,ExportMenu,Channel,ToEnglish,ToRussian,Language,Media,Inserts,Presets,Clean,Vocal,Warm,Punch,Air,ResetFX,StopCue,SelectRange,CutPart,PastePart,ClearLine,FloatOut,Plugins,InsertFX,Melody,ReturnVoice,Spaces,DryRoom,Room,Plate,Hall,DeEss,NoiseGate,Synth,Piano,Pad,Pluck,Bass,Strength,Soft,Medium,Hard,Tune,Down200,Down100,Down50,Up50,Up100,Up200,DefaultColors,CompactMixer,ColorBase=200,KeySettings=260,CommandSearch,PlayToggle,CopyPart,SaveProject,QuitApp,GoStart,SplitHere,FullZoom,MixUndoCmd,MixRedoCmd,RunMacro,DeleteSelection };
COLORREF channelBg=bg,eqBg=bg,mixerBg=panel,browserBg=panel,inspectorBg=panel,arrangeBg=RGB(11,7,32);
COLORREF* palette[]{&bg,&panel,&channelBg,&eqBg,&mixerBg,&browserBg,&inspectorBg,&arrangeBg,&ink,&muted,&line,&accent,&cyan,&gold,&colors[0],&colors[1],&colors[2],&colors[3],&colors[4],&colors[5]};
struct Hit{RECT r; int action; int channel=-1;};
Hit drag{};int anchor=0;double initial=0,dragScale=1;bool changed=false;std::vector<Hit> hits;
void fill(HDC dc,int x,int y,int w,int h,COLORREF c){
    RECT r{x,y,x+w,y+h}; HBRUSH b=CreateSolidBrush(c); FillRect(dc,&r,b);DeleteObject(b);
}
void shade(HDC dc,int x,int y,int w,int h,COLORREF a,COLORREF b){
    auto vertex=[](int x,int y,COLORREF c){
        return TRIVERTEX{x,y,COLOR16(GetRValue(c)*257),COLOR16(GetGValue(c)*257),COLOR16(GetBValue(c)*257),0};
    };
    TRIVERTEX points[]{vertex(x,y,a),vertex(x+w,y+h,b)};
    GRADIENT_RECT rect{0,1};
    GradientFill(dc,points,2,&rect,1,GRADIENT_FILL_RECT_H);
}
void text(HDC dc,int x,int y,const std::wstring& s,COLORREF color=ink,HFONT font=nullptr){
    SelectObject(dc,font?font:regular);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);TextOutW(dc,x,y,s.c_str(),int(s.size()));
}
void block(HDC dc,RECT r,COLORREF c,COLORREF edge=line){
    auto b=CreateSolidBrush(c);auto pen=CreatePen(PS_SOLID,1,edge);auto oldB=SelectObject(dc,b),oldP=SelectObject(dc,pen);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,9,9);SelectObject(dc,oldB);SelectObject(dc,oldP);DeleteObject(b);DeleteObject(pen);
}
std::wstring wide(const std::string& s){
    if(s.empty())return L"";
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);std::wstring out(n,L'\0');if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),out.data(),n);return out;
}
std::string utf8(const std::wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);std::string out(n,'\0');if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);return out;
}
std::wstring fmt(double value,int digits=1){std::wostringstream s;s<<std::fixed<<std::setprecision(digits)<<value;return s.str();}
void button(HDC dc,int x,int y,int w,int h,std::wstring s,int a,bool active=false){
    RECT r{x,y,x+w,y+h};
    COLORREF body=active?RGB(115,34,238):RGB(41,24,76),edge=active?accent:RGB(91,61,146),fg=ink;
    if(a==Play||a==AutoMix){body=active?RGB(126,255,225):cyan;edge=body;fg=bg;}
    if(a==AutoMaster||(a==MasterToggle&&active)){body=edge=gold;fg=bg;}
    if(a==MasterToggle&&!active){body=RGB(66,43,41);edge=RGB(140,90,54);fg=gold;}
    if(a==Import||a==ExportMenu){body=RGB(108,58,214);edge=RGB(158,112,255);}
    if(a==Record||a==Mute&&active){body=active?RGB(175,21,72):RGB(81,24,64);edge=red;fg=active?ink:RGB(255,170,193);}
    if(a==Solo&&active){body=edge=gold;fg=bg;}
    if(a==Del)fg=RGB(255,161,185);
    if(a==Devices)fg=cyan;
    if(hovered==a){body=mixColor(body,ink,16);edge=ink;}
    block(dc,r,body,edge);
    SelectObject(dc,small);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,fg);DrawTextW(dc,s.c_str(),int(s.size()),&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);hits.push_back({r,a});
}
void cleanPreview(){player.stop();cue.stop();previewing=false;audition={};KillTimer(window,1);}
void remember(){mixUndo.reset();undo=project;redo=false;removedTake.reset();undoTake=false;dirty=true;}
Track* current(){return selected>=0&&selected<int(project.tracks.size())?&project.tracks[size_t(selected)]:nullptr;}
void update(){if(mixWindow)InvalidateRect(mixWindow,nullptr,FALSE);if(channelWindow)InvalidateRect(channelWindow,nullptr,FALSE);if(eqWindow)InvalidateRect(eqWindow,nullptr,FALSE);InvalidateRect(window,nullptr,FALSE);}
std::optional<std::filesystem::path> choose(bool save,bool session=false,bool mp3=false){
    wchar_t file[32768]{};OPENFILENAMEW p{};p.lStructSize=sizeof(p);p.hwndOwner=window;p.lpstrFile=file;p.nMaxFile=32768;p.lpstrFilter=bi(L"Wave audio (*.wav)\0*.wav\0\0",L"Аудио WAV (*.wav)\0*.wav\0\0");p.lpstrDefExt=L"wav";p.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!save)p.lpstrFilter=bi(L"Audio (*.wav, *.mp3)\0*.wav;*.mp3\0WAV\0*.wav\0MP3\0*.mp3\0\0",L"Аудио (*.wav, *.mp3)\0*.wav;*.mp3\0WAV\0*.wav\0MP3\0*.mp3\0\0");
    if(mp3){p.lpstrFilter=L"MP3 (*.mp3)\0*.mp3\0\0";p.lpstrDefExt=L"mp3";}
    if(session){p.lpstrFilter=bi(L"Vaym project (*.vaym)\0*.vaym\0Backup (*.bak)\0*.bak\0\0",L"Проект Vaym (*.vaym)\0*.vaym\0Резервная копия (*.bak)\0*.bak\0\0");p.lpstrDefExt=L"vaym";}
    if(save?GetSaveFileNameW(&p):GetOpenFileNameW(&p))return std::filesystem::path(file);
    return {};
}
void calculate(){meters=measureSession(project);pendingMeters=false;}
void refreshGraph(){
    if(player.active()){player.replace(project);pendingMeters=true;}
    else calculate();
}
void rememberMix(){
    auto& t=*current();
    mixUndo=MixState{selected,t.fx,t.gainDb,t.pan,t.mute,t.solo};
    undo.reset();undoTake=false;removedTake.reset();redo=false;dirty=true;
}
void publishMix(){
    if(player.active())player.publish(project);
    pendingMeters=true;
}
void finishMix(){
    if(!player.active()&&pendingMeters)try{calculate();}catch(...){status=bi(L"Cannot refresh meters.",L"Не удалось обновить индикаторы.");}
}
void action(int);
namespace keys {std::wstring hint(int);bool dispatch(HWND,const std::wstring&,bool);std::wstring currentKey(WPARAM,LPARAM);std::wstring label(int,std::wstring);}
#include "equalizer.inc"
bool isAudio(const std::filesystem::path& path){
    auto ext=path.extension().wstring();
    return !_wcsicmp(ext.c_str(),L".mp3")||!_wcsicmp(ext.c_str(),L".wav");
}
void options(std::initializer_list<std::pair<int,const wchar_t*>> commands){
    auto menu=CreatePopupMenu();
    for(auto [id,label]:commands)AppendMenuW(menu,0,id,keys::label(id,label).c_str());
    POINT p{};GetCursorPos(&p);
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,window,nullptr);
    DestroyMenu(menu);if(id)action(id);
}
std::wstring portName(const Endpoint& port){
    return port.id.empty()?bi(L"Windows default",L"По умолчанию в Windows"):port.name;
}
void audioMenu(){
    auto inputs=endpoints(true),outputs=endpoints(false);
    HMENU menu=CreatePopupMenu();
    if(!menu)throw std::runtime_error("Cannot open device menu");
    auto list=[&](const wchar_t* label,const auto& items,const Endpoint& current,int base){
        AppendMenuW(menu,MF_DISABLED,0,label);
        for(size_t i=0;i<items.size();++i){
            auto name=portName(items[i]);
            for(size_t k=0;(k=name.find(L'&',k))!=std::wstring::npos;k+=2)name.insert(k,L"&");
            AppendMenuW(menu,items[i].id==current.id?MF_CHECKED:0,base+i,name.c_str());
        }
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    };
    list(bi(L"OUTPUT",L"ВЫХОД"),outputs,settings.output,100);
    list(bi(L"INPUT",L"ВХОД"),inputs,settings.input,10000);
    for(int ms:{20,40,80})AppendMenuW(menu,settings.bufferMs==ms?MF_CHECKED:0,ms,(bi(L"Request ",L"Буфер ")+std::to_wstring(ms)+bi(L" ms",L" мс")).c_str());
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,settings.mono?MF_CHECKED:0,1,bi(L"Mix input to mono",L"Свести вход в моно"));
    AppendMenuW(menu,settings.backing?MF_CHECKED:0,2,bi(L"Play session during recording",L"Воспроизводить проект при записи"));
    POINT point{350,127};ClientToScreen(window,&point);
    int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,window,nullptr);
    DestroyMenu(menu);
    if(id>=10000)settings.input=inputs.at(id-10000);
    else if(id>=100)settings.output=outputs.at(id-100);
    else if(id==1)settings.mono=!settings.mono;
    else if(id==2)settings.backing=!settings.backing;
    else if(id)settings.bufferMs=id;
    status=bi(L"In: ",L"Вход: ")+portName(settings.input)+bi(L"    /    Out: ",L"    /    Выход: ")+portName(settings.output)+
        L"    /    "+std::to_wstring(settings.bufferMs)+bi(L" ms requested",L" мс запрошено");
}
void commitTake(Audio audio){
    bool limit=audio.frames()==rate*300;
    if(!audio.frames()){
        status=player.failed?bi(L"Recording failed. Check input, privacy permissions and output settings.",L"Ошибка записи. Проверьте вход, доступ к микрофону и настройки выхода."):bi(L"No samples received.",L"Нет входного сигнала.");
        return;
    }
    Track track;
    track.name=std::string(russian?"Дубль ":"Take ")+std::to_string(project.tracks.size()+1);
    track.audio=std::move(audio);
    project.tracks.push_back(std::move(track));
    mixUndo.reset();undo.reset();redo=false;removedTake.reset();undoTake=true;dirty=true;
    selected=int(project.tracks.size())-1;scroll=std::max(0,selected-3);
    status=player.failed?bi(L"Device error. Partial take kept.",L"Ошибка устройства. Часть записи сохранена."):limit?bi(L"5 minute limit reached. Take kept.",L"Достигнут предел 5 минут. Дубль добавлен."):bi(L"Take added.",L"Дубль добавлен.");
    if(player.gaps)status+=bi(L"   /   Possible dropouts: ",L"   /   Возможные пропуски: ")+std::to_wstring(player.gaps.load());
    calculate();
}
void addAudio(const std::filesystem::path& f,bool preview){
    Track track;track.name=utf8(f.stem().wstring());track.audio=!_wcsicmp(f.extension().c_str(),L".mp3")?readMp3(f):readWav(f);
    if(!track.audio.frames()||track.audio.frames()>size_t(rate)*3600)throw std::runtime_error("Expected audio up to one hour");
    if(preview){
        cue.stop();audition={};audition.tracks.push_back(std::move(track));
        auto config=settings;config.loop=false;cue.start(audition,config);previewing=true;
        if(!SetTimer(window,1,33,nullptr)){cue.stop();throw std::runtime_error("Timer unavailable");}
        status=bi(L"Preview    /    ",L"Прослушивание    /    ")+f.filename().wstring();return;
    }
    remember();project.tracks.push_back(std::move(track));
    selected=int(project.tracks.size())-1;scroll=std::max(0,selected-2);
    status=bi(L"Imported ",L"Импортирован файл ")+f.filename().wstring();refreshGraph();
}
void scanFolder(const std::filesystem::path& dir){
    std::vector<std::filesystem::path> list;
    for(auto& e:std::filesystem::directory_iterator(dir))
        if(e.is_regular_file()&&isAudio(e.path()))list.push_back(e.path());
    std::sort(list.begin(),list.end());files=std::move(list);firstFile=0;fileIndex=files.empty()?-1:0;
    status=std::to_wstring(files.size())+bi(L" audio files   /   ",L" аудиофайлов   /   ")+dir.wstring();
}
#include "channel.inc"
#include "timeline.inc"
std::filesystem::path languageFile(){
    wchar_t path[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,path)))return {};
    return std::filesystem::path(path)/L"VaymStudio"/L"language.ini";
}
#include "keys.inc"
void language(bool ru,bool save){
    if(keys::dialog)DestroyWindow(keys::dialog);
    russian=ru;
    auto old=GetMenu(window);
    SetMenu(window,mainMenu());DrawMenuBar(window);if(old)DestroyMenu(old);
    if(channelWindow)SetWindowTextW(channelWindow,bi(L"VaymStudio · Channel",L"VaymStudio · Канал"));
    status=bi(L"English",L"Русский");
    if(save&&!hiddenTest){
        std::error_code ec;auto file=languageFile();
        if(!file.empty())std::filesystem::create_directories(file.parent_path(),ec);
        if(ec||file.empty()||!WritePrivateProfileStringW(L"UI",L"Russian",ru?L"1":L"0",file.c_str()))
            status=bi(L"Cannot save language",L"Не удалось сохранить язык");
    }
    update();
}
#include "extensions.inc"
#include "console.inc"
void action(int a){
    if(a==PlayToggle)a=player.recording()?Stop:player.active()?Pause:Play;
    if(a==Language||a==ToEnglish||a==ToRussian){language(a==Language?!russian:a==ToRussian,true);return;}
    if(drag.action||eqDrag>=0)return;
    if(player.recording()){
        if(a==Record||a==Stop){
            KillTimer(window,1);
            try{commitTake(player.finish());}catch(...){status=bi(L"Memory error. Check session before continuing.",L"Ошибка памяти. Проверьте проект.");}
        }else status=bi(L"Recording in progress. Stop to finish the take.",L"Идёт запись. Нажмите Стоп для завершения.");
        update();return;
    }
    auto* t=current(); bool recalc=false;
    try{
        if(extension(a,t)){update();return;}
        switch(a){
        case RunMacro:if(t&&!keys::macro.empty()){
            rememberMix();keys::batching=true;
            for(int i:keys::macro)action(keys::commands[i].action);
            keys::batching=false;publishMix();finishMix();
        }break;
        case KeySettings:case CommandSearch:keys::open();break;
        case MixUndoCmd:console::history(false);break;
        case MixRedoCmd:console::history(true);break;
        case QuitApp:PostMessageW(window,WM_CLOSE,0,0);break;
        case GoStart:cursorFrame=0;if(player.active())player.seek=0;break;
        case FullZoom:origin=0;zoom=1;break;
        case SplitHere:if(t){
            size_t pos=player.active()?player.position.load():cursorFrame,start=size_t(t->startSeconds*rate);
            if(pos>start&&pos-start<t->audio.frames()){cutFrame=pos-start;action(Split);}
        }break;
        case SaveProject:if(keys::projectFile.empty())action(Save);else{
            saveSession(keys::projectFile,project);dirty=false;status=bi(L"Saved",L"Сохранено");
        }break;
        case SelectRange:rangeTool=true;scissors=false;status=bi(L"Drag to select a range",L"Выделите фрагмент мышью");break;
        case ClearLine:if(t){remember();t->curve.clear();recalc=true;}break;
        case DeleteSelection:case CopyPart:case CutPart:{
            if(!t||selected!=rangeLane||rangeStart==rangeEnd){status=bi(L"Shift + drag to select",L"Выделите фрагмент с Shift");break;}
            auto lo=std::min(rangeStart,rangeEnd),hi=std::max(rangeStart,rangeEnd);
            if(hi>t->audio.frames())break;
            if(a!=DeleteSelection){
            Track part;part.name=t->name;part.fx=t->fx;part.gainDb=t->gainDb;part.pan=t->pan;
            part.strip=t->strip;part.mute=t->mute;part.solo=t->solo;part.curve=curveSlice(*t,lo,hi);
            part.audio.samples.assign(t->audio.samples.begin()+2*lo,t->audio.samples.begin()+2*hi);
            cutBuffer=std::move(part);if(a==CopyPart){status=bi(L"Range copied",L"Фрагмент скопирован");break;}}
            remember();
            if(hi-lo==t->audio.frames()){project.tracks.erase(project.tracks.begin()+selected);selected=scroll=0;}
            else excise(*t,lo,hi);
            rangeLane=-1;rangeTool=false;recalc=true;break;}
        case PastePart:if(cutBuffer){
            remember();auto part=*cutBuffer;part.startSeconds=moveStart(double(cursorFrame)/rate,part.audio.frames(),bpm,false);
            project.tracks.push_back(std::move(part));selected=int(project.tracks.size())-1;scroll=std::max(0,selected-2);recalc=true;
        }break;
        case Channel:openChannel();break;
        case Media:case Inserts:case Presets:mediaTab=a-Media;showBrowser=true;break;
        case StopCue:cue.stop();previewing=false;audition={};if(!player.active())KillTimer(window,1);break;
        case Clean:case Vocal:case Warm:case Punch:case Air:case ResetFX:
            if(t){
                rememberMix();
                t->fx={};
                if(a==Vocal)t->fx={-3,2,-20,2.5,.04,.06,{-2,1,3}};
                if(a==Warm)t->fx={3,-2,-18,1.8,.18,0,{2,0,-1}};
                if(a==Punch)t->fx={2,2,-16,3,.12,0,{-2,1,2}};
                if(a==Air)t->fx={0,4,-18,1.4,0,.1,{-1,0,2}};
                if(a==Clean)t->fx={0,0,-18,1.5,0,0};
                refreshGraph();status=bi(L"Channel settings updated",L"Настройки канала обновлены");
            }break;
        case EqOpen:openEQ();break;
        case FxRack:options({{Plugins,bi(L"Plugins",L"Плагины")},{EqOpen,L"VaymEQ"},{Comp,t&&t->fx.ratio>1?bi(L"Compressor   ON",L"Компрессор   ВКЛ"):bi(L"Compressor   OFF",L"Компрессор   ВЫКЛ")},{Sat,t&&t->fx.drive?bi(L"Saturation   ON",L"Сатурация   ВКЛ"):bi(L"Saturation   OFF",L"Сатурация   ВЫКЛ")},{Delay,t&&t->fx.delayMix?bi(L"Delay   ON",L"Задержка   ВКЛ"):bi(L"Delay   OFF",L"Задержка   ВЫКЛ")},{Duplicate,bi(L"Duplicate track",L"Дублировать дорожку")},{FadeIn,bi(L"Fade in",L"Нарастание")},{FadeOut,bi(L"Fade out",L"Затухание")}});break;
        case Samples:mediaTab=0;showBrowser=true;if(files.empty())action(Folder);break;
        case ExportMenu:options({{FloatOut,L"WAV   48 kHz / Float 32"},{Export,bi(L"WAV   48 kHz / 16 bit",L"WAV   48 кГц / 16 бит")},{Mp128,bi(L"MP3   128 kbps",L"MP3   128 кбит/с")},{Mp192,bi(L"MP3   192 kbps",L"MP3   192 кбит/с")},{Mp320,bi(L"MP3   320 kbps",L"MP3   320 кбит/с")}});break;
        case NewSession:
            if(dirty&&MessageBoxW(window,bi(L"Replace unsaved changes?",L"Заменить несохранённые изменения?"),bi(L"New project",L"Новый проект"),MB_YESNO|MB_ICONWARNING)!=IDYES)break;
            remember();keys::projectFile.clear();project={};cursorFrame=0;selected=scroll=0;dirty=false;recalc=true;status=bi(L"Empty session    /    Import audio to add a track.",L"Пустой проект. Добавьте аудиофайл.");break;
        case Save:if(auto file=choose(true,true)){
            if(_wcsicmp(file->extension().c_str(),L".vaym"))throw std::runtime_error("Use the .vaym extension");
            saveSession(*file,project);keys::projectFile=*file;dirty=false;status=bi(L"Saved   /   ",L"Сохранено   /   ")+file->filename().wstring();
        }break;
        case Open:if(auto file=choose(false,true)){
            if(dirty&&MessageBoxW(window,bi(L"Replace unsaved changes?",L"Заменить несохранённые изменения?"),bi(L"Open project",L"Открыть проект"),MB_YESNO|MB_ICONWARNING)!=IDYES)break;
            auto next=loadSession(*file);remember();project=std::move(next);keys::projectFile=*file;cursorFrame=0;selected=scroll=0;recalc=true;dirty=false;
            status=bi(L"Opened   /   ",L"Открыто   /   ")+file->filename().wstring();
        }break;
        case Import:if(auto file=choose(false))addAudio(*file,false);break;
        case ToggleMixer:console::toggle();break;
        case CompactMixer:showMixer=!showMixer;break;
        case ToggleBrowser:showBrowser=!showBrowser;break;
        case Folder:{
            BROWSEINFOW browse{};browse.hwndOwner=window;browse.lpszTitle=bi(L"Choose an audio folder",L"Выберите папку с аудио");browse.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
            if(auto id=SHBrowseForFolderW(&browse)){
                wchar_t path[MAX_PATH]{};bool ok=SHGetPathFromIDListW(id,path);CoTaskMemFree(id);
                if(ok)scanFolder(path);
            }break;}
        case FilesUp:firstFile=std::max(0,firstFile-1);break;
        case FilesDown:if(firstFile+1<int(files.size()))++firstFile;break;
        case Listen:case AddFile:if(fileIndex>=0)addAudio(files.at(fileIndex),a==Listen);break;
        case Snap:snap=!snap;break;
        case TempoDown:case TempoUp:bpm=std::clamp(bpm+(a==TempoUp?1:-1),30,300);break;
        case ZoomIn:zoom=std::min(64,zoom*2);break;
        case ZoomOut:zoom=std::max(1,zoom/2);origin=0;break;
        case Earlier:case Later:origin=std::max(0.,origin+(a==Later?.5:-.5)*span);break;
        case Taller:case Shorter:rowHeight=std::clamp(rowHeight+(a==Taller?12:-12),60,144);break;
        case Pointer:case Blade:rangeTool=false;rangeLane=-1;scissors=a==Blade;break;
        case Help:keys::open();break;
        case Demo: if(!project.tracks.empty()&&MessageBoxW(window,bi(L"Replace the current session with the demo? Undo can restore it.",L"Заменить текущий проект демонстрационным?"),bi(L"Demo session",L"Демопроект"),MB_YESNO|MB_ICONQUESTION)!=IDYES)break;
            remember();keys::projectFile.clear(); project=demo();selected=scroll=0;status=bi(L"Original synthesized demo loaded.",L"Демопроект загружен.");recalc=true;break;
        case Devices:audioMenu();break;
        case Record:{
            if(player.active()){status=bi(L"Stop playback before recording.",L"Перед записью нажмите Стоп.");break;}
            cleanPreview();
            auto prompt=bi(L"Record from ",L"Записать с устройства ")+portName(settings.input)+(settings.mono?bi(L" (mono)",L" (моно)"):bi(L" (stereo)",L" (стерео)"))+
                bi(L" to a new track?\nMaximum 5 minutes. Space or Stop finishes the take.\n",L" на новую дорожку?\nДо 5 минут. Для завершения нажмите Пробел или Стоп.\n")+
                (settings.backing?bi(L"Session playback ON. Use headphones.",L"Воспроизведение включено. Используйте наушники."):bi(L"Session playback OFF.",L"Воспроизведение выключено."));
            if(MessageBoxW(window,prompt.c_str(),bi(L"VaymStudio · Record",L"VaymStudio · Запись"),MB_YESNO|MB_DEFBUTTON2)!=IDYES)break;
            project.tracks.reserve(project.tracks.size()+1);
            player.start(project,settings,true);
            if(!SetTimer(window,1,33,nullptr)){player.finish();throw std::runtime_error("Cannot start timer");}
            status=bi(L"Recording    /    ",L"Запись    /    ")+portName(settings.input)+bi(L"    /    Stop to keep take    /    5 min max",L"    /    Стоп для завершения    /    до 5 минут");
            break;}
        case Pause:if(player.active()){player.paused=!player.paused;status=player.paused?bi(L"Paused",L"Пауза"):bi(L"Playing",L"Воспроизведение");}else status=bi(L"Start playback to pause.",L"Сначала запустите воспроизведение.");break;
        case Loop:settings.loop=!settings.loop;player.loop=settings.loop;status=settings.loop?bi(L"Loop full session on Play",L"Повтор проекта включён"):bi(L"Loop off",L"Повтор выключен");break;
        case Play:if(player.paused){player.paused=false;status=bi(L"Playing",L"Воспроизведение");break;}if(player.active())break;player.start(project,settings,false,cursorFrame);if(!SetTimer(window,1,33,nullptr)){player.stop();throw std::runtime_error("Cannot start timer");}status=bi(L"WASAPI   /   48 kHz   /   Float stereo   /   Preview ceiling -1 dBFS",L"WASAPI   /   48 кГц   /   Стерео Float   /   Предел −1 дБFS");break;
        case Stop:cursorFrame=0;cleanPreview();finishMix();status=bi(L"Stopped.",L"Остановлено.");break;
        case Mp128:case Mp192:case Mp320:case FloatOut:case Export:{
            int kbps=a==Mp128?128:a==Mp192?192:a==Mp320?320:0;
            auto path=choose(true,false,kbps!=0);if(!path)break;
            if(_wcsicmp(path->extension().c_str(),kbps?L".mp3":L".wav"))throw std::runtime_error("Wrong output extension");
            auto audio=project.render();if(!audio.frames())throw std::runtime_error("No audio to export");
            if(analyze(audio).peakDb>0&&MessageBoxW(window,bi(L"Mixed output exceeds 0 dBFS. Export will clip. Continue?",L"Уровень выше 0 дБFS. При экспорте возникнут искажения. Продолжить?"),bi(L"Clipping warning",L"Перегрузка"),MB_YESNO|MB_ICONWARNING)!=IDYES)break;
            if(kbps)writeMp3(*path,audio,kbps);else if(a==FloatOut)writeFloat(*path,audio);else writeWav(*path,audio);
            status=bi(L"Exported   /   ",L"Экспортировано   /   ")+path->filename().wstring();break;}
        case Undo:case Redo:{
            if(mixUndo&&(a==Redo)==redo){
                auto& state=*mixUndo;selected=state.index;
                auto& ch=project.tracks.at(selected);
                std::swap(ch.fx,state.fx);std::swap(ch.gainDb,state.gain);std::swap(ch.pan,state.pan);
                std::swap(ch.mute,state.mute);std::swap(ch.solo,state.solo);
                dirty=true;redo=!redo;refreshGraph();break;
            }
            if((a==Redo)!=redo||(!undo&&!undoTake&&!removedTake)){status=bi(L"No further history.",L"История пуста.");break;}
            if(undoTake){removedTake=std::move(project.tracks.back());project.tracks.pop_back();undoTake=false;}
            else if(removedTake){project.tracks.push_back(std::move(*removedTake));removedTake.reset();undoTake=true;}
            else {std::swap(project,*undo);keys::projectFile.clear();}
            redo=!redo;dirty=true;recalc=true;
            selected=std::clamp(selected,0,std::max(0,int(project.tracks.size())-1));scroll=std::max(0,selected-2);
            status=redo?bi(L"Undo applied.",L"Действие отменено."):bi(L"Redo applied.",L"Действие повторено.");break;}
        case AutoMix:remember();autoMix(project);recalc=true;status=bi(L"Vaym Copilot: RMS-based auto balance applied. Undo is available.",L"Vaym Copilot применил баланс по RMS. Доступна отмена.");break;
        case AutoMaster:remember();autoMaster(project);recalc=true;status=bi(L"VaymMaster X: conservative compression and sample limiter applied.",L"VaymMaster X применил компрессию и ограничитель пиков.");break;
        case MasterToggle:remember();project.master.enabled=!project.master.enabled;recalc=true;break;
        case MasterGainMinus:case MasterGainPlus:remember();project.master.outputDb=std::clamp(project.master.outputDb+(a==MasterGainPlus?1:-1),-24.,12.);recalc=true;break;
        case MasterCeilMinus:case MasterCeilPlus:remember();project.master.ceilingDb=std::clamp(project.master.ceilingDb+(a==MasterCeilPlus?.5:-.5),-12.,0.);recalc=true;break;
        case ScrollUp:scroll=std::max(0,scroll-1);break;
        case ScrollDown:scroll=std::min(std::max(0,int(project.tracks.size())-1),scroll+1);break;
        default:if(!t)break;
            if(a==Glue&&(!adjacent(project,selected)||MessageBoxW(window,bi(L"Join with the next adjacent clip using this track's settings?",L"Объединить со следующим клипом с настройками текущей дорожки?"),bi(L"Join",L"Склеить"),MB_YESNO)!=IDYES)){
                status=bi(L"Join requires the next lane to start at this clip's end.",L"Следующая дорожка должна начинаться в конце этого клипа.");break;}
            if(a==Split&&(!cutFrame||cutFrame>=t->audio.frames()))break;
            bool realtime=a>=GainMinus&&a<=Delay;
            if(realtime){if(!keys::batching)rememberMix();}else{remember();recalc=true;}
            switch(a){
            case Duplicate:{Track copy=*t;copy.name+=russian?" копия":" copy";project.tracks.insert(project.tracks.begin()+selected+1,std::move(copy));++selected;break;}
            case Split:splitLane(project,selected,cutFrame);scissors=false;status=bi(L"Split to adjacent lane. Each lane has independent effects.",L"Разрезано на две дорожки с независимыми эффектами.");break;
            case Glue:joinLane(project,selected);break;
            case FadeIn:case FadeOut:fadeEdge(t->audio,a==FadeOut);break;
            case Del:project.tracks.erase(project.tracks.begin()+selected);selected=std::min(selected,int(project.tracks.size())-1);scroll=std::min(scroll,std::max(0,selected));break;
            case GainMinus:case GainPlus:t->gainDb=std::clamp(t->gainDb+(a==GainPlus?1:-1),-60.,12.);break;
            case PanLeft:case PanRight:t->pan=std::clamp(t->pan+(a==PanRight?.1:-.1),-1.,1.);break;
            case Mute:t->mute=!t->mute;break;case Solo:t->solo=!t->solo;break;
            case LowMinus:case LowPlus:t->fx.lowDb=std::clamp(t->fx.lowDb+(a==LowPlus?1:-1),-12.,12.);break;
            case HighMinus:case HighPlus:t->fx.highDb=std::clamp(t->fx.highDb+(a==HighPlus?1:-1),-12.,12.);break;
            case Comp:t->fx.ratio=t->fx.ratio>1?1:3;t->fx.thresholdDb=-18;break;
            case Sat:t->fx.drive=t->fx.drive>0?0:.35;break;
            case Delay:t->fx.delayMix=t->fx.delayMix>0?0:.25;break;
            case StartMinus:case StartPlus:t->startSeconds=std::clamp(t->startSeconds+(a==StartPlus?.5:-.5),0.,std::max(0.,3600.-double(t->audio.frames())/rate));break;
            }
            if(realtime&&!keys::batching){publishMix();finishMix();}
        }
        if(recalc){if(a==Open||a==Demo||a==NewSession||a==Del||a==Glue||a==Split||a==Duplicate||a==PastePart||a==DeleteSelection||a==CutPart)console::clear();rangeLane=-1;refreshGraph();}
    }catch(HRESULT){status=bi(L"Windows audio device enumeration failed.",L"Не удалось получить список аудиоустройств.");}
    catch(const std::exception& e){status=wide(e.what());
        if(russian){
            if(status.find(L"note")!=std::wstring::npos)status=L"Выделите с Shift одну устойчивую ноту без аккомпанемента от 0,1 до 6 секунд.";
            else if(status.find(L"MP3")!=std::wstring::npos)status=L"Ошибка кодека MP3. Проверьте файл и наличие Windows Media Foundation.";
            else if(status.find(L"WAV")!=std::wstring::npos||status.find(L"PCM")!=std::wstring::npos)status=L"Не удалось прочитать или записать WAV. Проверьте формат и доступ к файлу.";
            else if(status.find(L"extension")!=std::wstring::npos)status=L"Используйте расширение выбранного формата.";
            else if(status.find(L"No audio")!=std::wstring::npos||status.find(L"No audible")!=std::wstring::npos)status=L"Добавьте аудио в проект.";
            else if(status.find(L"hour")!=std::wstring::npos)status=L"Максимальная длительность проекта — один час.";
            else if(status.find(L"project")!=std::wstring::npos)status=L"Не удалось открыть проект. Проверьте версию и целостность файла.";
            else status=L"Ошибка операции. Проверьте файл, свободную память и доступ к устройству.\n"+status;
        }
        MessageBoxW(window,status.c_str(),L"VaymStudio",MB_OK|MB_ICONWARNING);}
    update();
}
void parameter(HDC dc,int x,int y,int w,const std::wstring& label,const std::wstring& value,int mn,int pl){
    text(dc,x,y,label,muted,small);text(dc,x+105,y,value,ink,bold);button(dc,x+w-66,y-4,30,26,L"−",mn);button(dc,x+w-32,y-4,30,26,L"+",pl);
}
void waveform(HDC dc,const Track& t,int x,int y,int w,int h,COLORREF c){
    if(w<2||t.audio.frames()==0)return;
    HPEN pen=CreatePen(PS_SOLID,1,c);auto old=SelectObject(dc,pen);
    RECT bounds{};GetClipBox(dc,&bounds);
    for(int px=std::max(0,int(bounds.left)-x);px<std::min(w,int(bounds.right)-x);++px){size_t from=size_t(px)*t.audio.frames()/w,to=std::max(from+1,size_t(px+1)*t.audio.frames()/w);double maximum=0;
        size_t step=std::max<size_t>(1,(to-from)/64);
        for(size_t i=from;i<std::min(to,t.audio.frames());i+=step)maximum=std::max({maximum,std::abs(double(t.audio.samples[i*2])),std::abs(double(t.audio.samples[i*2+1]))});
        int a=std::min(h/2,std::max(1,int(maximum*h*1.1)));MoveToEx(dc,x+px,y+h/2-a,nullptr);LineTo(dc,x+px,y+h/2+a+1);}
    SelectObject(dc,old);DeleteObject(pen);
}
#include "panels.inc"
void render(HDC dc,int w,int h){
    hits.clear(); fill(dc,0,0,w,h,bg);
    shade(dc,0,1,w,75,RGB(56,24,109),RGB(12,30,58));
    shade(dc,14,76,w-28,2,accent,cyan);
    fill(dc,14,76,164,2,accent);
    // Show only the symbol in the workspace. Windows still gets the complete icon.
    auto logoDC=CreateCompatibleDC(dc);
    auto logoBmp=CreateCompatibleBitmap(dc,256,256);
    auto oldLogo=SelectObject(logoDC,logoBmp);
    fill(logoDC,0,0,256,256,bg);DrawIconEx(logoDC,0,0,brand,256,256,0,nullptr,DI_NORMAL);
    int savedDC=SaveDC(dc);
    auto mask=CreateRoundRectRgn(12,13,72,64,18,18);SelectClipRgn(dc,mask);DeleteObject(mask);
    SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
    StretchBlt(dc,12,13,60,51,logoDC,28,21,200,147,SRCCOPY);
    RestoreDC(dc,savedDC);SelectObject(logoDC,oldLogo);DeleteObject(logoBmp);DeleteDC(logoDC);
    text(dc,78,27,L"VaymStudio",ink,bold);

    int bx=184;for(auto item:std::array<std::pair<std::wstring,int>,9>{{{bi(L"New",L"Новый"),NewSession},{bi(L"Open",L"Открыть"),Open},{bi(L"Save as",L"Сохр."),Save},{bi(L"Import audio",L"Импорт"),Import},{bi(L"Demo",L"Демо"),Demo},{bi(L"▶ Play",L"▶ Пуск"),Play},{bi(L"■ Stop",L"■ Стоп"),Stop},{bi(L"Export  ▾",L"Экспорт ▾"),ExportMenu},{bi(L"Undo",L"Отмена"),Undo}}}){int bw=item.second==Import||item.second==ExportMenu?88:57;button(dc,bx,25,bw,32,item.first,item.second,item.second==Play&&player.active());bx+=bw+6;}
    double secNow=double(player.active()?(player.paused&&player.seek.load()!=SIZE_MAX?cursorFrame:player.position.load()):cursorFrame)/rate;
    block(dc,{w-252,18,w-16,65},panel);
    fill(dc,w-235,32,3,18,player.recording()?red:player.active()?cyan:accent);
    text(dc,w-221,29,fmt(secNow,2)+bi(L" s",L" с"),cyan,bold);
    button(dc,w-113,26,86,30,russian?L"RU  /  en":L"EN  /  ру",Language,true);
    toolsBar(dc,w);
    const int tracks=showBrowser?238:14;
    int side=300,left=tracks+163,right=w-320,top=120,base=h-118;
    timelineX=left+8;timelineEnd=right;
    int mixerH=showMixer?std::clamp(h/4,182,242):0;
    int bottom=base-mixerH;
    if(showMixer)mixerPanel(dc,tracks,bottom+4,right-tracks,mixerH-4);
    if(showBrowser)browserPanel(dc,14,top,base);
    fill(dc,w-314,top,side,base-top,inspectorBg);fill(dc,tracks,top,left-tracks,bottom-top,panel);fill(dc,left+1,top,right-left-3,bottom-top,arrangeBg);
    shade(dc,tracks,top,right-tracks-2,40,RGB(56,33,115),RGB(15,46,74));
    shade(dc,w-314,top,side,37,RGB(77,37,143),RGB(35,29,79));
    block(dc,{left+4,top+4,left+148,top+36},RGB(101,30,208),accent);
    button(dc,w-95,top+5,73,27,bi(L"Channel",L"Канал"),Channel,true);
    text(dc,tracks+9,top+11,bi(L"TRACKS",L"ТРЕКИ"),ink,bold);text(dc,left+11,top+10,bi(L"ARRANGEMENT",L"АРАНЖИРОВКА"),ink,bold);text(dc,w-300,top+10,bi(L"INSPECTOR",L"ИНСПЕКТОР"),ink,bold);
    button(dc,left+154,top+7,112,29,bi(L"Audio I/O   ▾",L"Звук   ▾"),Devices);
    button(dc,left+268,top+7,94,29,player.recording()?bi(L"Finish take",L"Завершить"):bi(L"Record",L"Запись"),Record,player.recording());
    fill(dc,left+273,top+17,7,8,red);
    if(right-left>452)text(dc,left+385,top+14,player.recording()?(player.readyToRecord?bi(L"REC",L"ЗАП"):bi(L"WAIT",L"ЖДИТЕ")):(settings.mono?bi(L"MONO",L"МОНО"):bi(L"STEREO",L"СТЕРЕО")),player.recording()?red:muted,small);
    if(right-left>560)text(dc,left+457,top+14,settings.backing?bi(L"+ BACKING",L"+ МИКС"):bi(L"INPUT ONLY",L"ВХОД"),muted,small);
    button(dc,tracks+84,top+7,32,26,L"↑",ScrollUp);button(dc,tracks+120,top+7,32,26,L"↓",ScrollDown);
    int rowTop=top+62,rh=std::min(rowHeight,std::max(60,bottom-rowTop)),visible=std::max(1,(bottom-rowTop)/rh);
    rowsTop=rowTop;rowsBottom=bottom;
    double duration=player.recording()?std::max(8.,std::ceil(secNow/8)*8):8;for(auto& t:project.tracks)duration=std::max(duration,t.startSeconds+double(t.audio.frames()+tailFrames(t.fx))/rate);span=duration/zoom;origin=std::clamp(origin,0.,duration-span);
    double pps=(right-left-18)/span;scale=pps;
    double beat=60./bpm;
    double tick=beat*std::max(1.,std::ceil(46./(pps*beat)));
    if(snap&&pps*beat>=6)for(double s=std::ceil(origin/beat)*beat;s<origin+span;s+=beat)
        fill(dc,left+8+int((s-origin)*pps),rowTop,1,bottom-rowTop,RGB(34,31,71));
    for(int y=rowTop;y+rh<=bottom;y+=rh)fill(dc,left+1,y+rh-1,right-left-3,1,RGB(38,33,76));
    for(double sec=std::ceil(origin/tick)*tick;sec<=origin+span;sec+=tick){int x=left+8+int((sec-origin)*pps);if(x+43>=right)break;text(dc,x,top+42,fmt(sec,span<4?2:1)+bi(L"s",L"с"),muted,small);fill(dc,x,rowTop,1,bottom-rowTop,line);}
    for(int ri=0;ri<visible&&ri+scroll<int(project.tracks.size());++ri){int i=ri+scroll,y=rowTop+ri*rh;auto& t=project.tracks[i];bool active=i==selected;
        auto idx=size_t(i)%colors.size();
        auto tint=t.mute?muted:console::tint(i);
        auto hue=t.mute?line:washes[idx];
        shade(dc,tracks,y,left-tracks,rh-2,mixColor(panel,hue,active?70:35),panel);fill(dc,tracks,y,4,rh-2,console::tint(i));
        RECT name{tracks+12,y+8,left-18,y+34};SelectObject(dc,bold);SetTextColor(dc,ink);SetBkMode(dc,TRANSPARENT);auto s=wide(t.name);DrawTextW(dc,s.c_str(),int(s.size()),&name,DT_SINGLELINE|DT_END_ELLIPSIS);
        hits.push_back({RECT{tracks,y,left,y+rh-2},Lane,i});
        int tx=tracks+5;
        auto shortcut=[&](int width,const wchar_t* label,int id,bool on=false){
            button(dc,tx,y+30,width,24,label,id,on);hits.back().channel=i;tx+=width+2;
        };
        shortcut(22,L"M",Mute,t.mute);shortcut(22,L"S",Solo,t.solo);shortcut(21,L"e",Channel,active);shortcut(26,L"EQ",EqOpen);
        shortcut(26,L"FX",FxRack,t.fx.ratio>1||t.fx.drive>0||t.fx.delayMix>0);shortcut(22,L"♪",Samples);
        if(rh>=80)text(dc,tracks+11,y+57,fmt(t.gainDb)+bi(L" dB   /   ",L" дБ   /   ")+fmt(t.pan*100,0)+L"%",muted,small);
        int x=left+8+int((t.startSeconds-origin)*pps),cw=std::max(6,int(t.audio.frames()/double(rate)*pps));
        if(x<right-5&&x+cw>left+3){
            int saved=SaveDC(dc);IntersectClipRect(dc,left+2,y,right-2,y+rh);
            block(dc,{x,y+4,x+cw,y+rh-6},hue,active?ink:tint);
            if(cw>12){
                shade(dc,x+2,y+7,cw-4,rh-16,mixColor(hue,bg,58),mixColor(hue,bg,78));
                fill(dc,x+5,y+6,cw-10,2,tint);
                waveform(dc,t,x+5,y+12,cw-10,rh-24,t.mute?muted:mixColor(tint,ink,10));
            }
            drawCurve(dc,t,x,y,cw,rh,i);
            RestoreDC(dc,saved);hits.push_back({RECT{std::max(x,left+2),y,std::min(right-2,x+cw),y+rh-2},Clip,i});}
    }
    if(secNow>=origin&&secNow<=origin+span)fill(dc,left+8+int((secNow-origin)*pps),rowTop-5,2,bottom-rowTop+5,player.recording()?red:cyan);
    right=w-314;bottom=base;
    int sx=right+14,sw=side-28,y=top+44;
    if(auto t=current()){
        fill(dc,sx,y+2,4,18,console::tint(selected));RECT nr{sx+11,y,right+side-16,y+25};SelectObject(dc,bold);SetTextColor(dc,ink);auto n=wide(t->name);DrawTextW(dc,n.c_str(),int(n.size()),&nr,DT_SINGLELINE|DT_END_ELLIPSIS);y+=36;
        parameter(dc,sx,y,sw,bi(L"Gain",L"Усиление"),fmt(t->gainDb)+bi(L" dB",L" дБ"),GainMinus,GainPlus);y+=32;parameter(dc,sx,y,sw,bi(L"Pan",L"Панорама"),fmt(t->pan*100,0)+L"%",PanLeft,PanRight);y+=32;
        parameter(dc,sx,y,sw,bi(L"Start",L"Начало"),fmt(t->startSeconds)+bi(L"s",L"с"),StartMinus,StartPlus);y+=38;
        button(dc,sx,y,86,30,bi(L"Mute",L"Заглушить"),Mute,t->mute);button(dc,sx+91,y,86,30,bi(L"Solo",L"Соло"),Solo,t->solo);button(dc,sx+182,y,88,30,bi(L"Remove",L"Удалить"),Del);y+=36;
        shade(dc,right,y-2,side,24,RGB(60,30,119),panel);
        text(dc,sx,y,bi(L"VAYM FX",L"ЭФФЕКТЫ"),accent,bold);y+=30;
        parameter(dc,sx,y,sw,bi(L"Low EQ",L"Низкие"),fmt(t->fx.lowDb)+bi(L" dB",L" дБ"),LowMinus,LowPlus);y+=32;
        parameter(dc,sx,y,sw,bi(L"High EQ",L"Высокие"),fmt(t->fx.highDb)+bi(L" dB",L" дБ"),HighMinus,HighPlus);y+=38;
        button(dc,sx,y,86,30,bi(L"Comp",L"Компрессор"),Comp,t->fx.ratio>1);button(dc,sx+91,y,86,30,bi(L"Saturation",L"Сатурация"),Sat,t->fx.drive>0);button(dc,sx+182,y,88,30,bi(L"Delay",L"Задержка"),Delay,t->fx.delayMix>0);y+=36;
    }else{text(dc,sx,y,bi(L"Select or import a track.",L"Выберите дорожку или добавьте аудио."),muted,small);y+=36;}
    if(y+119<bottom){
        shade(dc,right,y-2,side,24,RGB(80,42,47),panel);
        text(dc,sx,y,L"VAYMMASTER X",gold,bold);y+=24;
        button(dc,sx,y,sw,29,project.master.enabled?bi(L"Master processing ON",L"Мастеринг включён"):bi(L"Master processing OFF",L"Мастеринг выключен"),MasterToggle,project.master.enabled);y+=36;
        parameter(dc,sx,y,sw,bi(L"Output",L"Выход"),fmt(project.master.outputDb)+bi(L" dB",L" дБ"),MasterGainMinus,MasterGainPlus);y+=32;
        parameter(dc,sx,y,sw,bi(L"Ceiling",L"Предел"),fmt(project.master.ceilingDb)+bi(L" dB",L" дБ"),MasterCeilMinus,MasterCeilPlus);
    }
    bool dock=base-top>=600;
    if(dock){
        int y=base-99;
        block(dc,{right+5,y,right+side-6,base-5},RGB(46,19,87),RGB(93,56,152));
        text(dc,right+18,y+12,L"Vaym Copilot",ink,bold);
        text(dc,right+165,y+15,bi(L"Local DSP",L"Локальный DSP"),accent,small);
        button(dc,right+16,y+45,112,34,bi(L"Auto Mix",L"Автомикс"),AutoMix);
        button(dc,right+136,y+45,146,34,bi(L"Auto Master",L"Автомастеринг"),AutoMaster);
    }
    int foot=bottom+10;
    shade(dc,14,foot,w-28,67,RGB(61,30,119),RGB(13,49,71));
    if(dock){
        button(dc,24,foot+15,90,35,L"WASAPI",Devices);
        text(dc,130,foot+24,bi(L"48 kHz",L"48 кГц"),ink,bold);
        button(dc,208,foot+15,50,35,L"▶",Play,player.active()&&!player.paused);
        button(dc,264,foot+15,50,35,L"Ⅱ",Pause,player.paused);
        button(dc,320,foot+15,50,35,L"■",Stop);
        button(dc,376,foot+15,76,35,bi(L"Loop",L"Цикл"),Loop,settings.loop);
    }else{
    text(dc,26,foot+10,L"Vaym Copilot",accent,bold);text(dc,26,foot+35,bi(L"Local DSP assistant",L"Локальный помощник"),muted,small);
    button(dc,182,foot+13,113,36,bi(L"Auto Mix",L"Автомикс"),AutoMix);button(dc,302,foot+13,153,36,bi(L"Auto Master",L"Автомастеринг"),AutoMaster,true);
    }
    double peakDb=player.active()?20*std::log10(std::max(1e-10,double(player.peak.load()))):meters.peakDb;
    text(dc,480,foot+9,player.recording()?bi(L"INPUT PEAK   /   SESSION RMS",L"ПИК ВХОДА   /   RMS ПРОЕКТА"):player.active()?bi(L"LIVE PEAK   /   SESSION RMS",L"ПИК   /   RMS ПРОЕКТА"):bi(L"MASTER OUTPUT",L"МАСТЕР-ВЫХОД"),muted,small);
    int mw=std::max(60,std::min(w-710,310));fill(dc,480,foot+33,mw,14,line);double norm=std::clamp((peakDb+60)/60,0.,1.);if(norm*mw>=1)shade(dc,480,foot+33,int(norm*mw),14,cyan,peakDb>0?red:gold);
    for(int dx=6;dx<mw;dx+=7)fill(dc,480+dx,foot+33,1,14,bg);
    text(dc,490+mw,foot+30,fmt(peakDb)+bi(L" dBFS peak   ",L" дБFS пик   ")+fmt(meters.rmsDb)+bi(L" RMS",L" RMS"),ink,small);
    if(w>1150){
        text(dc,w-159,foot+10,bi(L"SESSION TIME",L"ВРЕМЯ ПРОЕКТА"),muted,small);
        int minutes=int(secNow/60);
        text(dc,w-159,foot+28,std::wstring(minutes<10?L"0":L"")+std::to_wstring(minutes)+L":"+(std::fmod(secNow,60.)<10?L"0":L"")+fmt(std::fmod(secNow,60.),2),cyan,title);
    }
    RECT sr{20,h-29,w-15,h-5};SelectObject(dc,small);SetTextColor(dc,muted);auto message=keys::hover(hovered,status);DrawTextW(dc,message.c_str(),int(message.size()),&sr,DT_SINGLELINE|DT_END_ELLIPSIS);
}
#include "controls.inc"
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_GETMINMAXINFO:{auto p=(MINMAXINFO*)lp;p->ptMinTrackSize={1100,810};return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);if(r.right>0&&r.bottom>0){HDC mem=CreateCompatibleDC(dc);HBITMAP bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);auto old=SelectObject(mem,bmp);render(mem,r.right,r.bottom);BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);}EndPaint(h,&ps);return 0;}
    case WM_COMMAND:action(LOWORD(wp));return 0;
    case WM_DROPFILES:{
        auto drop=reinterpret_cast<HDROP>(wp);
        if(!player.recording()&&!drag.action)try{
            UINT n=DragQueryFileW(drop,0xffffffff,nullptr,0);
            for(UINT i=0;i<n;++i){
                wchar_t name[32768]{};
                DragQueryFileW(drop,i,name,32768);
                std::filesystem::path file(name);
                if(isAudio(file))addAudio(file,false);
            }
        }catch(...){status=bi(L"Failed to import dropped audio.",L"Не удалось импортировать аудио.");}
        DragFinish(drop);update();return 0;}
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
        if(!drag.action)try{pointerDown({short(LOWORD(lp)),short(HIWORD(lp))},m==WM_RBUTTONDOWN);}catch(...){status=bi(L"Cannot edit",L"Не удалось изменить");}
        return 0;
    case WM_LBUTTONUP:if(drag.action==FileRow){bool add=short(LOWORD(lp))>232&&short(LOWORD(lp))<timelineEnd;endDrag();if(add)action(AddFile);return 0;}if(drag.action){dragTo({short(LOWORD(lp)),short(HIWORD(lp))});endDrag();}return 0;
    case WM_CAPTURECHANGED:if(drag.action)endDrag();return 0;
    case WM_MOUSEMOVE:{
        POINT pt{short(LOWORD(lp)),short(HIWORD(lp))};int next=0;
        if(drag.action==FileRow){SetCursor(LoadCursorW(nullptr,IDC_CROSS));return 0;}
        if(drag.action){dragTo(pt);return 0;}
        for(auto& hit:hits)if(PtInRect(&hit.r,pt))next=hit.action;
        if(next!=hovered){hovered=next;update();}
        if(next)SetCursor(LoadCursorW(nullptr,IDC_HAND));
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);return 0;
    }
    case WM_MOUSELEAVE:hovered=0;update();return 0;
    case WM_MOUSEWHEEL:{
        bool up=short(HIWORD(wp))>0;
        POINT pt{short(LOWORD(lp)),short(HIWORD(lp))};ScreenToClient(h,&pt);
        RECT r;GetClientRect(h,&r);
        if(LOWORD(wp)&MK_CONTROL)action(up?ZoomIn:ZoomOut);
        else if(LOWORD(wp)&MK_SHIFT)action(up?Taller:Shorter);
        else if(showBrowser&&pt.x<236)action(up?FilesUp:FilesDown);
        else action(up?ScrollUp:ScrollDown);
        return 0;}
    case WM_TIMER:if(cue.active()&&cue.done){cue.stop();audition={};previewing=false;if(!player.active())KillTimer(window,1);}
    if(player.recording()&&player.done){action(Stop);return 0;}
    if(player.active()&&player.done){
        player.stop();if(!cue.active())KillTimer(window,1);finishMix();status=player.failed?bi(L"WASAPI unavailable. Check the Windows output device.",L"Проверьте устройство вывода WASAPI."):bi(L"Playback complete.",L"Воспроизведение завершено.");if(player.gaps)status+=bi(L"   /   Possible underruns: ",L"   /   Возможные пропуски: ")+std::to_wstring(player.gaps.load());
    }update();return 0;
    case WM_SYSKEYDOWN:case WM_KEYDOWN:
        if(keys::dispatch(h,keys::currentKey(wp,lp),lp&(1LL<<30)))return 0;
        return DefWindowProcW(h,m,wp,lp);
    case WM_CLOSE:if(drag.action)endDrag();if(player.recording()){action(Stop);return 0;}if(!dirty||MessageBoxW(h,bi(L"Close without saving changes?",L"Закрыть без сохранения изменений?"),L"VaymStudio",MB_YESNO|MB_ICONWARNING)==IDYES)DestroyWindow(h);return 0;
    case WM_DESTROY:if(mixWindow){console::persist();DestroyWindow(mixWindow);}cleanPreview();for(auto f:{regular,bold,small,title})DeleteObject(f);PostQuitMessage(0);return 0;
    }return DefWindowProcW(h,m,wp,lp);
}
}
#include "splash.inc"
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int show){
    if(wcsstr(args,L"--render-plugin")==args){
        int count=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
        int result=pluginWorker(count,argv);LocalFree(argv);return result;
    }
    struct Com {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~Com(){if(SUCCEEDED(hr))CoUninitialize();}} com;
    SetProcessDPIAware();
    auto font=[](int sz,int weight){return CreateFontW(-sz,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");};
    regular=font(16,FW_NORMAL);bold=font(16,FW_SEMIBOLD);small=font(13,FW_NORMAL);title=font(27,FW_BOLD);
    auto icon=[&](int size){
        return static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,size,size,LR_SHARED));
    };
    brand=icon(256);
    WNDCLASSEXW cls{};cls.cbSize=sizeof(cls);
    cls.hIcon=icon(GetSystemMetrics(SM_CXICON));
    cls.hIconSm=icon(GetSystemMetrics(SM_CXSMICON));cls.lpfnWndProc=proc;cls.hInstance=instance;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=L"VaymStudioPrototype";RegisterClassExW(&cls);
    window=CreateWindowExW(0,cls.lpszClassName,L"VaymStudio — VAYM Audio",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1450,940,nullptr,nullptr,instance,nullptr);
    if(!window)return 1;
    hiddenTest=wcsstr(args,L"--") == args;
    russian=GetPrivateProfileIntW(L"UI",L"Russian",1,languageFile().c_str())!=0;
    bool splashTest=std::wstring(args)==L"--splash-test";
    bool loaded=false;
    if(splashTest||(!hiddenTest&&show!=SW_HIDE&&show!=SW_SHOWMINIMIZED&&show!=SW_SHOWMINNOACTIVE)){
        try{
            if(splashTest&&!splash::preview())return 74;
            splash::start(instance,splashTest);loaded=true;
        }catch(...){if(splashTest)return 75;}
    }
    if(!loaded){
        keys::init();if(!hiddenTest){theme(-1);keys::read(keys::path());}
        language(russian,false);DragAcceptFiles(window,TRUE);project=demo();calculate();
    }
    if(splashTest){bool ok=!project.tracks.empty()&&!splash::active&&GetMenu(window);DestroyWindow(window);return ok?0:76;}
    if(std::wstring(args)==L"--keys-test"){
        using namespace keys;
        if(!valid(defaults[0])||!valid(defaults[1]))return 51;
        if(hint(ToggleMixer)!=L"F2"||hint(EqOpen)!=L"F3"||hint(ToggleBrowser)!=L"F4"||hint(Channel)!=L"E")return 52;
        if(find(L"Ctrl+Z",2)<0||commands[find(L"Ctrl+Z",2)].action!=MixUndoCmd)return 53;
        action(KeySettings);
        if(!dialog||SendMessageW(list,LB_GETCOUNT,0,0)!=N||dispatch(search,L"Ctrl+O",false))return 54;
        SendMessageW(profiles,CB_SETCURSEL,1,0);SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(1,CBN_SELCHANGE),LPARAM(profiles));
        if(hint(ToggleMixer)!=L"F3"||hint(EqOpen)!=L"Ctrl+Alt+E"||hint(Open)!=L"Ctrl+O")return 55;
        if(chord(VK_RETURN,true,0)==chord(VK_RETURN,false,0)||chord('1',false,0)==chord(VK_NUMPAD1,false,0)||!chord(VK_F4,false,2).empty())return 56;
        auto idx=find(L"F3",0);if(idx<0||conflict(active(),idx,1,L"F4")<0)return 57;
        fillList(idx);listening=1;bindKey(L"Ctrl+F8");
        if(profile!=2||find(L"Ctrl+F8",0)!=idx)return 58;
        auto muteKey=find(L"M",1);if(muteKey<0)return 67;
        auto initialMute=current()->mute;auto originalGain=current()->gainDb;
        macro={muteKey};for(int i=0;i<N;i++)if(commands[i].action==GainMinus)macro.push_back(i);
        action(RunMacro);if(current()->mute==initialMute||current()->gainDb!=originalGain-1)return 68;
        action(Undo);if(current()->mute!=initialMute||current()->gainDb!=originalGain)return 69;
        auto file=std::filesystem::temp_directory_path()/(L"vaym-keys-"+std::to_wstring(GetCurrentProcessId())+L".vkeys");
        if(!keys::write(file))return 59;
        profile=0;custom=defaults[0];macro.clear();
        if(!keys::read(file)||macro.size()!=2||profile!=2||find(L"Ctrl+F8",0)!=idx)return 60;
        {std::ofstream bad(file);bad<<"VAYMKEYS1 1 1\\ninvalid";} 
        bool rejected=!keys::read(file);std::filesystem::remove(file);
        if(!rejected||profile!=2)return 61;
        auto before=showBrowser;dispatch(window,L"F5",true);if(showBrowser!=before)return 62;
        dispatch(window,L"F5",false);if(showBrowser==before)return 63;
        if(dispatch(search,L"Backspace",false)||dispatch(list,L"Ctrl+C",false))return 64;
        selected=0;rangeLane=0;rangeStart=17;rangeEnd=51;auto length=current()->audio.frames();
        dispatch(window,L"Ctrl+C",false);if(!cutBuffer||cutBuffer->audio.frames()!=34||current()->audio.frames()!=length)return 65;
        dispatch(window,L"Delete",false);
        if(current()->audio.frames()!=length-34||cutBuffer->audio.frames()!=34)return 70;
        dispatch(window,L"Backspace",false);if(current()->audio.frames()!=length-34)return 71;
        action(Undo);if(current()->audio.frames()!=length)return 72;
        project={};if(can(Del)||can(CopyPart))return 66;
        DestroyWindow(window);return 0;
    }
    if(std::wstring(args)==L"--live-test"){
        hiddenTest=true;
        try{
            namespace fs=std::filesystem;
            auto dir=fs::temp_directory_path()/("vaym-drop-"+std::to_string(GetCurrentProcessId()));
            if(!fs::create_directory(dir))return 30;
            Audio silence;silence.samples.resize(rate*6);
            auto wav=dir/L"silent.wav",mp3=dir/L"тест.MP3";
            writeWav(wav,silence);writeMp3(mp3,silence,192);
            std::wstring paths=wav.wstring()+L'\0'+mp3.wstring()+L'\0';
            auto bytes=(paths.size()+1)*sizeof(wchar_t);
            auto handle=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(DROPFILES)+bytes);
            auto drop=static_cast<DROPFILES*>(GlobalLock(handle));
            drop->pFiles=sizeof(DROPFILES);drop->fWide=TRUE;
            memcpy(drop+1,paths.c_str(),bytes);GlobalUnlock(handle);
            project={};
            SendMessageW(window,WM_DROPFILES,WPARAM(handle),0);

            if(project.tracks.size()!=2)return 31;
            SendMessageW(window,WM_KEYDOWN,VK_F3,0);
            if(!eqWindow)return 32;
            action(Play);
            for(int i=0;i<200&&!player.position&&!player.done;++i)Sleep(10);
            auto start=player.position.load();
            if(!start||player.failed)return 33;
            for(int i=0;i<12;++i){
                action(i%2?HighMinus:LowPlus);
                SendMessageW(eqWindow,WM_LBUTTONDOWN,0,MAKELPARAM(352,289));
                SendMessageW(eqWindow,WM_LBUTTONUP,0,MAKELPARAM(352,289));
                action(Mute);action(Solo);action(PanLeft);action(GainMinus);action(Delay);action(Comp);action(Sat);
                Sleep(25);
                if(!player.active()||player.done||player.position<start)return 34;
            }
            if(player.position<=start||current()->fx.mids[1]!=8||player.gaps)return 35;
            addAudio(wav,true);Sleep(80);
            if(!cue.active()||cue.failed||!player.active()||player.done)return 40;
            action(StopCue);
            fs::remove(wav);fs::remove(mp3);fs::remove(dir);
            size_t previous=player.position.load();
            SendMessageW(window,WM_KEYDOWN,'E',0);if(!channelWindow)return 37;
            SendMessageW(channelWindow,WM_LBUTTONDOWN,0,MAKELPARAM(420,520));
            SendMessageW(channelWindow,WM_MOUSEMOVE,0,MAKELPARAM(460,512));
            SendMessageW(channelWindow,WM_LBUTTONUP,0,MAKELPARAM(460,512));
            if(current()->fx.bellDb!=6||!player.active())return 41;
            for(int id:{Plate,DeEss,NoiseGate,DryRoom,ToEnglish,ToRussian,Loop,MasterToggle,MasterGainMinus,MasterCeilPlus,Duplicate,Undo,Redo,AutoMix,AutoMaster,Vocal,Air,ResetFX,ToggleMixer,ToggleBrowser,Play,Loop}){
                action(id);Sleep(28);
                if(!player.active()||player.done||player.position<previous)return 38;
                previous=player.position.load();
            }
            if(!mixWindow)return 44;
            console::link.resize(project.tracks.size());
            console::save();console::writing=0;console::baseline=project.tracks[0].gainDb;
            for(int j=0;j<10;j++){console::set(0,1,-12+j);console::set(0,2,j*3);console::writePoint();Sleep(12);}
            console::writing=-1;
            if(project.tracks[0].curve.size()<2)return 45;
            console::history(false);
            if(!player.active()||player.done||!russian||!project.master.enabled||player.gaps)return 39;
            SendMessageW(window,WM_KEYDOWN,VK_SPACE,0);Sleep(100);
            if(!player.paused)return 42;
            player.seek=rate/4;
            SendMessageW(window,WM_KEYDOWN,VK_SPACE,0);Sleep(180);
            if(player.paused||!player.active()||player.position<rate/4||player.position>rate)return 43;
            action(Stop);
        }catch(...){return 36;}
        DestroyWindow(window);return 0;
    }
    if(std::wstring(args)==L"--self-test"){
        hiddenTest=true;
        HDC dc=GetDC(window),mem=CreateCompatibleDC(dc);
        auto bmp=CreateCompatibleBitmap(dc,1280,920);
        auto prev=SelectObject(mem,bmp);
        render(mem,1280,920);
        bool ok=brand&&cls.hIcon&&cls.hIconSm&&hits.size()>20&&GetPixel(mem,0,0)==bg;
        action(ToggleMixer);ok=ok&&mixWindow;
        {
            auto snapshot=console::capture();
            auto& lane=project.tracks.at(0);lane.strip.group=1;
            lane.strip.sends[0].on=true;lane.strip.rack[0]={2};
            project.tracks.at(1).strip.rack[0]={4};
            project.tracks.at(2).strip.rack[0]={6};
            Stream preview(project,false,true);
            std::vector<ChannelLevel> channels(project.tracks.size());
            player.levels=channels;player.mixStream=&preview;player.publish(project);
            std::array<float,1024> audio{};
            for(int j=0;j<380;j++)preview.read(audio.data(),512,channels);
            double l=0,r=0,sum=0,lr=0,ls=0,rs=0;
            for(int j=0;j<1024;j+=2){
                double a=audio[j],b=audio[j+1];l=std::max(l,std::abs(a));r=std::max(r,std::abs(b));ls+=a*a;rs+=b*b;lr+=a*b;
            }
            player.masterL=float(l);player.masterR=float(r);player.masterRms=float(std::sqrt((ls+rs)/1024));player.correlation=float(lr/std::sqrt(ls*rs+1e-20));
            console::page=3;console::width=142;console::draw(mem,1280,920);
            player.levels={};player.mixStream=nullptr;console::restore(snapshot);
        }
        if(GetEnvironmentVariableW(L"VAYM_TEST_BITMAP",nullptr,0)){
            SelectObject(mem,prev);
            BITMAPINFO info{};auto& hdr=info.bmiHeader;
            hdr.biSize=sizeof(hdr);hdr.biWidth=1280;hdr.biHeight=920;hdr.biPlanes=1;hdr.biBitCount=32;
            std::vector<char> data(1280*920*4);
            GetDIBits(dc,bmp,0,920,data.data(),&info,DIB_RGB_COLORS);
            BITMAPFILEHEADER bf{};bf.bfType=0x4d42;bf.bfOffBits=sizeof(bf)+sizeof(hdr);bf.bfSize=bf.bfOffBits+data.size();
            if(auto file=fopen("MixConsoleFinal.bmp","wbx")){fwrite(&bf,sizeof(bf),1,file);fwrite(&hdr,sizeof(hdr),1,file);fwrite(data.data(),1,data.size(),file);fclose(file);}
        }
        SelectObject(mem,prev);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(window,dc);
        auto gesture=[&](int kind,int dx,int dy){
            for(auto hit:hits)if(hit.action==kind&&hit.channel==0){
                POINT p{hit.r.left+9,hit.r.top+9};
                pointerDown(p,false);dragTo({p.x+dx,p.y+dy});endDrag();return true;
            }
            return false;
        };
        console::save();console::set(0,1,-17);ok=ok&&project.tracks[0].gainDb==-17;console::history(false);
        auto reference=project.render().samples;
        ok=ok&&gesture(Fader,0,62)&&project.render().samples!=reference;
        action(Undo);ok=ok&&project.render().samples==reference;
        action(Redo);ok=ok&&project.render().samples!=reference;action(Undo);
        ok=ok&&gesture(Balance,90,0)&&project.tracks[0].pan>0;action(Undo);
        ok=ok&&gesture(Clip,int(scale*.51),0)&&project.tracks[0].startSeconds==.5;action(Undo);
        for(auto hit:hits)if(hit.action==Clip&&hit.channel==0){
            POINT pt{hit.r.left+30,(hit.r.top+hit.r.bottom)/2};
            pointerDown(pt,false);dragTo({pt.x,pt.y+10});endDrag();
            ok=ok&&current()->curve.size()==1&&current()->curve.front().db<0;action(Undo);
            action(SelectRange);pointerDown(pt,false);dragTo({pt.x+40,pt.y});endDrag();
            auto len=current()->audio.frames();action(CutPart);ok=ok&&current()->audio.frames()<len;
            action(Undo);ok=ok&&current()->audio.frames()==len;break;
        }
        action(Duplicate);ok=ok&&project.tracks.size()==4;action(Undo);selected=0;
        action(ToEnglish);
        wchar_t menuLabel[64]{};GetMenuStringW(GetMenu(window),0,menuLabel,64,MF_BYPOSITION);
        ok=ok&&std::wstring(menuLabel)==L"File";
        action(ToRussian);GetMenuStringW(GetMenu(window),0,menuLabel,64,MF_BYPOSITION);
        ok=ok&&std::wstring(menuLabel)==L"Файл";
        action(Vocal);ok=ok&&current()->fx.mids[2]==3;action(Undo);
        action(Mute);ok=ok&&project.tracks[0].mute;action(Undo);
        ok=ok&&!project.tracks[0].mute;
        Audio fake;fake.samples={.25f,-.5f};
        commitTake(std::move(fake));
        ok=ok&&project.tracks.size()==4&&project.tracks.back().audio.samples[1]==-.5f;
        action(Undo);ok=ok&&project.tracks.size()==3&&!undoTake;
        action(Redo);ok=ok&&project.tracks.size()==4&&undoTake;
        DestroyWindow(window);return ok?0:2;
    }
    if(std::wstring(args)==L"--browser-test"){
        try{
            namespace fs=std::filesystem;
            auto dir=fs::temp_directory_path()/("vaym-test-"+std::to_string(GetCurrentProcessId()));
            if(!fs::create_directory(dir))return 20;
            Audio silence;silence.samples.resize(rate/2);
            auto file=dir/L"silent.wav";writeWav(file,silence);
            scanFolder(dir);
            if(files.size()!=1)return 21;
            settings.loop=true;
            addAudio(files[0],true);
            for(int i=0;i<400&&!cue.done;++i)Sleep(10);
            if(cue.failed||!cue.done||project.tracks.size()!=3)return 22;
            action(StopCue);
            addAudio(files[0],false);
            fs::remove(file);fs::remove(dir);
            if(project.tracks.size()!=4)return 23;
            project.tracks.back().solo=true;
            player.start(project,settings);Sleep(700);
            if(player.done||player.failed)return 24;
            player.paused=true;Sleep(150);auto frozen=player.position.load();Sleep(100);
            if(player.position!=frozen)return 25;
            player.paused=false;Sleep(100);
            if(player.position==frozen||player.done)return 26;
        }catch(...){return 27;}
        DestroyWindow(window);return 0;
    }
    if(std::wstring(args)==L"--transport-test"){
        try{
            auto out=endpoints(false);
            if(out.size()<2||endpoints(true).empty())return 10;
            for(auto& t:project.tracks)t.audio.samples.assign(rate*16,0.f);
            settings.output.id=L"invalid-vaym-device";
            player.start(project,settings);
            for(int i=0;i<500&&!player.done;++i)Sleep(10);
            if(!player.done||!player.failed)return 11;
            settings.output=out[1];
            settings.bufferMs=80;
            player.start(project,settings);
            for(int i=0;i<300&&!player.position&&!player.done;++i)Sleep(10);
            if(!player.position||player.failed)return 12;
            player.stop();
            if(player.active()||player.position)return 13;
            settings.output={};
            settings.bufferMs=40;
            player.start(project,settings);
            for(int i=0;i<1200&&!player.done;++i)Sleep(10);
            if(!player.done||player.failed||player.position!=8*rate)return 14;
            if(player.gaps)return 15;
        }catch(...){return 16;}
        DestroyWindow(window);return 0;
    }
    if(std::wstring(args)==L"--device-test"){
        for(auto& t:project.tracks)t.audio.samples.assign(rate/2,0.f);
        player.start(project);
        for(int i=0;i<500&&!player.done;++i)Sleep(10);
        bool ok=player.done&&!player.failed&&player.position==rate/4;
        DestroyWindow(window);return ok?0:3;
    }
    ShowWindow(window,show);UpdateWindow(window);MSG msg;
    while(GetMessageW(&msg,nullptr,0,0)>0){if(keys::capture(msg))continue;TranslateMessage(&msg);DispatchMessageW(&msg);}return int(msg.wParam);
}
