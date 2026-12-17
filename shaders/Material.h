#pragma once

constexpr char shader[] = R"(
Texture2D<float4> desktop : register(t0);
Texture2DArray<float4> icons : register(t1);
SamplerState linearClamp : register(s0);
RWStructuredBuffer<uint> outputPixels : register(u0);

cbuffer Layout {
    float2 resolution;
    float scale;
    float slide;
    float2 pointer;
    float pitch;
    uint count;
    float topBar, attached, opened, hot;
    float lightCard, hovered, pressed, mic;
    float sound, brightness, soundDrag, brightnessDrag;
    float soundStretch, brightnessStretch, micPress, muted;
    float wifi, bluetooth, micAvailable, audioAvailable;
    float trayProgress, trayCenter, trayHeight, trayAnchor;
    // Hover, running, source extent in the atlas, normalized source origin.
    float4 items[128];
    float4 origins[128];
};

float3 background(float2 p) {
    return desktop.SampleLevel(linearClamp,p/resolution,0).rgb;
}

float luminance(float3 color) {
    return dot(color,float3(.2126,.7152,.0722));
}

// A filtered mip supplies the fine blur. Spread the taps over the larger
// lens footprint while keeping the attached strip clear of title-bar text.
float3 frosted(float2 uv,float spread,bool strip) {
    float lod=log2(spread*scale);
    float3 sum=0;
    [unroll] for (int y=-2;y<=2;y++) {
        [unroll] for (int x=-2;x<=2;x++) {
            float2 tap=uv+float2(x,y)*spread*scale;
            if (strip) tap.y=clamp(tap.y,4*scale,22*scale);
            float weight=exp(-.38*(x*x+y*y));
            sum+=weight*desktop.SampleLevel(linearClamp,tap/resolution,lod).rgb;
        }
    }
    return sum/7.87;
}

float3 glassColor(float2 pixel, float2 normal, float depth) {
    // Roll the outer 17 DIP of the surface into a lens. The sampling
    // direction reverses near the edge, folding detail back into the rim.
    float slope = 1-saturate(depth/lerp(17,9,topBar));
    float bend = slope*slope;
    float2 ray = normal*scale;
    bool card=topBar>0 && pixel.y>42*scale;
    float pressed=card ? 0 : attached;
    float2 uv = pixel-ray*(lerp(21,10-5*pressed,topBar)*bend+1.6*exp(-depth*.06));
    float2 dx = float2(1.65,0)*scale*(1-.45*bend);
    float2 dy = dx.yx;
    float3 c = background(uv)*4;
    c += 2*(background(uv+dx)+background(uv-dx)+background(uv+dy)+background(uv-dy));
    c += background(uv+dx+dy)+background(uv-dx-dy)+background(uv+dx-dy)+background(uv-dx+dy);
    c /= 16;
    float3 nearby = (background(pixel+dx*5)+background(pixel-dx*5)
                    +background(pixel+dy*5)+background(pixel-dy*5))*.25;
    float bright = smoothstep(.3,.94,luminance(nearby));
    float contrast = abs(luminance(c)-luminance(nearby));
    c = lerp(c,nearby,.08+.26*contrast);
    c.r += .32*bend*(background(uv-ray*.86).r-c.r);
    c.b += .32*bend*(background(uv+ray*.86).b-c.b);
    c = lerp(luminance(c).xxx,c,1.12);
    c = lerp(c,float3(.82,.89,1),.115-.07*bright);
    c *= 1-.105*bright;

    if (pressed>0) {
        float3 blurred=frosted(uv,10,true);
        blurred=lerp(blurred,luminance(blurred).xxx,.15);
        c=lerp(c,blurred*.78+.015,pressed);
    } else if (card) {
        float3 blurred=frosted(uv,6,false);
        c=lerp(blurred,c,.34*bend);
        // Keep one ink color across the card. Compress only the extremes
        // that would compete with it, preserving the underlying hues.
        float l=luminance(c);
        float3 onDark=c*(.84-.38*smoothstep(.22,.85,l))+.055;
        float3 onLight=1-(1-c)*(.83-.47*smoothstep(.18,.8,1-l));
        c=lerp(onDark,onLight,lightCard);
    }

    // Opposed softboxes, a grazing reflection and a local pointer glint.
    float2 delta = (pointer-pixel)/scale;
    float glint = exp(-dot(delta,delta)/7800);
    float facing = dot(normal,float2(-.52,-.854));
    float highlight = pow(saturate(facing),4)+.74*pow(saturate(-facing),6);
    float rim = exp(-depth*.98);
    float caustic = exp(-pow(abs(depth-4.1)*.52,2));
    float strength=1-.78*pressed;
    c *= 1-(.08+.15*luminance(c))*bend*strength;
    c += (.017+.062*highlight+.036*glint)*caustic*strength;
    float reflection=(.095+.34*highlight+.12*glint)*rim;
    reflection+=(.044*highlight+.036*glint)*bend;
    c=lerp(c,float3(.94,.97,1),reflection*strength);
    return c+glint*.018;
}

