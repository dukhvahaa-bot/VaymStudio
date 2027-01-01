namespace keys {
struct Command {
    const char* id;const char* scope;const wchar_t *en,*ru;
    int action;const wchar_t *original,*familiar;
};
constexpr Command commands[]{
#include "registry.inc"
};
constexpr int N=std::size(commands);
using Pair=std::array<std::wstring,2>;
using Map=std::array<Pair,N>;
Map custom,defaults[2];
int profile=0,base=0;
std::vector<int> macro;
bool batching=false;
bool step(int a){return a>=GainMinus&&a<=Delay;}
std::wstring hover(int a,const std::wstring& fallback){
    for(int i=0;i<N;i++)if(a&&commands[i].action==a){
        auto v=(profile==2?custom:defaults[profile])[i];
        return std::wstring(bi(commands[i].en,commands[i].ru))+L"    "+v[0]+L"   "+v[1];
    }
    return fallback;
}

HWND dialog,search,list,profiles,filter,note;
int listening=-1;
std::filesystem::path projectFile;
std::wstring title(int i){auto& c=commands[i];return bi(c.en,c.ru);}
std::wstring key(int vk,bool ext=false){
    if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9'))return std::wstring(1,wchar_t(vk));
    if(vk>=VK_F1&&vk<=VK_F24)return L"F"+std::to_wstring(vk-VK_F1+1);
    if(vk>=VK_NUMPAD0&&vk<=VK_NUMPAD9)return L"Numpad"+std::to_wstring(vk-VK_NUMPAD0);
    switch(vk){
    case VK_RETURN:return ext?L"NumpadEnter":L"Enter";
    case VK_ADD:return L"NumpadAdd";case VK_SUBTRACT:return L"NumpadSubtract";
    case VK_MULTIPLY:return L"NumpadMultiply";case VK_DIVIDE:return L"NumpadDivide";
    case VK_DECIMAL:return L"NumpadDecimal";case VK_PAUSE:return L"Pause";case VK_SPACE:return L"Space";
    case VK_LEFT:return L"Left";case VK_RIGHT:return L"Right";case VK_UP:return L"Up";case VK_DOWN:return L"Down";
    case VK_BACK:return L"Backspace";case VK_DELETE:return L"Delete";case VK_ESCAPE:return L"Escape";
    case VK_HOME:return L"Home";case VK_END:return L"End";case VK_INSERT:return L"Insert";
    case VK_PRIOR:return L"PageUp";case VK_NEXT:return L"PageDown";
    case VK_OEM_PLUS:return L"Equals";case VK_OEM_MINUS:return L"Minus";case VK_OEM_PERIOD:return L"Period";
    case VK_OEM_COMMA:return L"Comma";case VK_OEM_4:return L"BracketLeft";case VK_OEM_6:return L"BracketRight";
    }return {};
}
std::wstring chord(int vk,bool ext,int mods){
    auto v=key(vk,ext);
    if(v.empty()||mods>7||vk==VK_F12||(mods&2&&(vk==VK_SPACE||vk==VK_F4||vk==VK_ESCAPE))||
        (mods&1&&vk==VK_ESCAPE)||(mods==3&&vk==VK_DELETE))return {};
    return std::wstring(mods&1?L"Ctrl+":L"")+(mods&2?L"Alt+":L"")+(mods&4?L"Shift+":L"")+v;
}
bool down(int k){return (GetKeyState(k)&0x8000)!=0;}
std::wstring currentKey(WPARAM vk,LPARAM lp){
    if(down(VK_LWIN)||down(VK_RWIN)||down(VK_RMENU)&&down(VK_CONTROL))return {};
    return chord(int(vk),lp&(1LL<<24),down(VK_CONTROL)+2*down(VK_MENU)+4*down(VK_SHIFT));
}
bool mixer(int i){return std::string_view(commands[i].scope)=="mixer";}
int context(int i){
    auto s=std::string_view(commands[i].scope);
    return mixer(i)?2:s=="global"?0:1;
}
const Map& active(){return profile==2?custom:defaults[profile];}
int conflict(const Map& map,int index,int which,const std::wstring& v){
    if(v.empty())return -1;
    for(int j=0;j<N;j++)if(commands[j].action&&context(index)==context(j))
        for(int k=0;k<2;k++)if((j!=index||k!=which)&&map[j][k]==v)return j;
    return -1;
}
bool valid(const Map& map){
    for(int i=0;i<N;i++)for(int k=0;k<2;k++){
        auto& v=map[i][k];if(v.empty())continue;
        if(!commands[i].action||conflict(map,i,k,v)>=0)return false;
        bool found=false;for(int mod=0;mod<8&&!found;mod++)for(int vk=1;vk<256&&!found;vk++)
            found=chord(vk,false,mod)==v||(vk==VK_RETURN&&chord(vk,true,mod)==v);
        if(!found)return false;
    }return true;
}
void init(){
    for(int i=0;i<N;i++)if(commands[i].action){
        defaults[0][i][0]=commands[i].original;
        std::wstring s=commands[i].familiar;auto p=s.find(L';');
        defaults[1][i][0]=s.substr(0,p);
        if(p!=s.npos)defaults[1][i][1]=s.substr(p+1);
    }
    custom=defaults[0];
}
int find(const std::wstring& v,int ctx){
    if(v.empty())return -1;
    int global=-1;
    for(int i=0;i<N;i++)if(commands[i].action&&(active()[i][0]==v||active()[i][1]==v)){
        if(context(i)==ctx)return i;
        if(!context(i))global=i;
    }return global;
}
std::wstring hint(int a){
    for(int i=0;i<N;i++)if(commands[i].action==a)return active()[i][0].empty()?active()[i][1]:active()[i][0];
    return {};
}
std::wstring label(int a,std::wstring s){
    auto p=s.find(L'\t');if(p!=s.npos)s.resize(p);
    for(auto suffix:{L"   F3",L"   E",L"   Ctrl+X",L"   Ctrl+V",L"    Ctrl+D"})if(s.ends_with(suffix))s.resize(s.size()-wcslen(suffix));
    auto k=hint(a);return k.empty()?s:s+L"\t"+k;
}
bool can(int a){
    if(!a)return false;
    if(player.recording())return a==Stop||a==PlayToggle||a==Record;
    if(step(a))return current()!=nullptr;
    switch(a){
    case RunMacro:return current()&&!macro.empty();
    case DeleteSelection:case CutPart:case CopyPart:return current()&&rangeLane==selected&&rangeStart!=rangeEnd;
    case PastePart:return bool(cutBuffer);
    case Play:return !project.tracks.empty();
    case Pause:return player.active();
    case Del:case SplitHere:case Mute:case Solo:case Duplicate:case Glue:case FadeIn:case FadeOut:
    case Comp:case Sat:case Delay:case DeEss:case NoiseGate:case Spaces:case ClearLine:case GainMinus:case GainPlus:return current()!=nullptr;
    default:return true;
    }
}
bool dispatch(HWND h,const std::wstring& v,bool repeat){
    if(!h)return false;
    if(h!=window&&h!=mixWindow&&h!=channelWindow&&h!=eqWindow)return false;
    int i=find(v,h==mixWindow?2:1);
    if(i<0)return false;
    int a=commands[i].action;
    if(repeat||!can(a))return true;
    if((h==channelWindow&&a==Channel)||(h==eqWindow&&a==EqOpen))ShowWindow(h,SW_HIDE);
    else action(a);
    return true;
}
std::filesystem::path path(){auto f=languageFile();return f.empty()?f:f.parent_path()/L"shortcuts.vkeys";}
bool write(const std::filesystem::path& f){
    if(f.empty())return false;
    std::error_code ec;std::filesystem::create_directories(f.parent_path(),ec);
    auto tmp=f;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::ofstream out(tmp,std::ios::trunc);if(!out)return false;
    out<<"VAYMKEYS1 "<<profile<<" "<<base<<"\n";
    for(int i=0;i<N;i++)if(commands[i].action)
        out<<commands[i].id<<" "<<(custom[i][0].empty()?"-":utf8(custom[i][0]))<<" "<<(custom[i][1].empty()?"-":utf8(custom[i][1]))<<"\n";
    for(int i:macro)out<<"@step "<<commands[i].id<<" -\n";
    out.close();
    if(out&&MoveFileExW(tmp.c_str(),f.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    std::filesystem::remove(tmp,ec);return false;
}
bool read(const std::filesystem::path& f){
    std::error_code ec;if(std::filesystem::file_size(f,ec)>65536||ec)return false;
    std::ifstream in(f);std::string id,x,y;int p,b;
    if(!(in>>id>>p>>b)||id!="VAYMKEYS1"||p<0||p>2||b<0||b>1)return false;
    std::vector<int> sequence;Map m{};bool seen[N]{};
    while(in>>id){
        if(!(in>>x>>y)||x.size()>48||y.size()>48)return false;
        bool isStep=id=="@step";
        int j=0;while(j<N&&(isStep?x:id)!=commands[j].id)j++;
        if(isStep){
            if(j>=N||!step(commands[j].action)||sequence.size()>=32||y!="-")return false;
            sequence.push_back(j);continue;
        }
        if(j==N||!commands[j].action||seen[j])return false;
        seen[j]=true;m[j]={x=="-"?L"":wide(x),y=="-"?L"":wide(y)};
    }
    for(int j=0;j<N;j++)if(commands[j].action&&!seen[j])return false;
    if(!valid(m))return false;
    macro=std::move(sequence);custom=std::move(m);base=b;profile=p;return true;
}
int selectedRow(){
    int k=int(SendMessageW(list,LB_GETCURSEL,0,0));return k<0?-1:int(SendMessageW(list,LB_GETITEMDATA,k,0));
}
void info(const std::wstring& s){SetWindowTextW(note,s.c_str());}
void describe(){
    int i=selectedRow();if(i<0){info(L"");return;}
    std::wstring description=wide(commands[i].id)+L"   /   "+wide(commands[i].scope);
    if(!commands[i].action)description+=bi(L"    •    Not implemented",L"    •    Ещё не реализовано");
    else if(!can(commands[i].action))description+=bi(L"    •    Unavailable now",L"    •    Сейчас недоступно");
    info(description);
}
void fillList(int target=-1){
    wchar_t q[180]{};GetWindowTextW(search,q,180);
    int f=int(SendMessageW(filter,CB_GETCURSEL,0,0));
    SendMessageW(list,WM_SETREDRAW,FALSE,0);SendMessageW(list,LB_RESETCONTENT,0,0);
    int pick=0;
    for(int i=0;i<N;i++){
        auto& v=active()[i];bool assigned=!v[0].empty()||!v[1].empty();
        if((f==1&&!assigned)||(f==2&&assigned)||(f==3&&v==defaults[profile==2?base:profile][i])||(f==4&&commands[i].action))continue;
        std::wstring line=title(i)+L"\t"+(commands[i].action?v[0]:bi(L"Planned",L"В плане"))+L"\t"+v[1];
        auto index=line+L" "+wide(commands[i].id)+L" "+commands[i].original+L" "+commands[i].ru+L" "+commands[i].en;
        if(*q&&FindNLSStringEx(LOCALE_NAME_USER_DEFAULT,FIND_FROMSTART|NORM_IGNORECASE,index.c_str(),-1,q,-1,nullptr,nullptr,nullptr,0)<0)continue;
        auto k=SendMessageW(list,LB_ADDSTRING,0,LPARAM(line.c_str()));
        SendMessageW(list,LB_SETITEMDATA,k,i);if(i==target)pick=int(k);
    }
    SendMessageW(list,LB_SETCURSEL,pick,0);SendMessageW(list,WM_SETREDRAW,TRUE,0);
    InvalidateRect(list,nullptr,TRUE);describe();
}
void commit(int i=-1){
    listening=-1;SendMessageW(profiles,CB_SETCURSEL,profile,0);
    auto old=GetMenu(window);SetMenu(window,mainMenu());DrawMenuBar(window);if(old)DestroyMenu(old);
    if(eqWindow)SetWindowTextW(eqWindow,(L"VaymEQ   "+hint(EqOpen)).c_str());
    fillList(i);update();
    status=bi(L"Shortcut profile changed",L"Профиль клавиш обновлён");
    if(!hiddenTest&&!write(path()))info(bi(L"Save failed. Session only.",L"Не удалось сохранить. Изменения действуют до выхода."));
}
void bindKey(std::wstring v){
    int i=selectedRow(),k=listening;listening=-1;
    if(i<0||!commands[i].action||k<0)return;
    Map m=active();
    int j=conflict(m,i,k,v);
    if(j>=0){
        auto msg=v+L" — "+title(j)+L" ("+wide(commands[j].scope)+L")\n"+bi(L"Replace? No keeps the old binding. Cancel to try another key.",L"Заменить? «Нет» оставит назначение. «Отмена» позволит нажать другую клавишу.");
        int answer=MessageBoxW(dialog,msg.c_str(),L"VaymStudio",MB_YESNOCANCEL|MB_DEFBUTTON2);
        if(answer!=IDYES){if(answer==IDCANCEL){SetFocus(dialog);listening=k;}else describe();return;}
        for(auto& x:m[j])if(x==v)x.clear();
    }
    if(profile!=2&&custom!=defaults[base]&&MessageBoxW(dialog,bi(L"Replace saved Custom with this profile and edit?",L"Заменить сохранённый Custom копией текущего профиля и изменить её?"),L"Custom",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    m[i][k]=v;if(profile!=2)base=profile;
    custom=std::move(m);profile=2;commit(i);
}
bool capture(MSG& msg){
    if(listening<0||!dialog||msg.hwnd!=dialog||(msg.message!=WM_KEYDOWN&&msg.message!=WM_SYSKEYDOWN))return false;
    if(msg.wParam==VK_F4&&down(VK_MENU))return false;
    if(msg.lParam&(1LL<<30))return true;
    auto v=currentKey(msg.wParam,msg.lParam);if(!v.empty())bindKey(v);return true;
}
void transfer(bool exporting){
    wchar_t buffer[2048]{};
    OPENFILENAMEW d{sizeof(d)};d.hwndOwner=dialog;d.lpstrFilter=L"VaymStudio (*.vkeys)\0*.vkeys\0\0";d.lpstrDefExt=L"vkeys";d.lpstrFile=buffer;d.nMaxFile=2048;
    d.Flags=OFN_NOCHANGEDIR|(exporting?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!(exporting?GetSaveFileNameW(&d):GetOpenFileNameW(&d)))return;
    if(exporting){if(!_wcsicmp(std::filesystem::path(buffer).extension().c_str(),L".vkeys")&&write(buffer))return;}
    else if(MessageBoxW(dialog,bi(L"Replace Custom and activate imported settings?",L"Заменить Custom и применить импортированные настройки?"),L"VaymStudio",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    else if(read(buffer)){commit();return;}
    info(bi(L"File error or conflicting bindings",L"Ошибка файла или конфликт назначений"));
}
void run(){
    int i=selectedRow();if(i<0||!can(commands[i].action)){describe();return;}
    int a=commands[i].action;ShowWindow(dialog,SW_HIDE);action(a);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    try{
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLOREDIT){
        auto d=HDC(wp);SetTextColor(d,ink);SetBkColor(d,panel);SetDCBrushColor(d,panel);return LRESULT(GetStockObject(DC_BRUSH));
    }
    if(msg==WM_ERASEBKGND){fill(HDC(wp),0,0,750,590,bg);return 1;}
    if(msg==WM_CLOSE){listening=-1;ShowWindow(h,SW_HIDE);return 0;}
    if(msg==WM_DESTROY){listening=-1;dialog=nullptr;return 0;}
    if(msg==WM_KILLFOCUS&&listening>=0){listening=-1;describe();}
    if(msg==WM_COMMAND){
        int id=LOWORD(wp),event=HIWORD(wp);int i=selectedRow();
        if(id==1&&event==CBN_SELCHANGE){profile=int(SendMessageW(profiles,CB_GETCURSEL,0,0));commit(i);}
        if((id==2&&event==EN_CHANGE)||(id==3&&event==CBN_SELCHANGE)){listening=-1;fillList();}
        if(id==4&&event==LBN_SELCHANGE){listening=-1;describe();}
        if(id==4&&event==LBN_DBLCLK)run();
        if(id>=10&&id<=13&&i>=0&&commands[i].action){
            listening=(id-10)%2;SetFocus(h);
            if(id>=12)bindKey(L"");else info(bi(L"Press a key combination…",L"Нажмите сочетание клавиш…"));
        }
        if(id>=14)listening=-1;
        if(id==18){
            if(i<0||!step(commands[i].action)||macro.size()>=32){
                info(bi(L"Choose gain, pan, EQ ±, mute, solo, compressor, drive or delay. Max 32 steps.",L"Выберите уровень, панораму, EQ ±, M/S, компрессор, сатурацию или эхо. До 32 шагов."));return 0;
            }
            macro.push_back(i);commit(i);info(std::to_wstring(macro.size())+L" • "+title(i));
        }
        if(id==19){
            std::wstring steps;int n=0;
            for(int j:macro)steps+=std::to_wstring(++n)+L"   "+title(j)+L"\n";
            if(macro.empty())info(bi(L"Empty macro",L"Макрос пуст"));
            else if(MessageBoxW(h,(steps+bi(L"\nRemove last step?",L"\nУбрать последний шаг?")).c_str(),bi(L"Macro",L"Макрос"),MB_YESNO|MB_DEFBUTTON2)==IDYES){macro.pop_back();commit(i);}
        }
        if(id==20&&can(RunMacro)){ShowWindow(h,SW_HIDE);action(RunMacro);}
        if(id==14)run();
        if(id==15&&MessageBoxW(h,bi(L"Reset Custom to selected base?",L"Сбросить Custom до базового профиля?"),L"Custom",MB_YESNO|MB_DEFBUTTON2)==IDYES){
            if(profile!=2)base=profile;custom=defaults[base];profile=2;commit(i);
        }
        if(id==16||id==17)transfer(id==17);
        return 0;
    }
    }catch(...){info(bi(L"Settings error",L"Ошибка настроек"));}
    return DefWindowProcW(h,msg,wp,lp);
}
void open(){
    if(!dialog){
        auto instance=GetModuleHandleW(nullptr);WNDCLASSW c{};c.hInstance=instance;c.hIcon=brand;c.lpfnWndProc=proc;
        c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.lpszClassName=L"VaymBindings";RegisterClassW(&c);
        dialog=CreateWindowW(c.lpszClassName,bi(L"VaymStudio • Commands and shortcuts",L"VaymStudio • Команды и горячие клавиши"),WS_CAPTION|WS_SYSMENU|WS_POPUP,70,50,746,576,window,nullptr,instance,nullptr);
        if(!dialog)throw std::runtime_error("Shortcut window");
        auto make=[&](const wchar_t* type,const wchar_t* caption,int id,int x,int y,int w,int h,DWORD style=0){
            auto ctrl=CreateWindowW(type,caption,WS_CHILD|WS_VISIBLE|style,x,y,w,h,dialog,HMENU(INT_PTR(id)),instance,nullptr);
            SendMessageW(ctrl,WM_SETFONT,WPARAM(regular),FALSE);return ctrl;
        };
        profiles=make(L"COMBOBOX",L"",1,14,14,183,165,CBS_DROPDOWNLIST);
        for(auto s:{L"Vaym Original",L"DAW Familiar",L"Custom"})SendMessageW(profiles,CB_ADDSTRING,0,LPARAM(s));
        search=make(L"EDIT",L"",2,206,14,288,26,ES_AUTOHSCROLL|WS_BORDER);
        SendMessageW(search,0x1501,TRUE,LPARAM(bi(L"Search commands or keys",L"Найти команду или клавишу")));
        filter=make(L"COMBOBOX",L"",3,505,14,209,210,CBS_DROPDOWNLIST);
        for(auto s:{bi(L"All",L"Все"),bi(L"Assigned",L"Назначены"),bi(L"Unassigned",L"Без сочетания"),bi(L"Changed",L"Изменены"),bi(L"Planned",L"В плане")})SendMessageW(filter,CB_ADDSTRING,0,LPARAM(s));
        SendMessageW(filter,CB_SETCURSEL,0,0);
        list=make(L"LISTBOX",L"",4,14,53,700,309,LBS_NOTIFY|LBS_USETABSTOPS|WS_VSCROLL|LBS_NOINTEGRALHEIGHT);
        int tabs[]={159,258};SendMessageW(list,LB_SETTABSTOPS,2,LPARAM(tabs));
        note=make(L"STATIC",L"",5,14,368,700,26);
        int j=0;
        for(auto s:{bi(L"Assign",L"Назначить"),bi(L"Alternate",L"Вторая клавиша"),bi(L"Clear first",L"Убрать первую"),bi(L"Clear second",L"Убрать вторую"),bi(L"Run",L"Выполнить"),bi(L"Reset Custom",L"Сброс Custom"),bi(L"Import",L"Импорт"),bi(L"Export",L"Экспорт")}){
            make(L"BUTTON",s,10+j,14+176*(j%4),401+42*(j/4),170,34);j++;
        }
        make(L"BUTTON",bi(L"+ Macro step",L"+ Шаг макроса"),18,14,485,214,34);
        make(L"BUTTON",bi(L"Steps / remove last",L"Шаги / убрать последний"),19,233,485,247,34);
        make(L"BUTTON",bi(L"Run macro",L"Выполнить макрос"),20,486,485,226,34);
    }
    SendMessageW(profiles,CB_SETCURSEL,profile,0);SetWindowTextW(search,L"");fillList();
    if(!hiddenTest){ShowWindow(dialog,SW_SHOW);SetForegroundWindow(dialog);SetFocus(search);}
}
}
