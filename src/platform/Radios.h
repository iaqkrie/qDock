#pragma once
#include <roapi.h>
#include <winstring.h>
#include <windows.devices.radios.h>

namespace RadioApi=ABI::Windows::Devices::Radios;
struct Radios {
    using List=ABI::Windows::Foundation::Collections::IVectorView<RadioApi::Radio*>;
    using Discovery=ABI::Windows::Foundation::IAsyncOperation<List*>;
    using Access=ABI::Windows::Foundation::IAsyncOperation<RadioApi::RadioAccessStatus>;
    RadioApi::IRadioStatics* manager{};
    RadioApi::IRadio* radio[2]{};
    Discovery* discovery{};
    Access* access{};
    bool on[2]{},allowed[2]{},changing{};
    int pending=-1;
    ULONGLONG scanAt{};

    void init() {
        HSTRING name{};
        constexpr WCHAR type[]=L"Windows.Devices.Radios.Radio";
        if (SUCCEEDED(WindowsCreateString(type,ARRAYSIZE(type)-1,&name))) {
            RoGetActivationFactory(name,__uuidof(RadioApi::IRadioStatics),(void**)&manager);
            WindowsDeleteString(name);
        }
    }

    static bool done(IUnknown* operation) {
        IAsyncInfo* info{};
        if (FAILED(operation->QueryInterface(__uuidof(IAsyncInfo),(void**)&info))) return true;
        AsyncStatus status{};
        HRESULT hr=info->get_Status(&status);
        release(info);
        return FAILED(hr) || status!=Started;
    }

    void update(ULONGLONG now) {
        if (!manager) return;
        if (access && done(access)) {
            RadioApi::RadioAccessStatus result{};
            bool ok=SUCCEEDED(access->GetResults(&result)) && result==RadioApi::RadioAccessStatus_Allowed;
            release(access);
            if (ok && !changing) {
                changing=true;
                auto state=on[pending] ? RadioApi::RadioState_Off : RadioApi::RadioState_On;
                ok=SUCCEEDED(radio[pending]->SetStateAsync(state,&access));
            }
            if (!access) {
                if (!ok) ShellExecuteW(nullptr,L"open",pending ? L"ms-settings:bluetooth" :
                                      L"ms-settings:network-wifi",nullptr,nullptr,SW_SHOW);
                pending=-1;
                scanAt=0;
            }
        }
        if (access) return;
        if (!discovery && now>=scanAt) {
            manager->GetRadiosAsync(&discovery);
            scanAt=now+8000;
        }
        if (discovery && done(discovery)) {
            List* list{};
            if (SUCCEEDED(discovery->GetResults(&list)) && list) {
                release(radio[0]); release(radio[1]);
                UINT n{};
                list->get_Size(&n);
                for (UINT i=0;i<n;i++) {
                    RadioApi::IRadio* device{};
                    if (FAILED(list->GetAt(i,&device)) || !device) continue;
                    RadioApi::RadioKind kind{};
                    device->get_Kind(&kind);
                    if (kind==RadioApi::RadioKind_WiFi && !radio[0]) radio[0]=device;
                    else if (kind==RadioApi::RadioKind_Bluetooth && !radio[1]) radio[1]=device;
                    else release(device);
                }
                release(list);
            }
            release(discovery);
        }
        for (int i=0;i<2;i++) {
            RadioApi::RadioState state{};
            if (radio[i]) {
#ifdef __MINGW32__
                // This SDK declares the out enum with an extra pointer level.
                RadioApi::RadioState* value{};
                radio[i]->get_State(&value);
                memcpy(&state,&value,sizeof(state));
#else
                radio[i]->get_State(&state);
#endif
            }
            on[i]=state==RadioApi::RadioState_On;
            allowed[i]=on[i] || state==RadioApi::RadioState_Off;
        }
    }

    bool toggle(int index) {
        if (access) return true;
        if (!allowed[index] || FAILED(manager->RequestAccessAsync(&access))) return false;
        changing=false;
        pending=index;
        return true;
    }

    void close() {
        release(access); release(discovery); release(radio[0]); release(radio[1]); release(manager);
    }
};
