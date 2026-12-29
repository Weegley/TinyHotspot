#include "hotspot.h"
#include "updates.h"
#include "version.h"
#include <roapi.h>
#include <shellapi.h>

namespace {
using hotspot::State;
constexpr wchar_t name[] = L"TinyHotspot";
constexpr wchar_t windowClass[] = L"TinyHotspot.Window";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t preferences[] = L"Software\\TinyHotspot";
constexpr UINT Tray = WM_APP+1, Changed = WM_APP+2, StartupCheck = WM_APP+3;
enum Command { Start=1, Stop, Autorun, Settings, Update, Quit, Refresh };
enum View { Checking, Running, Stopped, Waiting, Recovering, Offline, Error, Unsupported, StopError };
HWND window;
HANDLE cancel, wake, worker;
LONG request;
bool ru, installed, showing, supervised;
UINT explorerRestart;
NOTIFYICONDATAW tray;
HICON icons[4];
View view;
unsigned number;

PCWSTR tr(PCWSTR en, PCWSTR russian) { return ru ? russian : en; }

bool autorun() {
    return RegGetValueW(HKEY_CURRENT_USER,runKey,name,RRF_RT_REG_SZ,nullptr,nullptr,nullptr)==ERROR_SUCCESS;
}

void setAutorun(bool enable) {
    LSTATUS status;
    if (enable) {
        wchar_t command[MAX_PATH+3];
        DWORD len=GetModuleFileNameW(nullptr,command+1,MAX_PATH);
        if (!len || len>=MAX_PATH) status=ERROR_FILENAME_EXCED_RANGE;
        else {
            command[0]=command[len+1]=L'"';
            command[len+2]=0;
            status=RegSetKeyValueW(HKEY_CURRENT_USER,runKey,name,REG_SZ,command,(len+3)*sizeof(wchar_t));
        }
    } else {
        status=RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,name);
        if (status==ERROR_FILE_NOT_FOUND) status=ERROR_SUCCESS;
    }
    if (status==ERROR_SUCCESS) {
        if (enable) RegDeleteKeyValueW(HKEY_CURRENT_USER,preferences,L"Disabled");
        else {
            DWORD disabled=1;
            status=RegSetKeyValueW(HKEY_CURRENT_USER,preferences,L"Disabled",REG_DWORD,&disabled,sizeof(disabled));
        }
    }
    if (status!=ERROR_SUCCESS)
        MessageBoxW(window,tr(L"Cannot save startup settings.",L"Не удалось сохранить настройку автозапуска."),name,MB_ICONWARNING);
}

// The single 16x16 DIB supplies the alpha mask for all four tray states.
HICON tinted(DWORD color) {
    HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(1),RT_ICON);
    if (!r || SizeofResource(nullptr,r)!=1128) return nullptr;
    auto data=static_cast<const BYTE*>(LockResource(LoadResource(nullptr,r)));
    if (!data) return nullptr;
    DWORD dib[282];
    for (unsigned i=0;i<282;++i) {
        DWORD pixel=reinterpret_cast<const DWORD*>(data)[i];
        dib[i]=(i>=10 && i<266) ? (pixel&0xff000000)|color : pixel;
    }
    return CreateIconFromResourceEx(reinterpret_cast<BYTE*>(dib),sizeof(dib),TRUE,0x30000,16,16,LR_DEFAULTCOLOR);
}

void draw() {
    unsigned color=0;
    PCWSTR label;
    switch(view) {
    case Running: color=1; label=tr(L"Connected devices: %u",L"Подключено устройств: %u"); break;
    case Stopped: label=tr(L"Hotspot off",L"Хот-спот выключен"); break;
    case Waiting: color=2; label=tr(L"Retrying · %u/10",L"Повторный запуск · %u/10"); break;
    case Recovering: color=2; label=tr(L"Restarting · %u/3",L"Перезапуск · %u/3"); break;
    case Offline: color=2; label=tr(L"Waiting for network",L"Ожидание сети"); break;
    case Unsupported: color=3; label=tr(L"Hotspot unavailable (%u)",L"Хот-спот недоступен (%u)"); break;
    case StopError: color=3; label=tr(L"Cannot stop (0x%X)",L"Ошибка остановки (0x%X)"); break;
    case Error: color=3; label=number ? tr(L"Start failed (0x%X)",L"Ошибка запуска (0x%X)") :
        tr(L"Network unavailable",L"Сеть недоступна"); break;
    default: label=tr(L"Checking…",L"Проверка…");
    }
    // All formats above are fixed and fit in the 128-character tooltip.
    lstrcpyW(tray.szTip,L"TinyHotspot\n");
    wsprintfW(tray.szTip+12,label,number);
    tray.hIcon=icons[color];
    if (installed && Shell_NotifyIconW(NIM_MODIFY,&tray)) return;
    installed=Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
    if (installed) {
        tray.uVersion=NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION,&tray);
        KillTimer(window,1);
    } else SetTimer(window,1,3000,nullptr);
}

