#pragma once
#include "Apps.h"
#include "../graphics/Surface.h"
#include "../core/Animation.h"
#include "IconAtlas.h"

GlassWindow dockWindow;
IconAtlas atlas;
float scale;
int width,height,left,top,screenBottom,step,first,slots;
int dragging=-1;
float slide, slideSpeed;
int frameMs=8;
bool busy, revealed, preview;
ULONGLONG nextScan,edgeSince,leaveAt;
int px(float value) { return int(value*scale+.5f); }

void layout() {
    scale = GetDpiForSystem()/96.f;
    int screen = GetSystemMetrics(SM_CXSCREEN);
    screenBottom = GetSystemMetrics(SM_CYSCREEN);
    step = px(60);
    int limit = (screen-px(44))/step;
    slots = total>limit ? limit : total;
    if (slots>capacity) slots=capacity;
    if (slots<1) slots=1;
    if (first>total-slots) first=total-slots;
    if (first<0) first=0;
    width = slots*step+px(44);
    height = px(96);
    left = (screen-width)/2;
    top = screenBottom-height-px(preview?60:2);
    territory = {left+px(10),top+px(10),left+width-px(10),top+height-px(10)};
}

int hit(POINT p) {
    int x = p.x-left-px(22);
    p.y-=px(slide);
    if (!PtInRect(&territory,p) || x<0 || x>=slots*step) return -1;
    int index = first+x/step;
    return index<total ? index : -1;
}

bool paint(POINT cursor,bool capture=true) {
    Layout& params=atlas.params;
    params.width=float(width);
    params.height=float(height);
    params.scale=scale;
    params.slide=slide;
    params.cursorX=float(cursor.x-left);
    params.cursorY=float(cursor.y-top);
    params.pitch=float(step);
    params.count=total ? slots : 0;
    HDC screen=GetDC(nullptr);
    bool ok=atlas.update(glass,screen,first);
    ReleaseDC(nullptr,screen);
    capture |= dockWindow.surface.w!=width || dockWindow.surface.h!=height;
    if (capture && !dockWindow.capture({left,top},width,height)) return false;
    return ok && dockWindow.render(glass,params,capture,atlas.iconView);
}

void tickDock(POINT cursor,float dt,ULONGLONG now,bool foregroundChanged) {
    if (Windows::fullscreen) {
        if (IsWindowVisible(dock)) ShowWindow(dock,SW_HIDE);
        slide=98;
        slideSpeed=0;
        revealed=false;
        edgeSince=0;
        frameMs=24;
        return;
    }
    bool edge=cursor.y==screenBottom-1 && cursor.x>=territory.left && cursor.x<territory.right;
    if (!edge) edgeSince=0;
    else if (!edgeSince) edgeSince=now;
    if (!blocked) revealed=false;
    else if (edge && now-edgeSince>=110) revealed=true;
    RECT zone=territory;
    zone.bottom=screenBottom;
    if (PtInRect(&zone,cursor)) leaveAt=now+350;
    else if (now>leaveAt) revealed=false;

    bool hide=blocked && !revealed && dragging<0;
    bool sliding=approach(slide,slideSpeed,hide?98.f:0.f,30,dt);
    bool moving=sliding;
    int hover=hide ? -1 : hit(cursor);
    for (int i=0;i<total;i++) {
        App& app=apps[i];
        moving |= approach(app.zoom,app.velocity,i==hover?1.f:0.f,38,dt);
    }
    bool visible=IsWindowVisible(dock);
    if (hide && slide>=97.9f) {
        if (visible) ShowWindow(dock,SW_HIDE);
        frameMs=edge ? 10 : 24;
        return;
    }

    static ULONGLONG nextCapture;
    static POINT previous{};
    RECT nearby=territory;
    InflateRect(&nearby,px(120),px(120));
    bool lighting=(cursor.x!=previous.x || cursor.y!=previous.y) &&
                  (PtInRect(&nearby,cursor) || PtInRect(&nearby,previous));
    previous=cursor;
    // A sliding lens must sample the current desktop on every frame.
    bool capture=sliding || foregroundChanged || !visible || now>=nextCapture;
    frameMs=moving || lighting ? 8 : 16;
    if (!moving && !lighting && !capture) return;
    if (capture) nextCapture=now+(moving || blocked ? 33 : 100);
    if (!paint(cursor,capture) || !dockWindow.present({left,top})) PostQuitMessage(2);
}

