#pragma once
#include "Workspace.h"
#include <dwmapi.h>

namespace Windows {
    bool attached, fullscreen;
    HWND moving;
    HWINEVENTHOOK moveHook,locationHook,showHook,uncloakHook;
    bool rescan;

    RECT frame(HWND window) {
        RECT bounds{};
        if (FAILED(DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))))
            GetWindowRect(window,&bounds);
        return bounds;
    }

    bool coversScreen(const RECT& bounds) {
        return bounds.left<=0 && bounds.top<=0 && bounds.right>=GetSystemMetrics(SM_CXSCREEN)
            && bounds.bottom>=GetSystemMetrics(SM_CYSCREEN);
    }

    void observe(HWND window,const RECT& bounds) {
        if (bounds.right<=0 || bounds.left>=GetSystemMetrics(SM_CXSCREEN) || bounds.bottom<=0) return;
        if (coversScreen(bounds) && window==GetForegroundWindow()) {
            fullscreen=true;
            return;
        }
        if (bounds.top<=barPixels() &&
            (GetWindowLongW(window,GWL_STYLE)&(WS_CAPTION|WS_THICKFRAME) ||
             IsZoomed(window) || GetWindowTextLengthW(window)))
            attached=true;
    }

    // Work area constrains maximization. During manual moves use the
    // visible DWM frame, since GetWindowRect includes invisible resize borders.
    void constrain(HWND window) {
        if (!IsWindowVisible(window) || IsZoomed(window) || IsIconic(window)) return;
        if (GetWindowLongW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) return;
        RECT bounds=frame(window);
        if (bounds.top>=barPixels() || coversScreen(bounds)) return;
        if (MonitorFromRect(&bounds,MONITOR_DEFAULTTONULL)!=
            MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY)) return;
        RECT outer{};
        if (!GetWindowRect(window,&outer)) return;
        SetWindowPos(window,nullptr,outer.left,outer.top+barPixels()-bounds.top,0,0,
            SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_ASYNCWINDOWPOS|SWP_NOOWNERZORDER);
    }

    // Explorer can cache EnableSnapBar until the next sign-in. Match only
    // the monitor-wide drag host, never a keyboard or maximize flyout.
    bool dismissSnapBar(HWND candidate) {
        if (!IsWindowVisible(candidate)) return false;
        WCHAR cls[64]{};
        GetClassNameW(candidate,cls,64);
        if (wcscmp(cls,L"XamlExplorerHostIslandWindow") || GetWindowTextLengthW(candidate)) return false;
        DWORD owner{},shell{};
        GetWindowThreadProcessId(candidate,&owner);
        GetWindowThreadProcessId(GetShellWindow(),&shell);
        if (!shell || owner!=shell) return false;
        RECT r{};
        if (!GetWindowRect(candidate,&r) || r.left!=0 || r.right!=GetSystemMetrics(SM_CXSCREEN)
            || r.top<0 || r.top>barPixels() || r.bottom<=r.top ||
            r.bottom-r.top>GetSystemMetrics(SM_CYSCREEN)/3) return false;
        ShowWindowAsync(candidate,SW_HIDE);
        return true;
    }

    void CALLBACK event(HWINEVENTHOOK,DWORD type,HWND window,LONG object,LONG child,DWORD,DWORD) {
        if (!window || object!=OBJID_WINDOW || child!=CHILDID_SELF) return;
        if (type==EVENT_SYSTEM_MOVESIZESTART) moving=window;
        if (moving && window!=moving && dismissSnapBar(window)) return;
        if (type==EVENT_OBJECT_SHOW || type==EVENT_OBJECT_UNCLOAKED) return;
        if (type==EVENT_OBJECT_LOCATIONCHANGE && window!=moving) {
            if (window!=GetForegroundWindow()) return;
            if (!(GetAsyncKeyState(VK_LBUTTON)&0x8000)) return;
            if (!(GetWindowLongW(window,GWL_STYLE)&(WS_CAPTION|WS_THICKFRAME))) return;
        }
        rescan=true;
        constrain(window);
        if (type==EVENT_SYSTEM_MOVESIZEEND) moving=nullptr;
    }

    bool start() {
        DWORD flags=WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS;
        showHook=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,nullptr,event,0,0,flags);
        uncloakHook=SetWinEventHook(EVENT_OBJECT_UNCLOAKED,EVENT_OBJECT_UNCLOAKED,nullptr,event,0,0,flags);
        moveHook=SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,
                                 nullptr,event,0,0,flags);
        locationHook=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,
                                     nullptr,event,0,0,flags);
        return moveHook && locationHook;
    }

    void stop() {
        if (moveHook) UnhookWinEvent(moveHook);
        if (locationHook) UnhookWinEvent(locationHook);
        if (showHook) UnhookWinEvent(showHook);
        if (uncloakHook) UnhookWinEvent(uncloakHook);
    }
}
