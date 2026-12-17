#pragma once
#include "../graphics/Overlay.h"
#include "../platform/Hardware.h"
#include "../core/Animation.h"

struct Spring {
    float value{},speed{};
    bool move(float target,float dt,float rate=28) {
        return approach(value,speed,target,rate,dt);
    }
};

struct ControlCenter {
    bool light{};
    void sample(const Surface& surface,float left,float top,float scale,float width=320,float height=324) {
        const auto* pixels=(const DWORD*)surface.pixels;
        float sum=0;
        int samples=0;
        for (int j=10;j<height;j+=20) {
            for (int i=12;i<width;i+=24) {
                int x=int((left+i)*scale),y=int((top+j)*scale);
                if (x<0 || y<0 || x>=surface.w || y>=surface.h) continue;
                DWORD c=pixels[y*surface.w+x];
                sum+=.2126f*((c>>16)&255)+.7152f*((c>>8)&255)+.0722f*(c&255);
                samples++;
            }
        }
        // Hysteresis keeps all labels on one palette as windows pass underneath.
        if (samples) light=sum/samples>(light ? 122.f : 146.f);
    }

    Hardware system;
    bool open{},adjusting{};
    float progress{},velocity{};
    int hover{},pressed{};
    Spring level,brightness,mic,grip[2],switchGrip,radio[2];
    float brightnessTarget{};
    bool initialized{},switchDrag{};
    float startX{},switchPosition{};

    int hit(float x,float y) const {
        if (progress<.95f || x<12 || x>308) return 0;
        if (y<42) return x>263 ? 10 : 0;
        if (y<=103) return x<160 ? 1 : 2;
        if (y>=115 && y<158) return 3;
        if (y>=158 && y<201) return 4;
        if (y>=203 && y<242) return 5;
        if (y>=245 && y<=281) return 6;
        if (y>=284 && y<=318) {
            for (int i=0;i<3;i++)
                if (fabsf(x-104-i*56)<24) return 7+i;
        }
        return 0;
    }

    void cancel() {
        adjusting=false;
        switchDrag=false;
        pressed=0;
    }

    void drag(float x) {
        if (!adjusting) return;
        float value=fminf(1,fmaxf(0,(x-54)/198));
        if (pressed==3) system.sound.set(value);
        if (pressed==4) {
            brightnessTarget=value;
            system.brightness.set(value);
        }
        if (pressed==5 && (switchDrag || fabsf(x-startX)>4)) {
            switchDrag=true;
            switchPosition=fminf(1,fmaxf(0,(x-268)/20));
        }
    }

    void press(HWND hwnd,float x,float y) {
        pressed=hit(x,y);
        if (!pressed) return;
        startX=x;
        adjusting=(pressed==3 && x>43 && system.sound.output) ||
                  (pressed==4 && system.brightness.current>=0) ||
                  (pressed==5 && x>=246 && system.sound.input);
        SetCapture(hwnd);
        drag(x);
    }

    void settings(HWND hwnd,const WCHAR* uri) {
        open=false;
        ShellExecuteW(hwnd,L"open",uri,nullptr,nullptr,SW_SHOW);
    }

    void click(HWND hwnd,float x,float y) {
        int action=pressed;
        bool dragged=adjusting;
        bool commit=action==hit(x,y) || dragged;
        bool toggle=!switchDrag || (switchPosition>.5f)==bool(system.sound.micMuted);
        cancel();
        if (GetCapture()==hwnd) ReleaseCapture();
        if (!action || !commit) return;
        if (action==1 || action==2) {
            int index=action-1;
            if (startX-(index?164:14)<=49 && system.radios.toggle(index)) return;
            settings(hwnd,index ? L"ms-settings:bluetooth" : L"ms-availablenetworks:");
        } else if (action==3 && !dragged) {
            if (system.sound.output) system.sound.mute(false);
            else settings(hwnd,L"ms-settings:sound");
        } else if (action==4 && !dragged) settings(hwnd,L"ms-settings:display");
        else if (action==5) {
            if (!system.sound.input) settings(hwnd,L"ms-settings:sound");
            else if (toggle) system.sound.mute(true);
        } else if (action==6) system.sound.choose(hwnd);
        else if (action>=7 && action<=9) {
            int commands[]={APPCOMMAND_MEDIA_PREVIOUSTRACK,APPCOMMAND_MEDIA_PLAY_PAUSE,
                            APPCOMMAND_MEDIA_NEXTTRACK};
            PostMessageW(hwnd,WM_APPCOMMAND,(WPARAM)hwnd,MAKELPARAM(0,commands[action-7]));
        } else if (action==10) settings(hwnd,L"ms-settings:");
    }