float4 iconAt(float2 uv, uint slot, float lod) {
    if (any(uv<0) || any(uv>1)) return 0;
    float2 coord = origins[slot].xy+uv*items[slot].zw;
    return icons.SampleLevel(linearClamp,float3(coord,slot),lod);
}

float3 drawItem(float3 color,float2 p,uint slot) {
    float hover = items[slot].x;
    float size = 48+10*hover;
    float2 uv = (p+float2(0,2+3.3*hover))/size+.5;
    float lod = max(0,log2(256*items[slot].z/(size*scale))-.26);
    float4 icon = iconAt(uv,slot,lod);
    float shadow = iconAt(uv-float2(0,.045),slot,lod+1.9).a;
    color *= 1-shadow*(.24+.12*hover);
    color = color*(1-icon.a)+icon.rgb;
    if (items[slot].y>0 && abs(p.x)<4 && abs(p.y-31)<4) {
        float dist = length(p-float2(0,31));
        float2 center = float2(22*scale+(slot+.5)*pitch,resolution.y*.5+(slide+31)*scale);
        float3 under = background(center-float2(0,7)*scale);
        float dotColor = luminance(under)>.65 ? .13 : 1;
        color = lerp(color,1-dotColor,.2*saturate(.5+(3.1-dist)*scale));
        color = lerp(color,dotColor,saturate(.5+(2.32-dist)*scale));
    }
    return color;
}

float roundedBox(float2 p,float2 halfSize,float radius) {
    float2 q=abs(p)-halfSize+radius;
    return length(max(q,0))+min(max(q.x,q.y),0)-radius;
}

float panelDistance(float2 p) {
    float w=resolution.x/scale;
    float gap=1-attached;
    float bar=roundedBox(p-float2(w*.5,20),float2(w*.5-8*gap,20-6*gap),14*gap);
    if (trayProgress>0) {
        float2 halfCard=lerp(float2(9,8),float2(132,trayHeight*.5),trayProgress);
        float2 center=float2(lerp(trayAnchor,trayCenter,trayProgress),20+28*trayProgress+halfCard.y);
        float tray=roundedBox(p-center,halfCard,min(halfCard.y,22));
        float bridge=max(.01,16*(1-smoothstep(.55,1,trayProgress)));
        float blend=saturate(.5+.5*(tray-bar)/bridge);
        return lerp(tray,bar,blend)-bridge*blend*(1-blend);
    }
    if (opened<=0) return bar;

    // A small lens stretches out of the button, then detaches as it expands.
    float2 extent=lerp(float2(9,8),float2(160,162),opened);
    float right=lerp(w-16-8*gap,w-10,opened);
    float y=20+opened*28+extent.y;
    float card=roundedBox(p-float2(right-extent.x,y),extent,min(extent.y,22));
    float neck=max(.01,16*(1-smoothstep(.55,1,opened)));
    float mixAmount=saturate(.5+.5*(card-bar)/neck);
    return lerp(card,bar,mixAmount)-neck*mixAmount*(1-mixAmount);
}

// One material pass. Internal surfaces borrow their parent's light and
// only bend the image in a narrow bevel or under the active thumb.
float3 inset(float3 base,float2 pixel,float2 local,float2 halfSize,float radius,float key) {
    float hover=hovered==key ? 1 : 0;
    float down=pressed==key ? 1 : 0;
    float d=roundedBox(local,halfSize+hover*.55-down*1.35,radius);
    if (d>2) return base;
    float2 dir=local/max(1,length(local));
    float bevel=exp(-abs(d)*.7);
    float3 reflected=background(pixel-dir*bevel*scale*3);
    float3 c=lerp(base,reflected,bevel*.12);
    c=lerp(c,1-lightCard,.095+hover*.056+down*.055);
    c+=bevel*(.036-.10*local.y/halfSize.y);
    return lerp(base,c,saturate(.5-d*scale));
}

float3 thumb(float3 base,float2 p,float2 extent,float active,float3 fill,float3 empty) {
    float d=roundedBox(p,extent,extent.y);
    if (d>4) return base;
    float edge=exp(-abs(d)*.88);
    float2 uv=p/extent;
    float3 lens=lerp(fill,empty,smoothstep(-.26,.26,uv.x*(1-.82*edge)));
    lens=lerp(lens,1,.28)+.32*edge-.14*uv.y;
    float3 c=lerp(float3(.97,.98,1),lens,active);
    base*=1-.24*exp(-abs(d-1.3)*.65);
    return lerp(base,c,saturate(.5-d*scale));
}