void addFile() {
    WCHAR path[MAX_PATH]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner=dock;
    dialog.lpstrFilter=L"Applications\0*.exe;*.lnk\0";
    dialog.lpstrFile=path;
    dialog.nMaxFile=MAX_PATH;
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_NODEREFERENCELINKS;
    if (GetOpenFileNameW(&dialog)) pin(path);
}

void launch(int index) {
    ShellExecuteW(dock,L"open",apps[index].path,nullptr,nullptr,SW_SHOWNORMAL);
}

int popup(HMENU menu,POINT p) {
    SetForegroundWindow(dock);
    int result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,dock,nullptr);
    DestroyMenu(menu);
    return result;
}

void activate(int index,POINT p) {
    App& app=apps[index];
    if (!app.count) return launch(index);
    HWND window=app.windows[0];
    if (app.count>1) {
        HMENU menu=CreatePopupMenu();
        for (int i=0;i<app.count;i++) {
            WCHAR title[160]{};
            GetWindowTextW(app.windows[i],title,160);
            AppendMenuW(menu,MF_STRING,i+1,title);
        }
        int choice=popup(menu,p);
        if (!choice) return;
        window=app.windows[choice-1];
    } else if (GetForegroundWindow()==window) {
        ShowWindowAsync(window,SW_MINIMIZE);
        return;
    }
    if (IsIconic(window)) ShowWindowAsync(window,SW_RESTORE);
    SetForegroundWindow(window);
}

void contextMenu(int index,POINT p) {
    HMENU menu=CreatePopupMenu();
    if (index>=0) {
        AppendMenuW(menu,MF_STRING,1,L"Запустить");
        AppendMenuW(menu,MF_STRING,2,index<pinned?L"Открепить":L"Закрепить");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    }
    AppendMenuW(menu,MF_STRING,3,L"Добавить приложение…");
    AppendMenuW(menu,MF_STRING,4,L"Выйти из qDock");
    switch (popup(menu,p)) {
    case 1: launch(index); break;
    case 2:
        if (index<pinned) {
            App moved=apps[index];
            --pinned;
            memmove(apps+index,apps+index+1,(pinned-index)*sizeof(App));
            apps[pinned]=moved;
        } else pin(apps[index].path);
        savePins();
        break;
    case 3: addFile(); savePins(); break;
    case 4: PostQuitMessage(0); break;
    }
}

LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    POINT point;
    GetCursorPos(&point);
    int index=hit(point);
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_CLOSE: PostQuitMessage(0); return 0;
    case WM_MOUSEWHEEL:
        first += GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1;
        layout();
        return 0;
    case WM_DROPFILES: {
        HDROP drop=(HDROP)wp;
        UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);
        for (UINT i=0;i<count;i++) {
            WCHAR path[MAX_PATH];
            if (DragQueryFileW(drop,i,nullptr,0)<MAX_PATH) {
                DragQueryFileW(drop,i,path,MAX_PATH);
                pin(path);
            }
        }
        DragFinish(drop);
        savePins();
        nextScan=0;
        return 0;
    }
    case WM_LBUTTONDOWN:
        dragging=index;
        SetCapture(hwnd);
        return 0;
    case WM_LBUTTONUP: {
        int from=dragging;
        dragging=-1;
        ReleaseCapture();
        busy=true;
        if (!total) { addFile(); savePins(); }
        else if (from>=0 && from==index) activate(index,point);
        else if (from>=0 && from<pinned && index>=0 && index<pinned) {
            App moved=apps[from];
            int delta=index>from?1:-1;
            for (int i=from;i!=index;i+=delta) apps[i]=apps[i+delta];
            apps[index]=moved;
            savePins();
        }
        busy=false;
        nextScan=0;
        return 0;
    }
    case WM_CAPTURECHANGED: dragging=-1; return 0;
    case WM_MBUTTONUP: if (index>=0) launch(index); return 0;
    case WM_RBUTTONUP:
        busy=true;
        contextMenu(index,point);
        busy=false;
        nextScan=0;
        return 0;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
