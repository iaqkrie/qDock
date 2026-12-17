#pragma once

struct IconAtlas {
    ID3D11Texture2D* atlas{};
    ID3D11ShaderResourceView* iconView{};
    UINT layers{};
    unsigned loaded[capacity]{};
    Layout params{};
    DWORD iconPixels[256*256]{};

    bool createAtlas(ID3D11Device* device,UINT count) {
        release(iconView);
        release(atlas);
        ZeroMemory(loaded,sizeof(loaded));
        layers = count ? (count+7)&~7u : 8;
        D3D11_TEXTURE2D_DESC desc{256,256,9,layers,DXGI_FORMAT_B8G8R8A8_UNORM,{1,0},
            D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,
            0,D3D11_RESOURCE_MISC_GENERATE_MIPS};
        return SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&atlas)) &&
               SUCCEEDED(device->CreateShaderResourceView(atlas,nullptr,&iconView));
    }

    void uploadIcon(ID3D11DeviceContext* context,HDC dc, App& app, UINT slot) {
        ZeroMemory(iconPixels,sizeof(iconPixels));
        BITMAP bitmap{};
        int size = 0;
        if (app.icon && GetObjectW(app.icon,sizeof(bitmap),&bitmap) &&
            bitmap.bmWidth==bitmap.bmHeight && bitmap.bmWidth<=256) {
            BITMAPINFO info{};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER),bitmap.bmWidth,-bitmap.bmHeight,1,32,BI_RGB};
            if (GetDIBits(dc,app.icon,0,bitmap.bmHeight,iconPixels,&info,DIB_RGB_COLORS))
                size = bitmap.bmWidth;
        }
        // Some shell providers put a small legacy icon inside a 256px canvas.
        int x0=size, y0=size, x1=0, y1=0;
        for (int y=0;y<size;y++) {
            for (int x=0;x<size;x++) {
                if ((iconPixels[y*size+x]>>24)<6) continue;
                if (x<x0) x0=x;
                if (y<y0) y0=y;
                if (x>=x1) x1=x+1;
                if (y>=y1) y1=y+1;
            }
        }
        int extent = x1-x0>y1-y0 ? x1-x0 : y1-y0;
        if (extent<=0) {
            size=extent=64;
            BITMAPINFO info{};
            info.bmiHeader={sizeof(BITMAPINFOHEADER),size,-size,1,32,BI_RGB};
            void* data{};
            HDC canvas=CreateCompatibleDC(dc);
            HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
            if (canvas && image) {
                HGDIOBJ original=SelectObject(canvas,image);
                ZeroMemory(data,size*size*4);
                DrawIconEx(canvas,0,0,LoadIconW(nullptr,IDI_APPLICATION),size,size,0,nullptr,DI_NORMAL);
                GdiFlush();
                memcpy(iconPixels,data,size*size*4);
                SelectObject(canvas,original);
            }
            DeleteObject(image);
            DeleteDC(canvas);
        }
        int startX=0, startY=0;
        if (extent<size*.65f) {
            startX=(x0+x1-extent)/2;
            startY=(y0+y1-extent)/2;
            if (startX<0) startX=0;
            if (startY<0) startY=0;
            if (startX+extent>size) startX=size-extent;
            if (startY+extent>size) startY=size-extent;
        } else extent=size;
        if (size<256) {
            for (int y=size-1;y>=0;y--) {
                memmove(iconPixels+y*256,iconPixels+y*size,size*4);
                ZeroMemory(iconPixels+y*256+size,(256-size)*4);
            }
        }
        params.origins[slot]={startX/256.f,startY/256.f};
        params.items[slot].width=params.items[slot].height=extent/256.f;
        context->UpdateSubresource(atlas,D3D11CalcSubresource(0,slot,9),nullptr,iconPixels,1024,0);
        loaded[slot]=app.iconId;
    }


    bool update(Glass& renderer,HDC dc,int first) {
        if ((!atlas || layers<params.count) && !createAtlas(renderer.device,params.count)) return false;
        bool dirty=false;
        for (UINT i=0;i<params.count;i++) {
            App& app=apps[first+i];
            params.items[i].hover=app.zoom;
            params.items[i].running=app.count>0 ? 1.f : 0.f;
            if (loaded[i]!=app.iconId) {
                uploadIcon(renderer.context,dc,app,i);
                dirty=true;
            }
        }
        if (dirty) renderer.context->GenerateMips(iconView);
        return true;
    }

    ~IconAtlas() {
        release(atlas);
        release(iconView);
    }
};
