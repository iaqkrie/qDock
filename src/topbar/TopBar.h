#pragma once
#include "ControlCenter.h"
#include "Tray.h"
#include "../core/Animation.h"

namespace TopBar {
    GlassWindow window;
    Overlay ui;
    ControlCenter center;
    Tray tray;
    Layout params{};
    float attachment{}, speed{}, hover{}, hoverSpeed{};
    bool dirty=true, pressedOutside;
    ULONGLONG captureAt{};
    float lightX{},lightY{},vx{},vy{};

    float width() { return params.width/params.scale; }
    float middle() { return 20; }
    float buttonX() { return width()-24-8*(1-attachment); }
    float cardX() { return width()-330; }
    float cardY() { return middle()+28; }

    bool button(float x,float y) {
        return fabsf(x-buttonX())<=20 && fabsf(y-middle())<=14+6*attachment;
    }
    bool card(float x,float y) {
        return center.open && x>=cardX() && x<cardX()+320 && y>=cardY() && y<cardY()+324;
    }

    float trayX() { return buttonX()-(center.system.battery()?176:136); }

    bool trayHit(float x,float y) {
        return tray.open && tray.progress>.92f && x>=tray.left(width()) && x<tray.left(width())+264 &&
            y>=cardY() && y<cardY()+tray.height();
    }

    int indicator(float x,float y) {
        if (fabsf(y-middle())>14+6*attachment) return 0;
        float d=buttonX()-x;
        if (d>=20 && d<49) return 1;
        if (d>=49 && d<79) return 2;
        if (d>=79 && d<119) return 3;
        if (center.system.battery() && d>=119 && d<159) return 4;
        if (fabsf(x-trayX())<13) return 5;
        int pin=int(floorf((trayX()-x+13)/26))-1;
        if (pin>=0 && pin<tray.pinCount) return 6+pin;
        return 0;
    }

    void indicators(float y) {
        auto& hw=center.system;
        float x=buttonX();
        ui.ink(ui.contrast(x-34,y,9));
        ui.label(!hw.sound.output || hw.sound.muted || hw.sound.volume<.01f ? L"\uE74F" :
                 hw.sound.volume<.5f ? L"\uE994" : L"\uE767",ui.symbols,x-47,y,26);
        ui.ink(ui.contrast(x-64,y,9));
        ui.label(hw.wireless ? L"\uE701" : L"\uE839",ui.symbols,x-77,y,26);
        if (!hw.online) ui.label(L"×",ui.body,x-61,y+3,15);
        ui.ink(ui.contrast(x-99,y,15));
        ui.label(hw.language,ui.body,x-119,y,40);
        if (hw.battery()) {
            WCHAR percent[8];
            swprintf_s(percent,L"%u%%",unsigned(hw.power.BatteryLifePercent));
            ui.ink(ui.contrast(x-139,y,16));
            ui.label(percent,ui.body,x-159,y,40);
        }
        tray.draw(ui,y);
    }

    void action(HWND hwnd,int id,bool right) {
        center.open=false;
        if (id==1) {
            if (right) center.system.sound.choose(hwnd);
            else center.system.sound.mute(false);
        } else if (id==2) center.settings(hwnd,L"ms-availablenetworks:");
        else if (id==3) {
            if (right) {
                center.settings(hwnd,L"ms-settings:regionlanguage");
                return;
            }
            HWND active=GetForegroundWindow();
            if (active && active!=hwnd)
                PostMessageW(active,WM_INPUTLANGCHANGEREQUEST,INPUTLANGCHANGE_FORWARD,0);
        } else if (id==4) center.settings(hwnd,L"ms-settings:batterysaver");
        else if (id==5) tray.toggle(hwnd,right);
        else if (id>=6) tray.deliver(hwnd,tray.lookup(id-6),right);
        dirty=true;
    }

    LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        // Both client and screen coordinates originate at (0,0) on the primary display.
        float x=short(LOWORD(lp))/params.scale, y=short(HIWORD(lp))/params.scale;
        switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_NCHITTEST:
            if (!button(x,y) && !card(x,y) && !indicator(x,y) && !trayHit(x,y)) return HTTRANSPARENT;
            return HTCLIENT;
        case WM_RBUTTONUP:
            if (trayHit(x,y)) {
                int index=tray.cell(x-tray.left(width()),y-cardY());
                if (index>=0) tray.deliver(hwnd,&tray.entries[index],true);
            }
            else action(hwnd,indicator(x,y),true);
            dirty=true;
            return 0;
        case WM_MOUSEWHEEL:
            if (trayHit(x,y)) {
                tray.wheel(GET_WHEEL_DELTA_WPARAM(wp));
                dirty=true;
            } else if (indicator(x,y)==1) {
                auto& sound=center.system.sound;
                sound.set(sound.volume+.02f*GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);
                dirty=true;
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (trayHit(x,y)) {
                tray.pressed=tray.cell(x-tray.left(width()),y-cardY());
                if (tray.pressed>=0) SetCapture(hwnd);
                dirty=true;
                return 0;
            }
            if (int id=indicator(x,y)) {
                action(hwnd,id,false);
                return 0;
            }
            if (button(x,y)) {
                tray.open=false;
                tray.progress=tray.velocity=0;
                center.open=!center.open;
                if (center.open) center.system.refreshAt=0;
            } else if (card(x,y)) center.press(hwnd,x-cardX(),y-cardY());
            dirty=true;
            return 0;
        case WM_MOUSEMOVE:
            if (center.adjusting) {
                center.drag(x-cardX());
                dirty=true;
            }
            return 0;
        case WM_LBUTTONUP:
            if (tray.pressed>=0) {
                int index=tray.pressed;
                tray.pressed=-1;
                ReleaseCapture();
                if (trayHit(x,y) && tray.cell(x-tray.left(width()),y-cardY())==index)
                    tray.deliver(hwnd,&tray.entries[index],false);
            } else center.click(hwnd,x-cardX(),y-cardY());
            dirty=true;
            return 0;
        case WM_CAPTURECHANGED: tray.pressed=-1; center.cancel(); return 0;
        case WM_CLOSE: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }

