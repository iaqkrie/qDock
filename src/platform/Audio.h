#pragma once
#include <mmdeviceapi.h>
#include <endpointvolume.h>

// Windows exposes default endpoint selection through PolicyConfig. Keep
// its ABI isolated and offer Sound Settings if this version is unavailable.
struct EndpointPolicy : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(LPCWSTR,WAVEFORMATEX**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(LPCWSTR,int,WAVEFORMATEX**)=0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(LPCWSTR)=0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(LPCWSTR,WAVEFORMATEX*,WAVEFORMATEX*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(LPCWSTR,int,LONGLONG*,LONGLONG*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(LPCWSTR,LONGLONG*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(LPCWSTR,void*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(LPCWSTR,void*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(LPCWSTR,const PROPERTYKEY&,PROPVARIANT*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(LPCWSTR,const PROPERTYKEY&,PROPVARIANT*)=0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR,ERole)=0;
};

struct Sound {
    IMMDeviceEnumerator* devices{};
    IAudioEndpointVolume *output{},*input{};
    BOOL muted{},micMuted{};
    float volume{};
    WCHAR name[128]{};
    static void deviceName(IMMDevice* device,WCHAR (&label)[128]) {
        constexpr PROPERTYKEY friendly{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
        IPropertyStore* properties{};
        wcscpy_s(label,L"Устройство вывода");
        if (FAILED(device->OpenPropertyStore(STGM_READ,&properties))) return;
        PROPVARIANT value{};
        if (SUCCEEDED(properties->GetValue(friendly,&value)) && value.vt==VT_LPWSTR)
            wcsncpy_s(label,value.pwszVal,_TRUNCATE);
        PropVariantClear(&value);
        properties->Release();
    }

    IAudioEndpointVolume* endpoint(EDataFlow flow) {
        IMMDevice* device{};
        if (!devices || FAILED(devices->GetDefaultAudioEndpoint(flow,eMultimedia,&device))) return nullptr;
        IAudioEndpointVolume* result{};
        device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_INPROC_SERVER,nullptr,(void**)&result);
        if (flow==eRender) deviceName(device,name);
        device->Release();
        return result;
    }

    void update() {
        if (!devices) CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
                                       __uuidof(IMMDeviceEnumerator),(void**)&devices);
        release(output); release(input);
        wcscpy_s(name,L"Параметры звука");
        output=endpoint(eRender);
        input=endpoint(eCapture);
        if (output) {
            output->GetMasterVolumeLevelScalar(&volume);
            output->GetMute(&muted);
        }
        if (input) input->GetMute(&micMuted);
    }

    void set(float value) {
        value=fmaxf(0,fminf(1,value));
        if (output && SUCCEEDED(output->SetMasterVolumeLevelScalar(value,nullptr))) {
            volume=value;
            if (value>0 && muted && SUCCEEDED(output->SetMute(FALSE,nullptr))) muted=FALSE;
        }
    }

    void mute(bool mic) {
        auto device=mic ? input : output;
        BOOL& state=mic ? micMuted : muted;
        if (device && SUCCEEDED(device->SetMute(!state,nullptr))) state=!state;
    }

    bool select(LPCWSTR id) {
        constexpr GUID cls{0x870af99c,0x171d,0x4f9e,{0xaf,0x0d,0xe6,0x3d,0xf4,0x0c,0x2b,0xc9}};
        constexpr GUID iid{0xf8679f50,0x850a,0x41cf,{0x9c,0x72,0x43,0x0f,0x29,0x02,0x90,0xc8}};
        EndpointPolicy* policy{};
        if (FAILED(CoCreateInstance(cls,nullptr,CLSCTX_INPROC_SERVER,iid,(void**)&policy))) return false;
        HRESULT hr=policy->SetDefaultEndpoint(id,eMultimedia);
        if (SUCCEEDED(hr)) policy->SetDefaultEndpoint(id,eConsole);
        policy->Release();
        return SUCCEEDED(hr);
    }

    void choose(HWND hwnd) {
        HMENU menu=CreatePopupMenu();
        IMMDeviceCollection* collection{};
        LPWSTR ids[64]{};
        UINT count{};
        if (devices && SUCCEEDED(devices->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&collection))) {
            collection->GetCount(&count);
            for (UINT i=0;i<count && i<64;i++) {
                IMMDevice* device{};
                if (FAILED(collection->Item(i,&device))) continue;
                WCHAR label[128]{};
                deviceName(device,label);
                if (SUCCEEDED(device->GetId(&ids[i])))
                    AppendMenuW(menu,!wcscmp(label,name)?MF_CHECKED:MF_STRING,i+1,label);
                device->Release();
            }
            collection->Release();
        }
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,100,L"Параметры звука");
        POINT p;
        GetCursorPos(&p);
        SetForegroundWindow(hwnd);
        int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTALIGN,p.x,p.y,0,hwnd,nullptr);
        DestroyMenu(menu);
        if (cmd==100 || (cmd>0 && cmd<=64 && !select(ids[cmd-1])))
            ShellExecuteW(hwnd,L"open",L"ms-settings:sound",nullptr,nullptr,SW_SHOW);
        for (auto id:ids) CoTaskMemFree(id);
        update();
    }

    void close() { release(input); release(output); release(devices); }
};
