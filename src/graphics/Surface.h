#pragma once
#include "Glass.h"

struct Surface {
    HDC dc{};
    HBITMAP image{};
    HGDIOBJ original{};
    void* pixels{};
    int w{},h{};

    bool prepare(HDC screen,int width,int height) {
        if (image && w==width && h==height) return true;
        if (!dc) dc=CreateCompatibleDC(screen);
        if (image) {
            SelectObject(dc,original);
            DeleteObject(image);
        }
        w=width;
        h=height;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        if (!image) return false;
        original=SelectObject(dc,image);
        return original!=nullptr;
    }

    ~Surface() {
        if (image) {
            SelectObject(dc,original);
            DeleteObject(image);
        }
        if (dc) DeleteDC(dc);
    }
};

struct GlassWindow {
    Surface surface;
    RenderTarget target;
    HWND hwnd{};

    bool capture(POINT position,int width,int height) {
        HDC screen=GetDC(nullptr);
        bool ok=surface.prepare(screen,width,height);
        if (ok) {
            ok=BitBlt(surface.dc,0,0,width,height,screen,position.x,position.y,SRCCOPY|CAPTUREBLT);
            GdiFlush();
        }
        ReleaseDC(nullptr,screen);
        return ok;
    }

    bool render(Glass& renderer,Layout& params,bool fresh,ID3D11ShaderResourceView* icons=nullptr) {
        return renderer.render(target,params,icons,surface.pixels,surface.w,surface.h,fresh);
    }

    bool present(POINT position) {
        POINT origin{};
        SIZE size{surface.w,surface.h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(hwnd,nullptr,&position,&size,surface.dc,&origin,0,&blend,ULW_ALPHA))
            return false;
        if (!IsWindowVisible(hwnd))
            SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOSIZE);
        return true;
    }
};
