#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>

#include "../../shaders/Material.h"

struct Item {
    float hover, running, width, height;
};
struct Origin {
    float x,y,padding[2];
};
struct Layout {
    float width, height, scale, slide;
    float cursorX, cursorY, pitch;
    UINT count;
    float topBar, attached, open, hot;
    float lightCard, hovered, pressed, mic;
    float sound, brightness, soundDrag, brightnessDrag;
    float soundStretch, brightnessStretch, micPress, muted;
    float wifi, bluetooth, micAvailable, audioAvailable;
    float trayProgress, trayCenter, trayHeight, trayAnchor;
    Item items[128];
    Origin origins[128];
};

template<class T> void release(T*& object) {
    if (object) object->Release();
    object = nullptr;
}

struct RenderTarget {
    ID3D11Buffer *output{}, *stage{};
    ID3D11Texture2D* input{};
    ID3D11ShaderResourceView* source{};
    ID3D11UnorderedAccessView* target{};
    UINT width{}, height{};
    bool prepare(ID3D11Device* device,UINT w,UINT h,bool blur) {
        if (w==width && h==height) return true;
        release(input); release(output); release(stage);
        release(source); release(target);
        D3D11_TEXTURE2D_DESC texture{w,h,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},
                                     D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE};
        if (blur) {
            texture.MipLevels=0;
            texture.BindFlags|=D3D11_BIND_RENDER_TARGET;
            texture.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        }
        if (FAILED(device->CreateTexture2D(&texture,nullptr,&input)) ||
            FAILED(device->CreateShaderResourceView(input,nullptr,&source))) return false;
        D3D11_BUFFER_DESC desc{w*h*4,D3D11_USAGE_DEFAULT,D3D11_BIND_UNORDERED_ACCESS,
                               0,D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,4};
        if (FAILED(device->CreateBuffer(&desc,nullptr,&output)) ||
            FAILED(device->CreateUnorderedAccessView(output,nullptr,&target))) return false;
        desc = {w*h*4,D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ};
        if (FAILED(device->CreateBuffer(&desc,nullptr,&stage))) return false;
        width = w;
        height = h;
        return true;
    }


    ~RenderTarget() {
        release(source); release(target); release(input);
        release(output); release(stage);
    }
};

struct Glass {
    ID3D11Device* device{};
    ID3D11DeviceContext* context{};
    ID3D11ComputeShader* effect{};
    ID3D11Buffer* layout{};
    ID3D11SamplerState* sampler{};

    bool init() {
        D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,
                &level,1,D3D11_SDK_VERSION,&device,nullptr,&context))) return false;
        ID3DBlob *code{}, *errors{};
        HRESULT result = D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,
            "main","cs_5_0",0,0,&code,&errors);
        if (errors) OutputDebugStringA((char*)errors->GetBufferPointer());
        release(errors);
        if (FAILED(result)) return false;
        result = device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&effect);
        release(code);
        if (FAILED(result)) return false;
        D3D11_SAMPLER_DESC sampling{};
        sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampling.MaxLOD = D3D11_FLOAT32_MAX;
        D3D11_BUFFER_DESC desc{sizeof(Layout),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
        return SUCCEEDED(device->CreateSamplerState(&sampling,&sampler)) &&
               SUCCEEDED(device->CreateBuffer(&desc,nullptr,&layout));
    }

    bool render(RenderTarget& frame, Layout& params,ID3D11ShaderResourceView* iconView,void* pixels,UINT w,UINT h,bool capture) {
        if (!frame.prepare(device,w,h,params.topBar>0)) return false;
        if (capture) {
            context->UpdateSubresource(frame.input,0,nullptr,pixels,w*4,0);
            if (params.topBar>0 && (params.attached>0 || params.open>0 || params.trayProgress>0))
                context->GenerateMips(frame.source);
        }
        context->UpdateSubresource(layout,0,nullptr,&params,0,0);
        context->CSSetShader(effect,nullptr,0);
        context->CSSetConstantBuffers(0,1,&layout);
        ID3D11ShaderResourceView* views[]{frame.source,iconView};
        context->CSSetShaderResources(0,2,views);
        context->CSSetSamplers(0,1,&sampler);
        context->CSSetUnorderedAccessViews(0,1,&frame.target,nullptr);
        context->Dispatch((w+7)/8,(h+7)/8,1);
        context->CopyResource(frame.stage,frame.output);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(frame.stage,0,D3D11_MAP_READ,0,&mapped))) return false;
        memcpy(pixels,mapped.pData,w*h*4);
        context->Unmap(frame.stage,0);
        return true;
    }

    ~Glass() {
        release(sampler);
        release(layout); release(effect); release(context); release(device);
    }
};
