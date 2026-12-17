#pragma once
#include "../platform/TrayAutomation.h"
#include "../graphics/Overlay.h"
#include "../platform/TrayImages.h"
#include "../graphics/TrayLens.h"

// Explorer owns the actual popup, tooltip and notification callbacks.
// Cache the chevron while the taskbar is still exposed to UI Automation.
struct Tray {
    static constexpr int limit=8;
    struct Entry {
        WCHAR label[128]{};
        DWORD key{};
        RECT bounds{};
        IUIAutomationElement* button{};
        ID2D1Bitmap* bitmap{};

        void clear() {
            release(button);
            release(bitmap);
        }
    };
    TrayLens lens;
    int pressed=-1,hovered=-1;
    ULONGLONG hoverAt{};
    bool tooltip{};
    Automation automation;
    Entry entries[128]{};
    int count{},pinCount{};
    DWORD pins[limit]{};
    WCHAR path[MAX_PATH]{};
    HWND taskbar{};
    int taskbarCount{},page{};
    bool open{},loading{},native{};
    float progress{},velocity{};
    ULONGLONG scanAt{};
    bool restorePins{};
    HWND clipped{},guard{};
    ULONGLONG closeAt{},retryUntil{};
    float anchor{},scale{1};

    void init(Overlay& ui) {
        taskbar=FindWindowW(L"Shell_TrayWnd",nullptr);
        automation.init();
        read(ui,taskbar);
        taskbarCount=count;
        WCHAR folder[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,folder))) return;
        swprintf_s(path,L"%ls\\qDock-tray.txt",folder);
        FILE* file=_wfopen(path,L"r");
        if (!file) return;
        DWORD key{};
        while (pinCount<limit && fscanf(file,"%lx",&key)==1) pins[pinCount++]=key;
        fclose(file);
        restorePins=pinCount>0;
        retryUntil=GetTickCount64()+2000;
    }

    void clear() {
        for (int i=0;i<count;i++) entries[i].clear();
        count=taskbarCount=page=0;
        pressed=hovered=-1;
        automation.clear();
    }

    int pinned(DWORD key) const {
        for (int i=0;i<pinCount;i++) if (pins[i]==key) return i;
        return -1;
    }

    void togglePin(DWORD key) {
        int index=pinned(key);
        if (index>=0) {
            --pinCount;
            memmove(pins+index,pins+index+1,(pinCount-index)*sizeof(DWORD));
        } else if (pinCount<limit) pins[pinCount++]=key;
        WCHAR temp[MAX_PATH+8];
        swprintf_s(temp,L"%ls.tmp",path);
        FILE* file=_wfopen(temp,L"w");
        if (!file) return;
        for (int i=0;i<pinCount;i++) fprintf(file,"%08lx\n",pins[i]);
        bool ok=!ferror(file);
        if (fclose(file)==0 && ok) MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING);
    }

    void menu(HWND hwnd) {
        HMENU options=CreatePopupMenu();
        for (int i=0;i<count;i++) {
            bool checked=pinned(entries[i].key)>=0;
            UINT flags=checked ? MF_CHECKED : (pinCount>=limit ? MF_GRAYED : MF_STRING);
            AppendMenuW(options,flags,i+1,entries[i].label);
        }
        for (int j=0;j<pinCount;j++) {
            bool found=false;
            for (int i=0;i<count;i++) found|=entries[i].key==pins[j];
            if (!found) AppendMenuW(options,MF_CHECKED,200+j,L"Открепить недоступный значок");
        }
        if (GetMenuItemCount(options)) AppendMenuW(options,MF_SEPARATOR,0,nullptr);
        AppendMenuW(options,MF_STRING,300,L"Обновить значки");
        SetForegroundWindow(hwnd);
        int id=TrackPopupMenu(options,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_RIGHTALIGN,
                             int((anchor+16)*scale),int(40*scale),0,hwnd,nullptr);
        DestroyMenu(options);
        if (id==300) sync(hwnd);
        if (id>0 && id<=count) togglePin(entries[id-1].key);
        if (id>=200 && id<200+pinCount) togglePin(pins[id-200]);
    }

    HWND popup() const { return FindWindowW(L"TopLevelWindowForOverflowXamlIsland",nullptr); }

    bool clip(bool start) {
        DWORD_PTR ok{};
        return guard && SendMessageTimeoutW(guard,trayClipMessage,start,(LPARAM)clipped,
            SMTO_ABORTIFHUNG|SMTO_BLOCK,500,&ok) && ok;
    }

    void finish() {
        if (clipped) clip(false);
        clipped=nullptr;
        loading=false;
        closeAt=0;
    }

    void sync(HWND hwnd,bool original=false) {
        if (loading || clipped) return;
        HWND host=popup();
        if (original) {
            if (automation.invoke(automation.chevron)) native=!native;
            else ShellExecuteW(hwnd,L"open",L"ms-settings:taskbar",nullptr,nullptr,SW_SHOW);
            return;
        }
        // Never open an unclipped flyout as an automatic fallback.
        if (!automation.chevron || !host || IsWindowVisible(host)) return;
        guard=FindWindowW(L"qDockReservation",nullptr);
        clipped=host;
        if (!clip(true) || !automation.invoke(automation.chevron)) {
            finish();
            return;
        }
        native=false;
        loading=true;
        scanAt=GetTickCount64()+240;
    }

    void toggle(HWND hwnd,bool edit) {
        if (edit) { menu(hwnd); return; }
        if (GetKeyState(VK_CONTROL)<0) { open=false; sync(hwnd,true); return; }
        open=!open;
        if (open && count==taskbarCount) sync(hwnd);
    }

    void read(Overlay& ui,HWND owner) {
        auto nodes=automation.find(owner,UIA_AutomationIdPropertyId,L"NotifyItemIcon");
        if (!nodes) return;
        int first=count;
        int n{};
        nodes->get_Length(&n);
        for (int i=0;i<n && count<128;i++) {
            IUIAutomationElement* button{};
            if (FAILED(nodes->GetElement(i,&button)) || !button) continue;
            BSTR name{};
            button->get_CurrentName(&name);
            Entry& entry=entries[count];
            entry.bounds={};
            button->get_CurrentBoundingRectangle(&entry.bounds);
            if (name && *name) wcsncpy_s(entry.label,name,_TRUNCATE);
            else swprintf_s(entry.label,L"Значок %d",i+1);
            SysFreeString(name);
            entry.label[wcscspn(entry.label,L"\r\n")]=0;
            DWORD key=2166136261u;
            for (WCHAR* c=entry.label;*c;c++) {
                if (*c==0x2014 || (*c==' ' && (c[1]=='-' || c[1]=='v'))) break;
                key=(key^*c)*16777619u;
            }
            for (int j=0;j<count;j++) if (entries[j].key==key) key++;
            entry.key=key;
            entry.button=button;
            count++;
        }
        nodes->Release();
        TrayImages images;
        images.fill(ui.canvas,entries+first,count-first);
    }

    void tick(HWND hwnd,Overlay& ui,float x,float dpi) {
        anchor=x;
        scale=dpi;
        if (taskbar!=FindWindowW(L"Shell_TrayWnd",nullptr)) {
            finish();
            clear();
            taskbar=FindWindowW(L"Shell_TrayWnd",nullptr);
            if (taskbar) {
                automation.init();
                read(ui,taskbar);
                taskbarCount=count;
                restorePins=open || pinCount;
            }
        }
        if (closeAt && (!IsWindowVisible(clipped) || GetTickCount64()>=closeAt)) finish();
        if (restorePins && (GetTickCount64()>=retryUntil || FindWindowW(L"qDockReservation",nullptr))) {
            restorePins=false;
            sync(hwnd);
        }
        if (!loading || GetTickCount64()<scanAt) return;
        if (pressed>=0 && GetCapture()==hwnd) ReleaseCapture();
        pressed=hovered=-1;
        loading=false;
        HWND host=popup();
        if (host && host==clipped && IsWindowVisible(host)) {
            for (int i=taskbarCount;i<count;i++) entries[i].clear();
            count=taskbarCount;
            read(ui,host);
            page=0;
            if (IsWindowVisible(host)) automation.invoke(automation.chevron);
            closeAt=GetTickCount64()+400;
        } else finish();
    }

    void close() {
        if (native && IsWindowVisible(popup())) automation.invoke(automation.chevron);
        finish();
        clear();
    }

    Entry* lookup(int index) {
        if (index<0 || index>=pinCount) return nullptr;
        for (int i=0;i<count;i++) if (entries[i].key==pins[index]) return &entries[i];
        return nullptr;
    }

    void deliver(HWND hwnd,Entry* item,bool right) {
        if (!item) { sync(hwnd); return; }
        if (GetKeyState(VK_SHIFT)<0) { togglePin(item->key); return; }
        open=false;
        if (!right && automation.invoke(item->button)) return;
        if (right) {
            IUIAutomationElement3* newer{};
            if (SUCCEEDED(item->button->QueryInterface(__uuidof(IUIAutomationElement3),(void**)&newer))) {
                HRESULT result=newer->ShowContextMenu();
                newer->Release();
                if (SUCCEEDED(result)) return;
            }
        }
        sync(hwnd);
    }

    void icon(Overlay& ui,Entry* item,float x,float y,float radius) {
        if (item && item->bitmap) {
            ui.canvas->DrawBitmap(item->bitmap,D2D1_RECT_F{x-radius,y-radius,x+radius,y+radius},ui.opacity);
        } else {
            ui.ink(ui.contrast(x,y,8));
            WCHAR glyph[]{item ? item->label[0] : WCHAR(0x2022),0};
            ui.label(glyph,ui.body,x-11,y,22);
        }
    }

    static constexpr int pageSize=24;
    int rows() const {
        int n=count-page*pageSize;
        if (n>pageSize) n=pageSize;
        return n>0 ? (n+5)/6 : 1;
    }
    float height() const { return float(24+rows()*40); }
    float left(float width) const { return fminf(anchor-132,width-274); }

    int cell(float x,float y) const {
        if (x<12 || x>=252 || y<12 || y>=height()-12) return -1;
        int index=page*pageSize+int(x-12)/40+int(y-12)/40*6;
        return index<count ? index : -1;
    }

    void wheel(int direction) {
        if (count<=pageSize || pressed>=0 || !direction) return;
        int pages=(count+pageSize-1)/pageSize;
        page=(page+pages+(direction<0?1:-1))%pages;
        hovered=-1;
    }

    bool animate(float mx,float my,float dt,ULONGLONG now) {
        int index=open && progress>.94f ? cell(mx,my) : -1;
        if (hovered!=index) { hovered=index; hoverAt=now; }
        bool show=index>=0 && pressed<0 && now-hoverAt>=620;
        bool change=show!=tooltip;
        tooltip=show;
        return lens.update(index<0 ? -1 : index%pageSize,mx,my,pressed>=0 && pressed==index,dt) || change;
    }

    float opacity() const { return TrayLens::clamp((progress-.92f)*12.5f); }

    void drawCard(Overlay& ui,float x,float y) {
        ui.opacity=opacity();
        if (!ui.opacity) return;
        for (int i=0;i<pageSize && i+page*pageSize<count;i++) {
            int idx=page*pageSize+i;
            float cx=x+32+i%6*40,cy=y+32+i/6*40;
            icon(ui,&entries[idx],cx,cy,9);
            if (pinned(entries[idx].key)>=0) {
                ui.ink(ui.contrast(cx,cy,10));
                ui.circle(cx,cy+14,1.5f);
            }
        }
        if (!count) {
            ui.ink(ui.contrast(x+132,y+32,100));
            ui.label(loading?L"Загрузка…":L"Нет значков",ui.body,x+12,y+32,240);
        }
        if (tooltip && hovered>=0 && hovered<count) {
            WCHAR caption[36]{};
            wcsncpy_s(caption,entries[hovered].label,_TRUNCATE);
            if (wcslen(caption)>31) wcscpy_s(caption+30,6,L"…");
            float bottom=y+height()+21;
            float w=fminf(264,24+8.5f*wcslen(caption));
            ui.ink(.075f,.87f);
            ui.box(x+132-w/2,bottom-13,w,26,13);
            ui.ink(1);
            ui.label(caption,ui.body,x+132-w/2,bottom,w);
        }
        ui.opacity=1;
    }

    void draw(Overlay& ui,float y) {
        ui.ink(ui.contrast(anchor,y,7));
        ui.label(open?L"\uE70E":L"\uE70D",ui.symbols,anchor-12,y,24);
        for (int i=0;i<pinCount;i++) icon(ui,lookup(i),anchor-26*(i+1),y,8);
    }
};
