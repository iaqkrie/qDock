#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include "src/platform/Workspace.h"

// A separate window owns the AppBar reservation. Its geometry stays fixed
// when the visible glass morphs, opens Quick Controls or hides for fullscreen.
constexpr UINT appbarMessage=WM_APP+1;
UINT taskbarCreated;
bool needsPosition=true, registered;

// The guard owns the clipping region for the entire UIA scan. It can
// restore Explorer even if the qDock process is terminated mid-scan.
struct OverflowClip {
    HWND host{};
    HRGN saved{};
    ULONGLONG deadline{};

    bool begin(HWND window) {
        DWORD pid{},shell{};
        if (host || !window || window!=FindWindowW(L"TopLevelWindowForOverflowXamlIsland",nullptr)
            || IsWindowVisible(window)) return false;
        GetWindowThreadProcessId(window,&pid);
        GetWindowThreadProcessId(GetShellWindow(),&shell);
        if (!shell || pid!=shell) return false;
        HRGN region=CreateRectRgn(0,0,0,0);
        if (!region) return false;
        int kind=GetWindowRgn(window,region);
        if (kind==NULLREGION) { DeleteObject(region); return false; }
        HRGN empty=CreateRectRgn(0,0,0,0);
        if (!empty || !SetWindowRgn(window,empty,TRUE)) {
            if (empty) DeleteObject(empty);
            DeleteObject(region);
            return false;
        }
        if (kind==ERROR) DeleteObject(region);
        else saved=region;
        host=window;
        deadline=GetTickCount64()+4000;
        return true;
    }

    void finish() {
        if (!host) return;
        if (host==FindWindowW(L"TopLevelWindowForOverflowXamlIsland",nullptr)) {
            if (IsWindowVisible(host)) ShowWindow(host,SW_HIDE);
            if (SetWindowRgn(host,saved,TRUE)) saved=nullptr;
        }
        if (saved) DeleteObject(saved);
        host=nullptr;
        saved=nullptr;
    }
} clip;

LRESULT CALLBACK proxyProc(HWND wnd,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==trayClipMessage) {
        if (wp==1) return clip.begin((HWND)lp);
        if (clip.host==(HWND)lp) clip.finish();
        return 1;
    }
    if (msg==taskbarCreated && taskbarCreated) {
        registered=false;
        needsPosition=true;
    }
    if (msg==WM_DISPLAYCHANGE || msg==WM_DPICHANGED ||
        (msg==appbarMessage && wp==ABN_POSCHANGED)) needsPosition=true;
    return DefWindowProcW(wnd,msg,wp,lp);
}

struct WorkArea {
    APPBARDATA data{sizeof(data)};
    RECT saved{},monitor{};
    bool changed=false;

    bool create(HINSTANCE instance) {
        WNDCLASSW cls{};
        cls.lpfnWndProc=proxyProc;
        cls.hInstance=instance;
        cls.lpszClassName=L"qDockReservation";
        RegisterClassW(&cls);
        taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
        data.hWnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls.lpszClassName,L"",
            WS_POPUP,0,0,GetSystemMetrics(SM_CXSCREEN),barPixels(),nullptr,nullptr,instance,nullptr);
        data.uCallbackMessage=appbarMessage;
        return data.hWnd!=nullptr;
    }

    void position() {
        if (!registered) registered=SHAppBarMessage(ABM_NEW,&data)!=0;
        if (!registered) return;
        needsPosition=false;
        data.uEdge=ABE_TOP;
        data.rc={0,0,GetSystemMetrics(SM_CXSCREEN),barPixels()};
        SHAppBarMessage(ABM_QUERYPOS,&data);
        data.rc.bottom=data.rc.top+barPixels();
        SHAppBarMessage(ABM_SETPOS,&data);
        SetWindowPos(data.hWnd,nullptr,data.rc.left,data.rc.top,data.rc.right-data.rc.left,
                     barPixels(),SWP_NOZORDER|SWP_NOACTIVATE);
    }

    void freeBottom(HWND bar,bool rememberOnly=false) {
        MONITORINFO info{sizeof(info)};
        if (!GetMonitorInfoW(MonitorFromWindow(bar,MONITOR_DEFAULTTOPRIMARY),&info)) return;
        if (!(info.dwFlags&MONITORINFOF_PRIMARY)) return;
        if (!EqualRect(&monitor,&info.rcMonitor)) changed=false;
        if (info.rcWork.bottom==info.rcMonitor.bottom) return;
        APPBARDATA tray{sizeof(tray)};
        tray.hWnd=bar;
        if (!SHAppBarMessage(ABM_GETTASKBARPOS,&tray) || tray.uEdge!=ABE_BOTTOM ||
            abs(info.rcWork.bottom-tray.rc.top)>2 || abs(info.rcMonitor.bottom-tray.rc.bottom)>2)
            return;
        saved=info.rcWork;
        monitor=info.rcMonitor;
        changed=true;
        if (rememberOnly) return;
        RECT next=saved;
        next.bottom=monitor.bottom;
        SystemParametersInfoW(SPI_SETWORKAREA,0,&next,SPIF_SENDCHANGE);
    }

    void restore(HWND hidden) {
        if (registered) SHAppBarMessage(ABM_REMOVE,&data);
        DestroyWindow(data.hWnd);
        if (hidden && hidden==FindWindowW(L"Shell_TrayWnd",nullptr)) {
            ShowWindowAsync(hidden,SW_SHOWNA);
            // Let Explorer finish the visibility transition before restoring
            // the bottom boundary, otherwise it may discard the update.
            for (int i=0;i<20 && !IsWindowVisible(hidden);i++) Sleep(10);
        }
        RECT current{};
        if (changed && SystemParametersInfoW(SPI_GETWORKAREA,0,&current,0) &&
            current.bottom==monitor.bottom && GetSystemMetrics(SM_CYSCREEN)==monitor.bottom) {
            current.bottom=saved.bottom;
            SystemParametersInfoW(SPI_SETWORKAREA,0,&current,SPIF_SENDCHANGE);
        }
    }
};

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    DWORD pid=strtoul(args,nullptr,10);
    DWORD owner=0;
    GetWindowThreadProcessId(FindWindowW(L"qDock",nullptr),&owner);
    if (!pid || owner!=pid) return 1;
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if (!parent) return 1;
    HANDLE lock=OpenMutexW(SYNCHRONIZE,FALSE,L"Local\\qDockAlpha");
    HWND hidden=nullptr;
    WorkArea area;
    if (!area.create(instance)) return 2;
    ULONGLONG nextCheck=0;
    while (WaitForSingleObject(parent,0)==WAIT_TIMEOUT) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        if (GetTickCount64()>=nextCheck) {
            if (clip.host && GetTickCount64()>=clip.deadline) clip.finish();
            HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
            if (bar && IsWindowVisible(bar)) {
                if (bar!=hidden) area.freeBottom(bar,true);
                hidden=bar;
                ShowWindowAsync(bar,SW_HIDE);
            }
            if (needsPosition) area.position();
            if (bar && bar==hidden) area.freeBottom(bar);
            nextCheck=GetTickCount64()+250;
        }
        MsgWaitForMultipleObjects(1,&parent,FALSE,250,QS_ALLINPUT);
    }
    clip.finish();
    area.restore(hidden);
    CloseHandle(parent);
    if (lock) CloseHandle(lock);
    return 0;
}
