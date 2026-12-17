#pragma once
#include <d2d1.h>
#include <dwrite.h>
#include "Surface.h"

struct Overlay {
    ID2D1Factory* factory{};
    IDWriteFactory* text{};
    IDWriteTextFormat *body{}, *title{}, *symbols{};
    ID2D1DCRenderTarget* canvas{};
    ID2D1SolidColorBrush* brush{};
    Surface mask;
    float opacity=1;
    float scale=1;
    DWORD* backdrop{};

    bool font(const WCHAR* family,float size,IDWriteTextFormat** format) {
        if (FAILED(text->CreateTextFormat(family,nullptr,DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"ru-RU",format))) return false;
        (*format)->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        (*format)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        return true;
    }

    bool init() {
        D2D1_RENDER_TARGET_PROPERTIES properties{};
        properties.type=D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        properties.pixelFormat={DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED};
        D2D1_COLOR_F white{1,1,1,1};
        return SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                    __uuidof(ID2D1Factory),nullptr,(void**)&factory)) &&
               SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                    __uuidof(IDWriteFactory),(IUnknown**)&text)) &&
               SUCCEEDED(factory->CreateDCRenderTarget(&properties,&canvas)) &&
               SUCCEEDED(canvas->CreateSolidColorBrush(&white,nullptr,&brush)) &&
               font(L"Segoe UI",13,&body) && font(L"Segoe UI",14,&title) &&
               font(L"Segoe Fluent Icons",17,&symbols);
    }

    bool begin(Surface& surface,float dpiScale) {
        scale=dpiScale;
        backdrop=(DWORD*)surface.pixels;
        if (!mask.prepare(surface.dc,surface.w,surface.h)) return false;
        RECT rect{0,0,surface.w,surface.h};
        if (FAILED(canvas->BindDC(mask.dc,&rect))) return false;
        canvas->SetDpi(scale*96,scale*96);
        canvas->BeginDraw();
        canvas->Clear();
        canvas->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        opacity=1;
        return true;
    }

    float contrast(float x,float y,float halfWidth) {
        double sum=0;
        int n=0;
        for (int j=-5;j<=5;j+=2) {
            for (float i=-halfWidth;i<=halfWidth;i+=2) {
                int col=int((x+i)*scale),row=int((y+j)*scale);
                if (col<0 || col>=mask.w || row<0 || row>=mask.h) continue;
                DWORD c=backdrop[row*mask.w+col];
                sum+=.2126*((c>>16)&255)+.7152*((c>>8)&255)+.0722*(c&255);
                n++;
            }
        }
        return sum>145*n ? .055f : 1.f;
    }

    void ink(float tone,float alpha=1) {
        brush->SetColor(D2D1_COLOR_F{tone,tone,tone,alpha*opacity});
    }

    void circle(float x,float y,float radius) {
        canvas->FillEllipse(D2D1_ELLIPSE{{x,y},radius,radius},brush);
    }

    void box(float x,float y,float w,float h,float radius) {
        canvas->FillRoundedRectangle(D2D1_ROUNDED_RECT{{x,y,x+w,y+h},radius,radius},brush);
    }

    void label(const WCHAR* value,IDWriteTextFormat* format,float x,float y,float width,
               DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_CENTER) {
        format->SetTextAlignment(align);
        canvas->DrawText(value,(UINT)wcslen(value),format,D2D1_RECT_F{x,y-14,x+width,y+14},brush);
    }

    bool composite() {
        if (FAILED(canvas->EndDraw())) return false;
        GdiFlush();
        DWORD* src=(DWORD*)mask.pixels;
        for (int i=0;i<mask.w*mask.h;i++) {
            DWORD alpha=src[i]>>24;
            if (!alpha) continue;
            DWORD inverse=255-alpha;
            DWORD dst=backdrop[i], result=src[i];
            for (int shift=0;shift<=24;shift+=8)
                result+=((((dst>>shift)&255)*inverse+127)/255)<<shift;
            backdrop[i]=result;
        }
        return true;
    }

    ~Overlay() {
        release(brush); release(canvas); release(body); release(title);
        release(symbols); release(text); release(factory);
    }
};