void signal(Command cmd) {
    InterlockedExchange(&request,cmd);
    SetEvent(wake);
}

void report(View next,unsigned value=0) {
    static View previous=Checking;
    static unsigned count=0;
    if ((previous!=next || count!=value) && PostMessageW(window,Changed,next,value)) {
        previous=next;
        count=value;
    }
}

DWORD WINAPI control(void* context) {
    bool needAck = context != nullptr;
    HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);
    while (FAILED(hr)) {
        report(Error,hr);
        HANDLE retry[]={cancel,wake};
        if (WaitForMultipleObjects(2,retry,FALSE,INFINITE)!=WAIT_OBJECT_0+1) return 1;
        hr=RoInitialize(RO_INIT_MULTITHREADED);
    }
    HANDLE events[]={cancel,wake};
    bool wanted=true, starting=true;
    unsigned failures=0;
    unsigned cleanupAttempts=3;
    DWORD delay=0;
    for (;;) {
        DWORD wait=WaitForMultipleObjects(2,events,FALSE,delay);
        if (wait!=WAIT_TIMEOUT && wait!=WAIT_OBJECT_0+1) break;
        LONG cmd=InterlockedExchange(&request,0);
        if (cmd==Start || cmd==Stop) {
            wanted=cmd==Start;
            starting=wanted;
            failures=0;
            report(Checking);
        }
        delay=15000;
        const bool poll=cmd!=Stop && !starting;
        auto result=cmd==Stop ? hotspot::Stop(cancel) :
                    starting ? hotspot::Start(cancel) : hotspot::Query();
        // Keep rollback available until a separate, successful status poll.
        if (cleanupAttempts && poll && SUCCEEDED(result.error) &&
            (result.state==State::On || (!wanted && result.state==State::Off)) &&
            WaitForSingleObject(cancel,0)==WAIT_TIMEOUT) {
            // Let the UI thread acknowledge before the worker can delete the
            // rollback image. No synchronous cross-thread call on normal starts.
            if (needAck) {
                DWORD_PTR ready = 0;
                if (SendMessageTimeoutW(window,StartupCheck,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK,1000,&ready)
                    && ready) needAck = false;
            }
            if (!needAck) {
                --cleanupAttempts;
                if (updates::ConfirmStartup()) cleanupAttempts=0;
            }
        }
        if (!starting && wanted) {
            if (result.state==State::Off) {
                if (failures>=3) { report(Error); continue; }
                result=hotspot::Start(cancel);
            } else if (result.state!=State::On) {
                // An absent uplink or a transition is not a failed restart.
                report(Offline);
                continue;
            }
        }
        unsigned reason=result.detail ? result.detail : static_cast<unsigned>(result.error);
        if (result.state==State::On) {
            starting=false;
            failures=0;
            report(Running,result.clients);
        } else if (!wanted) {
            if (result.state==State::Off) report(Stopped);
            else if (cmd==Stop) report(StopError,reason);
        } else if (result.state==State::Unavailable) {
            report(Unsupported,result.detail);
            delay=INFINITE;
        } else if (++failures >= (starting ? 10u : 3u)) {
            report(Error,reason);
            delay=starting ? INFINITE : 15000;
        } else {
            report(starting ? Waiting : Recovering,failures);
            delay=starting ? 30000 : 15000;
        }
    }
    RoUninitialize();
    return 0;
}

void menu(POINT pt) {
    if (showing) return;
    HMENU m=CreatePopupMenu();
    if (!m) return;
    showing=true;
    AppendMenuW(m,MF_GRAYED,0,L"TinyHotspot  " TINY_VERSION);
    AppendMenuW(m,MF_GRAYED,0,tray.szTip+12);
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    if (view==Running || view==StopError)
        AppendMenuW(m,0,Stop,tr(L"Stop hotspot",L"Выключить хот-спот"));
    else if (view==Stopped)
        AppendMenuW(m,0,Start,tr(L"Start hotspot",L"Включить хот-спот"));
    else if (view!=Checking)
        AppendMenuW(m,0,Start,tr(L"Retry",L"Повторить"));
    AppendMenuW(m,autorun()?MF_CHECKED:0,Autorun,tr(L"Start at sign-in",L"Автозапуск"));
    AppendMenuW(m,0,Settings,tr(L"Hotspot settings…",L"Параметры хот-спота…"));
    if constexpr (updates::Enabled)
        AppendMenuW(m,supervised?MF_GRAYED:0,Update,tr(L"Check for updates…",L"Проверить обновления…"));
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,0,Quit,tr(L"Exit",L"Выход"));
    SetForegroundWindow(window);
    UINT cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);
    DestroyMenu(m);
    showing=false;
    PostMessageW(window,WM_NULL,0,0);
    switch(cmd) {
    case Quit: PostMessageW(window,WM_CLOSE,0,0); break;
    case Autorun: setAutorun(!autorun()); break;
    case Settings: ShellExecuteW(window,L"open",L"ms-settings:network-mobilehotspot",nullptr,nullptr,SW_SHOWNORMAL); break;
    case Update: updates::Check(window,ru,true); break;
    case Start: case Stop: signal(static_cast<Command>(cmd)); break;
    }
}

LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
    case Tray:
        if (LOWORD(l)==WM_CONTEXTMENU || LOWORD(l)==NIN_SELECT || LOWORD(l)==NIN_KEYSELECT) {
            POINT pt={static_cast<short>(LOWORD(w)),static_cast<short>(HIWORD(w))};
            if (pt.x==-1 && pt.y==-1) GetCursorPos(&pt);
            menu(pt);
        }
        return 0;
    case Changed:
        {
            view=static_cast<View>(w);
            number=static_cast<unsigned>(l);
            draw();
        }
        return 0;
    case StartupCheck:
        if (!supervised) return TRUE;
        if (!installed || !updates::AcknowledgeStartup()) return FALSE;
        supervised=false;
        KillTimer(hwnd,3);
        return TRUE;
    case WM_TIMER:
        // A completed worker request and responsive tray prove startup even
        // without a working uplink. Keep the backup until a healthy poll.
        if (w==3 && view!=Checking && view!=Error) return SendMessageW(hwnd,StartupCheck,0,0);
        if (w==1) draw();
        if (w==2) updates::Check(hwnd,ru,false);
        return 0;
    case WM_POWERBROADCAST:
        if (w==PBT_APMRESUMEAUTOMATIC && !InterlockedCompareExchange(&request,Refresh,0))
            SetEvent(wake);
        return TRUE;
    case WM_DESTROY:
        SetEvent(cancel);
        Shell_NotifyIconW(NIM_DELETE,&tray);
        PostQuitMessage(0);
        return 0;
    }
    if (explorerRestart && msg==explorerRestart) {
        installed=false;
        draw();
        return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
}

int run() {
    HINSTANCE app=GetModuleHandleW(nullptr);
    ru=PRIMARYLANGID(GetUserDefaultUILanguage())==LANG_RUSSIAN;
    static WNDCLASSW cls;
    cls.hInstance=app;
    cls.hIcon=LoadIconW(app,MAKEINTRESOURCEW(1));
    cls.lpfnWndProc=procedure;
    cls.lpszClassName=windowClass;
    if (!RegisterClassW(&cls)) return 1;
    cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if (!cancel || !wake) return 2;
    window=CreateWindowExW(WS_EX_TOOLWINDOW,windowClass,name,WS_POPUP,0,0,0,0,nullptr,nullptr,app,nullptr);
    if (!window) return 3;
    explorerRestart=RegisterWindowMessageW(L"TaskbarCreated");
    DWORD colors[]={0x949ca9,0x19c773,0xf6ad24,0xf24951};
    for (int i=0;i<4;++i) {
        icons[i]=tinted(colors[i]);
        if (!icons[i]) icons[i]=cls.hIcon;
    }
    tray.cbSize=sizeof(tray);
    tray.hWnd=window;
    tray.uID=1;
    tray.uCallbackMessage=Tray;
    tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_SHOWTIP;
    draw();
    if (RegGetValueW(HKEY_CURRENT_USER,preferences,L"Disabled",RRF_RT_REG_DWORD,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND)
        setAutorun(true);
    worker=CreateThread(nullptr,0,control,supervised?window:nullptr,0,nullptr);
    if (!worker) { DestroyWindow(window); return 4; }
    if constexpr (updates::Enabled) {
        if (supervised) SetTimer(window,3,15000,nullptr);
        else updates::Check(window,ru,false);
        SetTimer(window,2,86400000,nullptr);
    }
    MSG msg;
    BOOL result;
    while ((result=GetMessageW(&msg,nullptr,0,0))>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    WaitForSingleObject(worker,3000);
    return result==-1 ? 5 : 0;
}
}

extern "C" void entry() {
    HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\TinyHotspot.Singleton");
    if (!lock) ExitProcess(1);
    bool duplicate=GetLastError()==ERROR_ALREADY_EXISTS;
    supervised=updates::BeginStartup();
    if (duplicate && !supervised) ExitProcess(0);
    int code=run();
    // The parent keeps the singleton until the child has acquired its own
    // reference, or until the restored version is about to be launched.
    updates::InstallOnExit(lock);
    ExitProcess(code);
}