    bool init(HINSTANCE instance) {
        WNDCLASSW cls{};
        cls.lpfnWndProc=procedure;
        cls.hInstance=instance;
        cls.lpszClassName=L"qDockTopBar";
        cls.hCursor=LoadCursorW(nullptr,IDC_HAND);
        if (!RegisterClassW(&cls)) return false;
        params.scale=GetDpiForSystem()/96.f;
        params.topBar=1;
        window.hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,
            cls.lpszClassName,L"qDock Top Bar",WS_POPUP,0,0,1,1,nullptr,nullptr,instance,nullptr);
        return window.hwnd && SetWindowDisplayAffinity(window.hwnd,0x11) && ui.init();
    }

    bool draw(Glass& renderer,POINT cursor,float scale,bool fresh=true) {
        params.width=float(GetSystemMetrics(SM_CXSCREEN));
        params.height=ceilf((tray.progress>0 ? 300.f : center.progress>0 ? 384.f : 44.f)*scale);
        params.scale=scale;
        tray.anchor=trayX();
        params.trayProgress=tray.progress;
        params.trayCenter=tray.left(width())+132;
        params.trayHeight=tray.height();
        params.trayAnchor=trayX();
        params.cursorX=float(cursor.x);
        params.cursorY=float(cursor.y);
        params.attached=attachment;
        params.open=center.progress;
        params.hot=hover;
        fresh |= window.surface.w!=params.width || window.surface.h!=params.height;
        if (fresh) {
            if (!window.capture({0,0},int(params.width),int(params.height))) return false;
            if (tray.progress>0)
                center.sample(window.surface,tray.left(width()),cardY(),scale,264,tray.height());
            else if (center.progress>0)
                center.sample(window.surface,cardX(),cardY(),scale);
        }
        center.uniforms(params);
        params.lightCard=center.light ? 1.f : 0.f;
        if (!window.render(renderer,params,fresh) || !ui.begin(window.surface,scale)) return false;
        float y=middle();
        float left=width()-buttonX();
        ui.ink(ui.contrast(left,y,5));
        ui.circle(left,y,4);
        SYSTEMTIME time;
        GetLocalTime(&time);
        WCHAR clock[10];
        swprintf_s(clock,L"%02d:%02d",time.wHour,time.wMinute);
        ui.ink(ui.contrast(width()/2,y,21));
        ui.label(clock,ui.title,width()/2-40,y,80);
        float x=buttonX();
        ui.ink(ui.contrast(x,y,9));
        for (int dir=-1;dir<=1;dir+=2) {
            float row=y+dir*3.8f;
            ui.box(x-8,row-.85f,16,1.7f,.85f);
            ui.circle(x-dir*3.2f,row,2.65f);
        }
        indicators(y);
        if (tray.progress>0) tray.drawCard(ui,tray.left(width()),cardY());
        else center.draw(ui,cardX(),cardY());
        if (!ui.composite()) return false;
        if (tray.progress>0) tray.lens.draw(ui,tray.left(width()),cardY(),tray.opacity());
        return true;
    }

    bool tick(Glass& renderer,POINT cursor,float scale,float dt,ULONGLONG now,bool& animating) {
        if (Windows::fullscreen) {
            tray.open=false;
            tray.progress=tray.velocity=0;
            center.open=false;
            center.progress=center.velocity=0;
            if (center.adjusting || tray.pressed>=0) ReleaseCapture();
            if (tray.clipped) tray.finish();
            tray.lens={};
            tray.hovered=tray.pressed=-1;
            if (IsWindowVisible(window.hwnd)) ShowWindow(window.hwnd,SW_HIDE);
            dirty=true;
            return true;
        }
        bool loading=tray.loading;
        tray.tick(window.hwnd,ui,trayX(),scale);
        dirty|=loading!=tray.loading;
        center.system.update(now,center.adjusting);
        float x=cursor.x/scale, y=cursor.y/scale;
        bool down=(GetAsyncKeyState(VK_LBUTTON)&0x8000) || (GetAsyncKeyState(VK_RBUTTON)&0x8000);
        if (center.open && !center.adjusting) {
            if ((down && !pressedOutside && !button(x,y) && !card(x,y)) ||
                (GetAsyncKeyState(VK_ESCAPE)&0x8000)) center.open=false;

        }
        if (tray.open && ((down && !pressedOutside && !trayHit(x,y) && indicator(x,y)!=5)
                         || (GetAsyncKeyState(VK_ESCAPE)&0x8000))) tray.open=false;
        pressedOutside=down;
        animating=approach(attachment,speed,Windows::attached?1.f:0.f,26,dt);
        animating|=approach(tray.progress,tray.velocity,tray.open && (!tray.loading || tray.count>tray.taskbarCount)?1.f:0.f,28,dt);
        animating|=tray.animate(x-tray.left(width()),y-cardY(),dt,now);
        animating|=approach(hover,hoverSpeed,button(x,y)||center.open?1.f:0.f,35,dt);
        animating|=approach(center.progress,center.velocity,center.open?1.f:0.f,24,dt);
        animating|=center.animate(x-cardX(),y-cardY(),dt);
        float reach=((center.open || tray.open) && x>cardX()-180 ? 440 : 240);
        if (dirty || (y>reach && lightY>reach*scale)) {
            lightX=float(cursor.x);
            lightY=float(cursor.y);
            vx=vy=0;
        } else {
            animating|=approach(lightX,vx,float(cursor.x),92,dt);
            animating|=approach(lightY,vy,float(cursor.y),92,dt);
        }
        // The first attached frame needs a freshly generated blur pyramid.
        bool fresh=dirty || now>=captureAt || Windows::moving ||
                   (params.attached==0 && attachment>0);
        if (!fresh && !animating) return true;
        dirty=false;
        if (fresh) captureAt=now+(center.open ? 66 : 180);
        POINT light{LONG(roundf(lightX)),LONG(roundf(lightY))};
        return draw(renderer,light,scale,fresh) && window.present({0,0});
    }
}
