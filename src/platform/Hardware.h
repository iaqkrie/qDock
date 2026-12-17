#pragma once
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <iphlpapi.h>
#include "Audio.h"
#include "Radios.h"

// DDC/CI requests can block for multiple frames. Coalesce successive
// slider movements and keep all physical monitor handles on one worker.
struct Brightness {
    HANDLE wake{},thread{};
    volatile LONG requested=-1,current=-1,stopping=0;

    static DWORD WINAPI run(void* context) {
        auto self=static_cast<Brightness*>(context);
        while (!self->stopping) {
            HMONITOR display=MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY);
            PHYSICAL_MONITOR monitor{};
            DWORD n{},lo{},value{},hi{};
            bool found=GetNumberOfPhysicalMonitorsFromHMONITOR(display,&n) && n==1 &&
                       GetPhysicalMonitorsFromHMONITOR(display,1,&monitor);
            bool ok=found && GetMonitorBrightness(monitor.hPhysicalMonitor,&lo,&value,&hi) && hi>lo;
            InterlockedExchange(&self->current,ok ? MulDiv(value-lo,100,hi-lo) : -1);
            while (!self->stopping && WaitForSingleObject(self->wake,15000)==WAIT_OBJECT_0) {
                LONG target=InterlockedExchange(&self->requested,-1);
                if (target<0 || !ok) break;
                if (!SetMonitorBrightness(monitor.hPhysicalMonitor,lo+MulDiv(hi-lo,target,100))) break;
                InterlockedExchange(&self->current,target);
            }
            if (found) DestroyPhysicalMonitor(monitor.hPhysicalMonitor);
        }
        return 0;
    }

    void start() {
        wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if (wake) thread=CreateThread(nullptr,0,run,this,0,nullptr);
    }

    void set(float value) {
        if (current<0) return;
        InterlockedExchange(&requested,LONG(value*100+.5f));
        SetEvent(wake);
    }

    void close() {
        InterlockedExchange(&stopping,1);
        if (thread) {
            SetEvent(wake);
            WaitForSingleObject(thread,1500);
            CloseHandle(thread);
        }
        if (wake) CloseHandle(wake);
    }
};

struct Hardware {
    Sound sound;
    Radios radios;
    Brightness brightness;
    WCHAR language[16]{};
    bool online{},wireless{};
    SYSTEM_POWER_STATUS power{};
    ULONGLONG refreshAt{};
    HKL layout{};

    void init() {
        radios.init();
        brightness.start();
    }

    void update(ULONGLONG now,bool dragging) {
        HKL active=GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),nullptr));
        if (active!=layout) {
            layout=active;
            GetLocaleInfoW(LOWORD((ULONG_PTR)layout),LOCALE_SISO639LANGNAME,language,16);
            CharUpperBuffW(language,(DWORD)wcslen(language));
        }
        if (radios.discovery || radios.access) radios.update(now);
        if (now<refreshAt || dragging) return;
        refreshAt=now+1200;
        sound.update();
        radios.update(now);
        // Local route lookup to TEST-NET-1. No packets are sent.
        MIB_IPFORWARDROW route{};
        MIB_IFROW adapter{};
        online=wireless=false;
        if (GetBestRoute(0x010200c0,0,&route)==NO_ERROR) {
            adapter.dwIndex=route.dwForwardIfIndex;
            if (GetIfEntry(&adapter)==NO_ERROR) {
                online=adapter.dwOperStatus==IF_OPER_STATUS_OPERATIONAL ||
                       adapter.dwOperStatus==IF_OPER_STATUS_CONNECTED;
                wireless=online && adapter.dwType==IF_TYPE_IEEE80211;
            }
        }
        GetSystemPowerStatus(&power);
    }

    bool battery() const { return power.BatteryFlag!=255 && !(power.BatteryFlag&128)
                                  && power.BatteryLifePercent<=100; }
    void close() { radios.close(); sound.close(); brightness.close(); }
};