float3 controls(float3 c,float2 pixel,float2 p) {
    float ink=1-lightCard;
    float3 accent=lerp(float3(.22,.71,1),float3(.025,.36,.91),lightCard);
    if (p.y<108) {
        bool right=p.x>=160;
        float2 local=p-float2(right?235:85,74);
        c=inset(c,pixel,local,float2(71,28),17,right?2:1);
        float enabled=right?bluetooth:wifi;
        float disk=saturate(.5+(17-length(local+float2(45,0)))*scale);
        c=lerp(c,lerp(lerp(c,ink,.12),float3(.02,.42,.98),enabled),disk);
    } else if (p.y<202) {
        bool sun=p.y>158;
        float value=sun ? brightness:sound;
        if (value<0 || (!sun && audioAvailable==0)) return c;
        float2 q=p-float2(160,sun?180:136);
        float active=sun?brightnessDrag:soundDrag;
        float stretch=sun?brightnessStretch:soundStretch;
        c=inset(c,pixel,q,float2(146,19),18,sun?4:3);
        float3 fill=lerp(accent,ink,!sun && muted>0?.5:0);
        float3 empty=lerp(c,ink,.19);
        float x=54+value*198;
        float track=roundedBox(q-float2(-7,0),float2(99,3+active),3);
        c=lerp(c,p.x<x ? fill:empty,saturate(.5-track*scale));
        c=thumb(c,float2(p.x-x,q.y),float2(9+active*4+stretch,8+active*2),active,fill,empty);
    } else if (p.y<242 && micAvailable>0) {
        float2 q=p-float2(278,222);
        float3 off=lerp(c,ink,.28);
        float3 on=float3(.10,.74,.43);
        float track=roundedBox(q,float2(21,11),11);
        c=lerp(c,lerp(off,on,mic),saturate(.5-track*scale));
        c=thumb(c,q-float2(20*mic-10,0),float2(10+4*micPress,9+micPress),micPress,on,off);
    } else if (p.y>=242 && p.y<284) {
        c=inset(c,pixel,p-float2(160,263),float2(146,18),16,6);
    } else if (p.y>=284) {
        float offset=clamp(round((p.x-160)/56),-1,1);
        c=inset(c,pixel,p-float2(160+offset*56,301),float2(23,16),16,8+offset);
    }
    return c;
}

[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy>=resolution)) return;
    float2 pixel = id.xy+.5;
    float2 p = (pixel-resolution*.5)/scale-float2(0,slide);
    float2 q = abs(p)-float2(resolution.x*.5/scale-42,6);
    float2 corner = max(q,0);
    float radius = length(corner);
    float d = radius+min(max(q.x,q.y),0)-32;
    float2 normal = radius>.001 ? sign(p)*corner/radius : float2(0,sign(p.y));
    if (topBar>0) {
        float2 pos=pixel/scale;
        d=panelDistance(pos);
        float2 gradient=float2(panelDistance(pos+float2(.35,0))-d,
                               panelDistance(pos+float2(0,.35))-d);
        normal=gradient/max(length(gradient),.001);
    }
    float coverage = saturate(.5-d*scale);
    float shadow = (.26+.09*normal.y)*exp(-max(0,d)*.29)*(1-smoothstep(6,10,d));
    shadow*=1-attached*(1-step(42,pixel.y/scale));
    float3 color = 0;
    if (coverage>0) {
        color = glassColor(pixel,normal,max(0,-d));
        if (topBar>0) {
            float2 pos=pixel/scale;
            float2 offset=pos-float2(resolution.x/scale-24-8*(1-attached),20);
            float button=1-smoothstep(0,1,roundedBox(offset,float2(15,11),10));
            color=lerp(color,1-color,button*hot*.14);
            if (trayProgress==0 && opened>.9 && pos.y>42) {
                float2 origin=float2(resolution.x/scale-330,48);
                origin+=float2(151,-336)*(1-opened);
                color=lerp(color,controls(color,pixel,pos-origin),smoothstep(.9,1,opened));
            }
        } else if (count>0) {
            uint slot = min(count-1,(uint)max(0,floor((pixel.x-22*scale)/pitch)));
            float x = (pixel.x-22*scale-(slot+.5)*pitch)/scale;
            color = drawItem(color,float2(x,p.y),slot);
        } else {
            float crossDist = max(min(abs(p.x),abs(p.y))-1.25,max(abs(p.x),abs(p.y))-10);
            color = lerp(color,1,saturate(.5-crossDist*scale));
        }
    }
    uint alpha = round(255*lerp(shadow,1,coverage));
    uint3 rgb = round(saturate(color)*255*coverage);
    outputPixels[id.y*(uint)resolution.x+id.x]=(alpha<<24)|(rgb.r<<16)|(rgb.g<<8)|rgb.b;
}
)";
