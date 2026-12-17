#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <commdlg.h>
#include "src/platform/Guard.h"
#include "src/graphics/Surface.h"
Glass glass;
#include "src/dock/Dock.h"
#include "src/topbar/TopBar.h"

void tick() {
    if (busy) return;
    static double last;
    double current=seconds();
    float dt=float(fmin(.032,current-last));
    last=current;
    ULONGLONG now=GetTickCount64();
    POINT cursor;
    GetCursorPos(&cursor);
    static HWND lastForeground;
    HWND foreground=GetForegroundWindow();
    bool foregroundChanged=foreground!=lastForeground;
    lastForeground=foreground;
    if ((now>=nextScan || foregroundChanged || (Windows::rescan && now+96>=nextScan)) && dragging<0) {
        scan();
        layout();
        nextScan=now+120;
    }
    bool animating=false;
    if (!TopBar::tick(glass,cursor,scale,dt,now,animating)) PostQuitMessage(2);
    tickDock(cursor,dt,now,foregroundChanged);
    if (animating) frameMs=8;
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    preview = strstr(args,"--preview")!=nullptr;
    bool test = strstr(args,"--test")!=nullptr;
    HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\qDockAlpha");
    if (!lock || GetLastError()==ERROR_ALREADY_EXISTS) return 1;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(RoInitialize(RO_INIT_SINGLETHREADED))) return 2;
    loadPins();
    WNDCLASSW cls{};
    cls.hInstance=instance;
    cls.lpszClassName=L"qDock";
    cls.lpfnWndProc=procedure;
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    RegisterClassW(&cls);
    dock=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_ACCEPTFILES,
        cls.lpszClassName,L"qDock 0.1.0-alpha",WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
    dockWindow.hwnd=dock;
    layout();
    scan();
    layout();
    if (!dock || !glass.init() || !SetWindowDisplayAffinity(dock,0x11) ||
        !paint({-1,-1}) || !TopBar::init(instance) || !TopBar::draw(glass,{-1,-1},scale)) {
        if (!test) MessageBoxW(nullptr,L"Ошибка инициализации графики",L"qDock",MB_OK);
        return 2;
    }
    if (test) return 0;
    TopBar::tray.init(TopBar::ui);
    TopBar::center.system.init();
    slide=98.f;
    if (!preview && (!Windows::start() || !startGuard())) {
        MessageBoxW(nullptr,L"Не удалось запустить управление окнами qDock",L"qDock",MB_OK);
        return 3;
    }
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
    if (!timer) timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
    if (!timer) return 4;
    MSG msg{};
    while (msg.message!=WM_QUIT) {
        double before=seconds();
        tick();
        LARGE_INTEGER due;
        due.QuadPart=-LONGLONG(fmax(1.,frameMs-(seconds()-before)*1000)*10000);
        if (!SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)) return 4;
        while (MsgWaitForMultipleObjects(1,&timer,FALSE,INFINITE,QS_ALLINPUT)==WAIT_OBJECT_0+1) {
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if (msg.message==WM_QUIT) break;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (msg.message==WM_QUIT) break;
        }
    }
    CloseHandle(timer);
    Windows::stop();
    TopBar::tray.close();
    TopBar::center.system.close();
    DestroyWindow(TopBar::window.hwnd);
    DestroyWindow(dock);
    RoUninitialize();
    return (int)msg.wParam;
}