    bool animate(float x,float y,float dt) {
        if (!open && progress<=0) return false;
        int previous=hover;
        hover=hit(x,y);
        bool changed=previous!=hover;
        auto& sound=system.sound;
        if (!initialized) {
            level.value=sound.volume;
            brightness.value=system.brightness.current/100.f;
            mic.value=sound.input && !sound.micMuted;
            initialized=true;
        }
        changed|=level.move(sound.volume,dt,adjusting?85:35);
        if (system.brightness.current>=0) {
            float target=adjusting && pressed==4 ? brightnessTarget : system.brightness.current/100.f;
            changed|=brightness.move(target,dt,75);
        }
        for (int i=0;i<2;i++) {
            changed|=grip[i].move(pressed==3+i && adjusting ? 1.f : (hover==3+i?.18f:0.f),dt,38);
            changed|=radio[i].move(system.radios.on[i],dt);
        }
        changed|=mic.move(switchDrag ? switchPosition : float(sound.input && !sound.micMuted),dt,32);
        changed|=switchGrip.move(pressed==5 ? 1.f : fminf(1,fabsf(mic.speed)*.18f),dt,45);
        return changed;
    }

    void uniforms(Layout& params) {
        params.hovered=float(hover);
        params.pressed=float(pressed);
        params.mic=mic.value;
        params.sound=level.value;
        params.brightness=system.brightness.current<0 ? -1 : brightness.value;
        params.soundDrag=grip[0].value;
        params.brightnessDrag=grip[1].value;
        params.soundStretch=fminf(6,fabsf(level.speed)*.65f);
        params.brightnessStretch=fminf(6,fabsf(brightness.speed)*.65f);
        params.micPress=switchGrip.value;
        params.muted=float(system.sound.muted);
        params.wifi=radio[0].value;
        params.bluetooth=radio[1].value;
        params.micAvailable=system.sound.input!=nullptr;
        params.audioAvailable=system.sound.output!=nullptr;
    }

    void draw(Overlay& ui,float x,float y) {
        if (progress<.92f) return;
        ui.opacity=(progress-.92f)/.08f;
        x+=(1-progress)*151;
        y-=(1-progress)*336;
        float ink=light ? .055f : 1.f;
        auto& audio=system.sound;
        ui.ink(ink);
        ui.label(L"Центр управления",ui.title,x+20,y+24,235,DWRITE_TEXT_ALIGNMENT_LEADING);
        ui.label(L"\uE713",ui.symbols,x+270,y+24,35);
        for (int i=0;i<2;i++) {
            float left=x+14+150*i;
            ui.ink(system.radios.on[i] ? 1.f : ink);
            ui.label(i ? L"\uE702" : L"\uE701",ui.symbols,left+9,y+74,34);
            ui.ink(ink);
            ui.label(i ? L"Bluetooth" : L"Wi-Fi",ui.body,left+50,y+65,90,DWRITE_TEXT_ALIGNMENT_LEADING);
            const WCHAR* status=system.radios.pending==i ? L"Ожидание" :
                (!system.radios.allowed[i] ? L"Настройки" : (system.radios.on[i]?L"Вкл.":L"Выкл."));
            ui.ink(ink,.78f);
            ui.label(status,ui.body,left+50,y+84,90,DWRITE_TEXT_ALIGNMENT_LEADING);
        }
        for (int i=0;i<2;i++) {
            float row=y+136+i*44;
            ui.ink(ink);
            ui.label(i?L"\uE706":(audio.muted ? L"\uE74F":L"\uE767"),ui.symbols,x+17,row,30);
            bool enabled=i ? system.brightness.current>=0 : audio.output!=nullptr;
            if (enabled) {
                WCHAR value[8];
                swprintf_s(value,L"%d",int((i?brightness.value:level.value)*100+.5f));
                ui.label(value,ui.body,x+267,row,36);
            } else {
                ui.label(i ? L"Параметры экрана" : L"Параметры звука",ui.body,
                         x+52,row,238,DWRITE_TEXT_ALIGNMENT_LEADING);
                ui.label(L"\uE76C",ui.symbols,x+273,row,25);
            }
        }
        ui.label(audio.micMuted ? L"\uF781":L"\uE720",ui.symbols,x+17,y+222,30);
        ui.label(audio.input ? L"Микрофон" : L"Параметры микрофона",ui.body,
                 x+52,y+222,200,DWRITE_TEXT_ALIGNMENT_LEADING);
        ui.label(L"\uE7F5",ui.symbols,x+17,y+263,30);
        WCHAR shortName[128];
        wcscpy_s(shortName,audio.name);
        if (wcslen(shortName)>30) wcscpy_s(shortName+29,99,L"…");
        ui.label(shortName,ui.body,x+52,y+263,215,DWRITE_TEXT_ALIGNMENT_LEADING);
        ui.label(L"\uE76C",ui.symbols,x+273,y+263,25);
        ui.label(L"\uE892",ui.symbols,x+81,y+301,46);
        ui.label(L"\uE768",ui.symbols,x+137,y+301,46);
        ui.label(L"\uE893",ui.symbols,x+193,y+301,46);
    }
};
