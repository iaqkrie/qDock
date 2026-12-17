#pragma once
#include "../core/Animation.h"
#include "Overlay.h"

// One continuous surface follows the selection across cell boundaries.
// All distances and velocities are in DIPs and DIPs/s.
struct TrayLens {
    float x{},y{},vx{},vy{},depth{},vz{},press{},vp{};
    float tx{},ty{},lightX{},lightY{},lx{},ly{};

    bool update(int cell,float mx,float my,bool held,float dt) {
        if (cell>=0) {
            float cx=32+40*(cell%6),cy=32+40*(cell/6);
            tx=cx+(mx-cx)*.19f;
            ty=cy+(my-cy)*.19f;
            if (depth==0) { x=tx; y=ty; vx=vy=0; }
        }
        bool active=approach(depth,vz,cell>=0?1.f:0.f,cell>=0?42:30,dt);
        active|=approach(press,vp,held?1.f:0.f,54,dt);
        active|=approach(x,vx,tx,48,dt);
        active|=approach(y,vy,ty,48,dt);
        active|=approach(lightX,lx,cell>=0?mx-tx:0,32,dt);
        active|=approach(lightY,ly,cell>=0?my-ty:0,32,dt);
        return active;
    }

    static float clamp(float a) { return fminf(1,fmaxf(a,0)); }
    static float channel(DWORD c,int shift) { return float((c>>shift)&255); }

    // Use the composited icon and glass as the optical source. Reuse the
    // finished D2D mask as scratch, copying only the lens footprint.
    void draw(Overlay& ui,float left,float top,float opacity) const {
        float z=depth*opacity;
        if (z<.005f) return;
        float dpi=ui.scale,cx=(left+x)*dpi,cy=(top+y)*dpi;
        int w=ui.mask.w,h=ui.mask.h;
        int x0=int(cx-34*dpi),x1=int(cx+34*dpi)+1;
        int y0=int(cy-34*dpi),y1=int(cy+34*dpi)+1;
        if (x0<0 || y0<0 || x1>w || y1>h) return;
        DWORD* src=(DWORD*)ui.mask.pixels;
        for (int j=y0;j<y1;j++)
            memcpy(src+j*w+x0,ui.backdrop+j*w+x0,(x1-x0)*sizeof(DWORD));

        float speed=sqrtf(vx*vx+vy*vy);
        float ux=vx/fmaxf(1,speed),uy=vy/fmaxf(1,speed);
        float stretch=1+.30f*clamp(speed/800);
        float axis=1/stretch-stretch;
        float half=14+4*z-1.6f*press;
        float radius=half*.76f;
        for (int j=y0;j<y1;j++) for (int i=x0;i<x1;i++) {
            float dx=(i+.5f-cx)/dpi,dy=(j+.5f-cy)/dpi;
            // Inverse stretch along motion, reciprocal stretch across it.
            float projection=axis*(dx*ux+dy*uy);
            float px=dx*stretch+ux*projection,py=dy*stretch+uy*projection;
            float ax=fabsf(px)-half+radius,ay=fabsf(py)-half+radius;
            float a=fmaxf(ax,0),b=fmaxf(ay,0),len=sqrtf(a*a+b*b);
            float d=len+fminf(fmaxf(ax,ay),0)-radius;
            if (d>7) continue;
            DWORD base=src[j*w+i];
            if (base>>24!=255) continue;
            float coverage=clamp(.5f-d*dpi);
            float shadow=(1-coverage)*(.16f+.065f*dy/half)*expf(-.43f*fmaxf(d,0))*z;
            float rim=expf(-fabsf(d+.7f)*1.5f);
            float bevel=expf(-fabsf(d)*.46f);
            // Compress the underlying image towards the rim. The central
            // zone magnifies mildly, keeping small glyphs distinguishable.
            float bend=z*(.055f+.025f*press+.61f*bevel);
            float sx=i-dx*dpi*bend,sy=j-dy*dpi*bend;
            int ix=int(sx),iy=int(sy);
            float fx=sx-ix,fy=sy-iy;
            const DWORD* q=src+iy*w+ix;
            float nx=copysignf(a,px)/fmaxf(len,.01f),ny=copysignf(b,py)/fmaxf(len,.01f);
            float side=nx*(.62f+.013f*lightX)+ny*(-.78f+.012f*lightY);
            float spark=clamp(fabsf(side));
            spark*=spark;
            float focusX=dx-lightX*.55f,focusY=dy-lightY*.55f;
            float glow=expf(-.004f*(focusX*focusX+focusY*focusY));
            float light=(.025f+glow*(.075f+.11f*press)+rim*(.09f+.58f*spark*spark))*z;
            float shade=bevel*(1-spark)*.24f*z;
            DWORD out=0xff000000;
            for (int k=0;k<24;k+=8) {
                float v0=channel(q[0],k)*(1-fx)+channel(q[1],k)*fx;
                float v1=channel(q[w],k)*(1-fx)+channel(q[w+1],k)*fx;
                float v=(v0+(v1-v0)*fy)*(1-shade);
                v+=(255-v)*light;
                float raw=channel(base,k);
                out|=DWORD(fminf(255,fmaxf(0,raw*(1-shadow)+(v-raw)*coverage))+.5f)<<k;
            }
            ui.backdrop[j*w+i]=out;
        }
    }
};
