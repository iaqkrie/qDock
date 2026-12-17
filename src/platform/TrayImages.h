#pragma once
#include <wincodec.h>
#include <tlhelp32.h>

// Explorer's PNG snapshots retain transparency. UIA is authoritative for
// presence and actions. Never infer a click target from the image cache.
struct TrayImages {
    HKEY root{};
    IWICImagingFactory* factory{};

    TrayImages() {
        if (RegOpenKeyExW(HKEY_CURRENT_USER,L"Control Panel\\NotifyIconSettings",
                          0,KEY_READ,&root)==ERROR_SUCCESS)
            CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                             IID_IWICImagingFactory,(void**)&factory);
    }

    ~TrayImages() {
        if (root) RegCloseKey(root);
        release(factory);
    }

    ID2D1Bitmap* decode(ID2D1RenderTarget* canvas,HKEY key) {
        DWORD bytes{};
        if (RegGetValueW(key,nullptr,L"IconSnapshot",RRF_RT_REG_BINARY,nullptr,nullptr,&bytes)
            || bytes<24 || bytes>1024*1024) return nullptr;
        BYTE* png=(BYTE*)HeapAlloc(GetProcessHeap(),0,bytes);
        if (!png) return nullptr;
        IWICStream* stream{};
        IWICBitmapDecoder* decoder{};
        IWICBitmapFrameDecode* frame{};
        IWICFormatConverter* converter{};
        ID2D1Bitmap* result{};
        UINT w{},h{};
        if (!RegGetValueW(key,nullptr,L"IconSnapshot",RRF_RT_REG_BINARY,nullptr,png,&bytes)
            && bytes>=24 && !memcmp(png,"\x89PNG\r\n\x1a\n",8)
            && SUCCEEDED(factory->CreateStream(&stream))
            && SUCCEEDED(stream->InitializeFromMemory(png,bytes))
            && SUCCEEDED(factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnDemand,&decoder))
            && SUCCEEDED(decoder->GetFrame(0,&frame)) && SUCCEEDED(frame->GetSize(&w,&h))
            && w && h && w<=512 && h<=512
            && SUCCEEDED(factory->CreateFormatConverter(&converter))
            && SUCCEEDED(converter->Initialize(frame,GUID_WICPixelFormat32bppPBGRA,
                         WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))
            canvas->CreateBitmapFromWicBitmap(converter,nullptr,&result);
        release(converter);
        release(frame);
        release(decoder);
        release(stream);
        HeapFree(GetProcessHeap(),0,png);
        return result;
    }

    static int match(const WCHAR* label,const WCHAR* text) {
        if (!*text) return 0;
        if (!_wcsicmp(label,text)) return 100;
        size_t n=wcslen(text);
        if (n>=3 && !_wcsnicmp(label,text,n) && !IsCharAlphaNumericW(label[n])) return 65;
        n=wcslen(label);
        return n>=3 && !_wcsnicmp(label,text,n) && !IsCharAlphaNumericW(text[n]) ? 60 : 0;
    }

    struct Owner {
        DWORD pid;
        HWND hwnd;
    };
    Owner owners[2048]{};
    int ownerCount{};

    void remember(HWND hwnd) {
        DWORD pid{};
        GetWindowThreadProcessId(hwnd,&pid);
        if (pid && ownerCount<2048) owners[ownerCount++]={pid,hwnd};
    }

    static BOOL CALLBACK collect(HWND hwnd,LPARAM data) {
        auto self=(TrayImages*)data;
        self->remember(hwnd);
        return self->ownerCount<2048;
    }

    bool locate(HKEY key,const WCHAR* exe,HANDLE processes,RECT& rect) {
        NOTIFYICONIDENTIFIER id{sizeof(id)};
        DWORD bytes=sizeof(GUID);
        if (!RegGetValueW(key,nullptr,L"IconGuid",RRF_RT_REG_BINARY,nullptr,&id.guidItem,&bytes)
            && bytes==sizeof(GUID) && id.guidItem!=GUID_NULL)
            return Shell_NotifyIconGetRect(&id,&rect)==S_OK && !IsRectEmpty(&rect);
        id.guidItem=GUID_NULL;
        WCHAR guid[64]{};
        bytes=sizeof(guid);
        if (!RegGetValueW(key,nullptr,L"IconGuid",RRF_RT_REG_SZ,nullptr,guid,&bytes)
            && SUCCEEDED(CLSIDFromString(guid,&id.guidItem)) && id.guidItem!=GUID_NULL)
            return Shell_NotifyIconGetRect(&id,&rect)==S_OK && !IsRectEmpty(&rect);
        id.guidItem=GUID_NULL;
        bytes=sizeof(id.uID);
        if (!*exe || processes==INVALID_HANDLE_VALUE ||
            RegGetValueW(key,nullptr,L"UID",RRF_RT_REG_DWORD,nullptr,&id.uID,&bytes)) return false;
        PROCESSENTRY32W p{sizeof(p)};
        if (!Process32FirstW(processes,&p)) return false;
        do {
            if (_wcsicmp(exe,p.szExeFile)) continue;
            for (int i=0;i<ownerCount;i++) {
                if (owners[i].pid!=p.th32ProcessID) continue;
                id.hWnd=owners[i].hwnd;
                if (Shell_NotifyIconGetRect(&id,&rect)==S_OK && !IsRectEmpty(&rect)) return true;
            }
        } while (Process32NextW(processes,&p));
        return false;
    }

    template<class Item>
    void fill(ID2D1RenderTarget* canvas,Item* items,int count) {
        if (!factory || !count) return;
        HANDLE processes=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
        EnumWindows(collect,(LPARAM)this);
        HWND message=nullptr;
        while (ownerCount<2048 && (message=FindWindowExW(HWND_MESSAGE,message,nullptr,nullptr)))
            remember(message);
        int best[128]{};
        FILETIME dates[128]{};
        WCHAR name[64];
        for (DWORD i=0;i<4096;i++) {
            DWORD length=64;
            FILETIME date{};
            auto status=RegEnumKeyExW(root,i,name,&length,nullptr,nullptr,nullptr,&date);
            if (status==ERROR_NO_MORE_ITEMS) break;
            HKEY k{};
            if (status || RegOpenKeyExW(root,name,0,KEY_READ,&k)) continue;
            WCHAR tip[256]{},path[1024]{};
            DWORD bytes=sizeof(tip);
            RegGetValueW(k,nullptr,L"InitialTooltip",RRF_RT_REG_SZ|RRF_ZEROONFAILURE,nullptr,tip,&bytes);
            tip[wcscspn(tip,L"\r\n")]=0;
            bytes=sizeof(path);
            RegGetValueW(k,nullptr,L"ExecutablePath",RRF_RT_REG_SZ|RRF_ZEROONFAILURE,nullptr,path,&bytes);
            WCHAR* slash=wcsrchr(path,L'\\');
            WCHAR* file=slash ? slash+1 : path;
            RECT actual{};
            bool located=locate(k,file,processes,actual);
            POINT center{(actual.left+actual.right)/2,(actual.top+actual.bottom)/2};
            if (WCHAR* ext=wcsrchr(file,L'.')) *ext=0;
            for (int j=0;j<count;j++) {
                int score=match(items[j].label,tip);
                int byFile=match(items[j].label,file)-10;
                if (score<byFile) score=byFile;
                if (located) score=PtInRect(&items[j].bounds,center) ? 200 : 0;
                if (!score || score<best[j] ||
                    (score==best[j] && CompareFileTime(&dates[j],&date)>=0)) continue;
                if (auto* image=decode(canvas,k)) {
                    release(items[j].bitmap);
                    items[j].bitmap=image;
                    best[j]=score;
                    dates[j]=date;
                }
            }
            RegCloseKey(k);
        }
        if (processes!=INVALID_HANDLE_VALUE) CloseHandle(processes);
    }
};
