#pragma once
#include <shlobj.h>
#include "../platform/Windows.h"

constexpr int capacity = 128;
struct App {
    WCHAR path[MAX_PATH], exe[MAX_PATH];
    HBITMAP icon;
    unsigned iconId;
    HWND windows[64];
    int count;
    float zoom, velocity;
};
App apps[capacity];
int pinned, total;
WCHAR config[MAX_PATH];
HWND dock;
RECT territory;
bool blocked;

void assignApp(App& app, const WCHAR* path) {
    app = {};
    wcscpy_s(app.path,path);
    wcscpy_s(app.exe,path);
    const WCHAR* ext = wcsrchr(path,L'.');
    if (ext && !_wcsicmp(ext,L".lnk")) {
        IShellLinkW* link{};
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW,(void**)&link))) {
            IPersistFile* file{};
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile,(void**)&file))) {
                WCHAR target[MAX_PATH]{};
                if (SUCCEEDED(file->Load(path,STGM_READ)) &&
                    link->GetPath(target,MAX_PATH,nullptr,0)==S_OK && *target)
                    wcscpy_s(app.exe,target);
                file->Release();
            }
            link->Release();
        }
    }
    static unsigned serial;
    app.iconId = ++serial;
    IShellItemImageFactory* factory{};
    if (SUCCEEDED(SHCreateItemFromParsingName(path,nullptr,IID_IShellItemImageFactory,
                                               (void**)&factory))) {
        factory->GetImage({256,256},SIIGBF_ICONONLY,&app.icon);
        factory->Release();
    }
}

int findApp(const WCHAR* exe) {
    for (int i=0;i<total;i++)
        if (!_wcsicmp(apps[i].exe,exe)) return i;
    return -1;
}

void savePins() {
    WCHAR temporary[MAX_PATH];
    swprintf_s(temporary,L"%ls.tmp",config);
    FILE* file = _wfopen(temporary,L"wb");
    if (!file) return;
    for (int i=0;i<pinned;i++)
        fwprintf(file,L"%ls\n",apps[i].path);
    bool ok = !ferror(file);
    if (fclose(file) || !ok || !MoveFileExW(temporary,config,MOVEFILE_REPLACE_EXISTING))
        MessageBoxW(dock,L"Unable to save pins",L"qDock",MB_OK);
}

void pin(const WCHAR* path) {
    const WCHAR* ext = wcsrchr(path,L'.');
    if (!ext || (_wcsicmp(ext,L".exe") && _wcsicmp(ext,L".lnk"))) return;
    App candidate{};
    assignApp(candidate,path);
    int index = findApp(candidate.exe);
    if ((index >= 0 && index < pinned) || pinned == capacity) {
        DeleteObject(candidate.icon);
        return;
    }
    if (index >= pinned) {
        DeleteObject(apps[index].icon);
        apps[index] = apps[pinned];
    } else {
        if (total == capacity) DeleteObject(apps[--total].icon);
        if (total>pinned) apps[total] = apps[pinned];
        total++;
    }
    apps[pinned++] = candidate;
}

void loadPins() {
    WCHAR folder[MAX_PATH];
    SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,folder);
    swprintf_s(config,L"%ls\\qDock-pins.txt",folder);
    FILE* file = _wfopen(config,L"rb");
    WCHAR path[MAX_PATH+2];
    if (file) {
        while (fgetws(path,MAX_PATH+2,file)) {
            path[wcscspn(path,L"\r\n")] = 0;
            if (wcslen(path)<MAX_PATH) pin(path);
        }
        fclose(file);
    } else {
        GetWindowsDirectoryW(path,MAX_PATH);
        wcscat_s(path,L"\\explorer.exe");
        pin(path);
    }
}

BOOL CALLBACK inspect(HWND window, LPARAM) {
    if (window==dock || window==GetShellWindow() || !IsWindowVisible(window) ||
        (GetWindowLongW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)) return TRUE;
    WCHAR name[128];
    GetClassNameW(window,name,128);
    if (!wcscmp(name,L"WorkerW") || !wcscmp(name,L"Progman") ||
        !wcsncmp(name,L"Shell_",6) || !wcscmp(name,L"#32768")) return TRUE;
    DWORD cloaked{};
    DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
    if (cloaked) return TRUE;
    if (!IsIconic(window)) {
        RECT bounds=Windows::frame(window),intersection;
        Windows::observe(window,bounds);
        if (IntersectRect(&intersection,&territory,&bounds)) blocked=true;
    }
    if (!GetWindowTextLengthW(window) || GetWindow(window,GW_OWNER)) return TRUE;
    DWORD pid;
    GetWindowThreadProcessId(window,&pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return TRUE;
    WCHAR path[MAX_PATH];
    DWORD size = MAX_PATH;
    BOOL found = QueryFullProcessImageNameW(process,0,path,&size);
    CloseHandle(process);
    if (!found) return TRUE;
    int index = findApp(path);
    if (index < 0 && total<capacity) {
        index = total++;
        assignApp(apps[index],path);
    }
    if (index>=0) {
        App& app = apps[index];
        if (app.count<64) app.windows[app.count++] = window;
    }
    return TRUE;
}

void scan() {
    Windows::attached=Windows::fullscreen=Windows::rescan=false;
    blocked = false;
    for (int i=0;i<total;i++) apps[i].count=0;
    EnumWindows(inspect,0);
    for (int i=total-1;i>=pinned;i--) {
        if (apps[i].count) continue;
        DeleteObject(apps[i].icon);
        total--;
        memmove(apps+i,apps+i+1,(total-i)*sizeof(App));
    }
}
