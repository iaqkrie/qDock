Texture2D<float4> desktop : register(t0);
Texture2DArray<float4> icons : register(t1);
Texture2D<float4> content : register(t2);
SamplerState linearClamp : register(s0);
RWStructuredBuffer<uint> outputPixels : register(u0);

cbuffer Layout {
    float2 resolution;
    float scale;
    float slide;
    float2 pointer;
    float pitch;
    uint count;
    float topBar, matte, opened, hot;
    float lightCard, hovered, pressed, mic;
    float sound, brightness, soundDrag, brightnessDrag;
    float soundStretch, brightnessStretch, micPress, muted;
    float wifi, bluetooth, micAvailable, audioAvailable;
    float trayProgress, trayCenter, trayHeight, trayAnchor;
    float calendar, clockHot, micMotion, trackWidth;
    float4 panel, lens, wake;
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

// Sample the strip independently of the size and mip chain of the popup.
float3 stripTap(float2 pixel) {
    pixel.y=clamp(pixel.y,.5,floor(28*scale+.5)-.5);
    return background(pixel);
}

// The glass has a clear rolled perimeter and a shallow concave inner face.
// Fold the reflected environment back through the bevel, independently of text diffusion.
float3 panelGlass(float2 pixel,float2 n,float depth) {
    float growth=saturate(max(opened,trayProgress));
    float2 halfPanel=trayProgress>0 ? float2(132,trayHeight*.5):float2(160,162);
    float2 radius=halfPanel*panel.zw;
    float2 center=panel.xy+radius;
    float2 local=pixel/scale-center;
    float2 st=local/max(radius,1);
    float2 light=clamp((pointer/scale-center)/max(radius,1),-1.6,1.6);
    float thickness=min(lerp(5,22,growth),min(radius.x,radius.y)*.65);
    float t=saturate(1-depth/max(1,thickness));
    float bevel=t*t;
    float lip=exp(-depth*.25);
    float2 ray=n*scale;
    float2 uv=pixel-scale*(local*.056+light*1.1)-ray*thickness*(1.92*bevel-.51*lip);
    float2 coord=uv/resolution;
    float lod=log2(scale);
    float3 spread=desktop.SampleLevel(linearClamp,coord,lod+4.15).rgb;
    float3 nearColor=desktop.SampleLevel(linearClamp,coord,lod+1.65).rgb;
    float3 fine=background(uv);
    // Preserve continuous colour and diffuse fine strokes independently of the rim.
    float3 mid=desktop.SampleLevel(linearClamp,coord,lod+2.94).rgb;
    float detail=abs(luminance(nearColor-mid));
    float3 c=lerp(mid,spread,.33*growth)+(nearColor-mid)*(.55/(1+40*detail));
    float3 side=desktop.SampleLevel(linearClamp,(pixel+ray*(7+11*t))/resolution,lod+1.4).rgb;
    float3 refracted=lerp(nearColor,fine,.31-.23*detail);
    refracted.r=lerp(refracted.r,desktop.SampleLevel(linearClamp,(uv-ray*1.35)/resolution,lod+1).r,.34);
    refracted.b=lerp(refracted.b,desktop.SampleLevel(linearClamp,(uv+ray*1.35)/resolution,lod+1).b,.34);
    float3 rail=lerp(refracted,side,saturate(lip*.92));
    float l=luminance(c);
    // Keep contrast for a single ink colour across each surface.
    float3 dark=c*(1.-.56*smoothstep(.21,.96,l))+.012;
    float3 bright=1-(1-c)*(.98-.57*smoothstep(.18,.93,1-l));
    c=lerp(dark,bright,lightCard);
    c=lerp(c,rail,saturate(.92*bevel+.18*t));
    c=lerp(luminance(c).xxx,c,1.16);
    float2 delta=(pointer-pixel)/scale;
    float glow=exp(-dot(delta,delta)/5700);
    float2 sun=normalize(float2(-.64,-.83)+light*.23);
    float angle=dot(n,sun);
    float key=pow(saturate(angle),5)+.84*pow(saturate(-angle),8);
    float band=st.x*.74+st.y*.43-light.x*.13-light.y*.06;
    float wash=exp(-pow(abs(band+.67)*3.3,2))+.48*exp(-pow(abs(band-.94)*5,2));
    float rim=exp(-depth*1.6);
    float inner=exp(-pow(abs(depth-2.1)*.84,2));
    float caustic=exp(-pow(abs(depth-5.8)*.39,2));
    float shine=.018*wash+.016*glow+(.022+.14*key)*bevel;
    shine+=(.29+.78*key+.50*wash+.23*glow)*rim;
    shine+=caustic*(.012+.117*key+.048*wash);
    c*=1-(.07+.14*l)*bevel-(.11+.08*l)*inner*(1-.65*key);
    c+=float3(.013,.019,.027)*(1-l)+(.024+.05*wash)*lip;
    return lerp(c,1,saturate(shine));
}

float3 glassColor(float2 pixel,float2 normal,float depth,bool strip) {
    if(topBar>0 && !strip) return panelGlass(pixel,normal,depth);
    float thickness=strip ? 9.5 : 16;
    float t=saturate(1-depth/thickness);
    float bend=t*t*(1.55-.55*t);
    float2 ray=normal*scale;
    float2 uv=pixel-ray*bend*thickness*(strip?1.26:1.28);
    float2 dx=float2(1,0)*scale,dy=dx.yx;
    float3 c,ambient;
    float detail;
    if (strip) {
        c=stripTap(uv);
        float3 scatter=c*2;
        [unroll] for(int i=1;i<=5;i++) {
            float2 u=float2(1.65*i,1.36*(6-i))*scale;
            scatter+=stripTap(uv+u)+stripTap(uv-u)+stripTap(uv+u*float2(1,-1))+stripTap(uv-u*float2(1,-1));
        }
        ambient=scatter/22;
        detail=saturate(3*abs(luminance(c-ambient)));
        c=lerp(c,ambient,saturate(.11+matte*(.79+.16*detail)));
        c*=1-matte*.235;
    } else {
        float3 a=background(uv-7*dx), b=background(uv+7*dx);
        float3 e=background(uv-7*dy), f=background(uv+7*dy);
        ambient=(a+b+e+f)*.25;
        detail=saturate(1.65*(abs(luminance(a-b))+abs(luminance(e-f))));
        c=(4*background(uv)+background(uv+dx)+background(uv-dx)+background(uv+dy)+background(uv-dy))*.125;
        c=lerp(c,ambient,.08+.26*detail);
        c*=1-.09*smoothstep(.45,1,luminance(c));
        float fringeLod=0;
        c.r+=.18*bend*(desktop.SampleLevel(linearClamp,(uv-.8*ray)/resolution,fringeLod).r-c.r);
        c.b+=.18*bend*(desktop.SampleLevel(linearClamp,(uv+.8*ray)/resolution,fringeLod).b-c.b);
    }
    float lightness=luminance(ambient);
    c=lerp(luminance(c).xxx,c,strip?1.03:1.13);
    c+=float3(.025,.034,.045)*(1-lightness)*(strip?.42:1);
    float2 delta=(pointer-pixel)/scale;
    float glow=exp(-dot(delta,delta)/(strip?3400:8700));
    float spec=dot(normal,float2(-.49,-.872));
    float key=pow(saturate(spec),5)+.78*pow(saturate(-spec),8);
    float facing=saturate(dot(normal,delta)/max(1,length(delta)));
    float rim=exp(-depth*1.32);
    float focus=exp(-pow(abs(depth-thickness*.235)*5.8/thickness,2));
    float strength=strip?.81:1;
    c*=1-strength*(.085+.21*lightness)*bend;
    c+=strength*(.016+.088*key+.049*glow)*focus;
    float reflection=(.18+.65*key+.24*glow)*rim+(.064*key+.16*glow*facing)*bend;
    if(strip) {
        float shimmer=sin(pixel.x/(scale*102)+.14*sin(pointer.x/(scale*145)));
        reflection+=rim*(.12+.09*shimmer)+.046*focus;
        c*=1-.17*exp(-abs(depth-1.6)*1.5);
    }
    return lerp(c,float3(.97,.985,1),saturate(strength*reflection))+glow*.014*strength;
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

// One material pass. Internal surfaces borrow their parent's light and
// only bend the image in a narrow bevel or under the active thumb.
float3 inset(float3 base,float2 pixel,float2 local,float2 halfSize,float radius,float key) {
    float hover=hovered==key ? 1 : 0;
    float down=pressed==key ? 1 : 0;
    float d=roundedBox(local,halfSize+hover*.55-down*1.35,radius);
    if (d>2) return base;
    float2 dir=local/max(1,length(local));
    float bevel=exp(-abs(d)*.7);
    float3 reflected=desktop.SampleLevel(linearClamp,(pixel-dir*bevel*scale*3)/resolution,log2(scale)+1.85).rgb;
    float3 c=lerp(base,reflected,bevel*.075);
    c=lerp(c,1-lightCard,.095+hover*.056+down*.055);
    c+=bevel*(.036-.10*local.y/halfSize.y);
    return lerp(base,c,saturate(.5-d*scale));
}

// The small controls use the same bend and specular response as the tray lens.
// Re-evaluate the coloured rail at the refracted point instead of magnifying a bitmap.
float3 railColor(float3 base,float2 q,float2 extent,float fillX,float3 fill,float3 empty) {
    float edge=roundedBox(q,extent,extent.y);
    float cap=length(float2(q.x-fillX+extent.y,q.y))-extent.y;
    float3 rail=lerp(empty,fill,q.x<fillX-extent.y ? 1:saturate(.5-cap*scale));
    rail*=1-.065*exp(-abs(edge+1.3));
    return lerp(base,rail,saturate(.5-edge*scale));
}
// The front follows the value. The rear stretches and narrows as it catches up.
float thumbDistance(float2 v,float2 extent,float lag) {
    float side=clamp(v.x/extent.x,-1,1)*lag;
    v.x/=(1+.32*abs(lag)-.18*side);
    v.y*=1+.19*abs(lag)-.14*side;
    return roundedBox(v,extent,extent.y);
}
float3 thumb(float3 base,float2 pixel,float2 q,float x,float grip,float velocity,
             bool toggle,float3 fill,float3 empty) {
    float speed=abs(velocity);
    float active=saturate(grip+.86*speed);
    float2 rail=toggle ? float2(26,13-1.6*active) : float2(trackWidth*.5+9,4+.75*active);
    float split=toggle ? 100 : x+active*.8;
    float3 flat=railColor(base,q,rail,split,fill,empty);
    float2 light=clamp((pointer-pixel)/scale+q-float2(x,0),-20,20);
    float2 v=q-float2(x-velocity*1.6,grip*(light.y*.14-1.1));
    float2 extent=toggle ? float2(11.5,10.8):float2(13.5,9.);
    extent+=active*(toggle ? float2(5.2,5.2):float2(5.8,5.7));
    float d=thumbDistance(v,extent,velocity);
    if(d>8) return flat;
    float2 grad=float2(thumbDistance(v+float2(.18,0),extent,velocity),
                       thumbDistance(v+float2(0,.18),extent,velocity))-d;
    float2 n=grad/max(.001,length(grad));
    d*=.18/max(.08,length(grad));
    float edge=exp(-abs(d)*.39);
    float rim=exp(-abs(d)*1.3);
    float2 t=v/extent;
    float r2=saturate(dot(t,t));
    // Convex center magnifies the value boundary. Light folds back at the rim.
    float2 bend=v*(.37-.27*r2)+n*(3.3*edge)+float2(velocity*1.5,0)+light*.045;
    float3 behind=desktop.SampleLevel(linearClamp,(pixel-bend*scale)/resolution,log2(scale)+1.2).rgb;
    float3 backing=lerp(base,behind,.10+.28*edge);
    float3 glass=railColor(backing,q-bend,rail,split,fill,empty);
    float3 reflection=railColor(behind,q+n*6,rail,split,fill,empty);
    glass=lerp(glass,reflection,edge*.76);
    float facing=dot(n,normalize(float2(-.52,-.85)+light*.020+float2(.27*velocity,0)));
    float spec=pow(saturate(facing),4)+.88*pow(saturate(-facing),6);
    float2 offset=v-light*.57;
    float glow=exp(-dot(offset,offset)*.007);
    float arc=exp(-abs(d+3)*.84);
    float shine=.032+.072*glow+(.12+.25*spec)*arc*spec+rim*(.37+.95*spec+.24*glow);
    glass=lerp(glass*(1-edge*(.49-.24*spec)),1,saturate(shine));
    float3 rest=float3(.988,.993,1)-.045*(t.y+1)*edge;
    float3 c=lerp(rest,glass,active);
    flat*=1-(.24+.12*active)*exp(-abs(d-1.3)*.52)*saturate(.82+.49*n.y);
    return lerp(flat,c,smoothstep(-.74,.74,-d*scale));
}

float3 controls(float3 c,float2 pixel,float2 p) {
    float ink=1-lightCard;
    float3 accent=lerp(float3(.14,.66,1),float3(.015,.39,.98),lightCard);
    if(p.y<43) {
        c=inset(c,pixel,p-float2(287.5,24),float2(15,15),15,10);
    }else if(p.y<108) {
        bool right=p.x>=160;
        float2 local=p-float2(right?235:85,74);
        float enabled=right?bluetooth:wifi;
        float key=right?2:1;
        c=inset(c,pixel,local,float2(71,28),26,key);
        float2 v=local+float2(45,0);
        float halo=exp(-dot(v,v)/1750);
        c=lerp(c,accent,.19*enabled*halo);
        float radius=18+(hovered==key?1:0)-(pressed==key?2:0);
        float d=length(v)-radius;
        float3 disk=lerp(lerp(c,ink,.12),float3(.015,.41,.985),enabled);
        disk+=.11*exp(-abs(d)*1.1)-v.y*.002;
        c=lerp(c,disk,saturate(.5-d*scale));
    }else if(p.y<201) {
        bool sun=p.y>=158;
        float value=sun ? brightness:sound;
        float2 q=p-float2(158,sun?180:136);
        if(value<0 || (!sun && audioAvailable==0))
            return inset(c,pixel,q+float2(-2,0),float2(144,18),18,sun?4:3);
        float active=sun?brightnessDrag:soundDrag;
        float speed=sun?brightnessStretch:soundStretch;
        float3 fill=lerp(accent,ink,!sun && muted>0?.55:0);
        float3 empty=lerp(c,ink,.22);
        return thumb(c,pixel,q,(value-.5)*trackWidth,active,speed,false,fill,empty);
    }else if(p.y<243 && micAvailable>0){
        float3 track=lerp(lerp(c,ink,.23),float3(.05,.76,.35),saturate(mic));
        return thumb(c,pixel,p-float2(274,222),24*mic-12,micPress,micMotion,true,track,track);
    }else if(p.y>=243 && p.y<284){
        c=inset(c,pixel,p-float2(160,263),float2(144,18),18,6);
    }else if(p.y>=284){
        float offset=clamp(round((p.x-160)/56),-1,1);
        c=inset(c,pixel,p-float2(160+offset*56,301),float2(19,16),16,8+offset);
    }
    return c;
}

// Stretch along the direction of travel while compressing across it.
// The trailing spring retains the direction briefly after a stop.
float dropDistance(float2 v,float2 axis,float stretch,float z,float press) {
    float2 q=v;
    q.x/=1+.17*press;
    q.y*=1+.17*press;
    float along=dot(q,axis);
    q=q*stretch+axis*along*(1/stretch-stretch);
    float size=lerp(9,calendar>0 ? 15.5:18,z)*(1+.036*press);
    return roundedBox(q,size.xx,size*(calendar>0 ? 1.:.79));
}

float4 overlay(float2 local,float level) {
    float2 size=trayProgress>0 ? float2(264,224) : float2(320,324);
    return content.SampleLevel(linearClamp,local/size,level);
}

float3 popupColor(float3 base,float2 pixel,float2 local,float opacity) {
    bool tray=trayProgress>0;
    float lod=log2((tray || calendar>0 ? max(2.,scale)/scale:1.)/min(panel.z,panel.w));
    if(!tray && calendar==0) base=lerp(base,controls(base,pixel,local),opacity);
    float4 label=overlay(local,lod);
    float3 c=base*(1-label.a*opacity)+label.rgb*opacity;
    float z=saturate(lens.z)*opacity;
    if((!tray && calendar==0) || z<.002) return c;
    float lag=length(wake.xy);
    float2 axis=lag>.001 ? wake.xy/lag : float2(1,0);
    float stretch=1+.49*lag/(lag+14);
    float press=lens.w;
    float2 v=local-lens.xy+axis*min(5.,lag*.17);
    if(any(abs(v)>39)) return c;
    float d=dropDistance(v,axis,stretch,z,press);
    if(d>7) return c;
    float2 gradient=float2(dropDistance(v+float2(.18,0),axis,stretch,z,press),
                           dropDistance(v+float2(0,.18),axis,stretch,z,press))-d;
    float slope=max(.05,length(gradient)/.18);
    float2 n=gradient/(.18*slope);
    d/=slope;
    float coverage=smoothstep(-.8,.8,-d*scale)*z;
    float bevel=exp(-abs(d)*.46);
    float rim=exp(-abs(d)*1.45);
    float2 light=clamp(wake.zw,-24.,24.);
    float2 refractOffset=(v*(.12+.052*press)+n*(3.25*bevel)+light*.023)*z;
    float4 enlarged=overlay(local-refractOffset,lod-.22);
    float3 under=lerp(base,background(pixel-refractOffset*scale),.10+.16*bevel);
    if(calendar>0) under=lerp(under,1-lightCard,.105);
    float3 drop=under*(1-enlarged.a)+enlarged.rgb;
    float2 sun=normalize(float2(-.52,-.85)+light*.018);
    float align=dot(n,sun);
    float spec=pow(saturate(align),5)+.8*pow(saturate(-align),7);
    float2 delta=v-light*.63;
    float glow=exp(-dot(delta,delta)*.004);
    float shine=.022+glow*(.082+.13*press)+bevel*.13*spec+rim*(.24+.88*spec);
    drop*=1-bevel*(.31-.20*spec);
    drop=lerp(drop,1,saturate(shine));
    c*=1-z*(.14+.09*luminance(c))*exp(-abs(d-1.6)*.62);
    return lerp(c,drop,coverage);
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
    float2 local=0;
    float growth=1;
    if (topBar>0) {
        float2 pos=pixel/scale;
        // The fixed strip never shares geometry with either popup.
        if (id.y < floor(28*scale+.5)) {
            float3 strip=glassColor(pixel,float2(0,1),28-pos.y,true);
            float2 offset=pos-float2(resolution.x/scale-24,14);
            float button=1-smoothstep(0,1,roundedBox(offset,float2(15,11),10));
            strip=lerp(strip,1-strip,button*hot*.14);
            float clock=roundedBox(pos-float2(resolution.x/scale*.5,14),float2(30,11),11);
            strip=lerp(strip,1-strip,clockHot*.17*saturate(.5-clock*scale));
            uint3 rgb=round(saturate(strip)*255);
            outputPixels[id.y*(uint)resolution.x+id.x]=0xff000000|(rgb.r<<16)|(rgb.g<<8)|rgb.b;
            return;
        }
        growth=max(opened,trayProgress);
        uint index=id.y*(uint)resolution.x+id.x;
        if(growth<=0) {outputPixels[index]=0;return;}
        local=(pos-panel.xy)/panel.zw;
        float2 size=trayProgress>0 ? float2(264,trayHeight) : float2(320,324);
        float2 halfExtent=size*.5*panel.zw;
        float2 rel=pos-panel.xy-halfExtent;
        float r=min(min(halfExtent.x,halfExtent.y),lerp(54,trayProgress>0?28:32,smoothstep(.38,1,growth)));
        float2 edge=abs(rel)-halfExtent+r;
        float2 outward=max(0,edge);
        float dist=length(outward);
        d=dist+min(max(edge.x,edge.y),0)-r;
        normal=dist>.001 ? sign(rel)*outward/dist :
            (edge.x>edge.y ? float2(sign(rel.x),0) : float2(0,sign(rel.y)));
        // Blend the expanding glass with a bead anchored under the invoking button.
        // Pull the bead back through the fixed strip as the sheet separates.
        if(growth<1 && pos.y<80) {
            float anchor=trayProgress>0 ? trayAnchor : (calendar>0 ? resolution.x/(2*scale):resolution.x/scale-24);
            float detach=smoothstep(.68,.975,growth);
            float bead=8+18*sin(growth*3.141593);
            float2 v=pos-float2(anchor,28-bead*.52-22*detach);
            // The right-hand button sits over the rounded corner rather than the center.
            if(trayProgress==0 && calendar==0) v.x+=min(v.y*.5,19)*(1-detach);
            float bridge=length(v)-bead;
            float k=lerp(19,5,detach);
            float blend=saturate(.5+.5*(d-bridge)/k);
            d=lerp(d,bridge,blend)-k*blend*(1-blend);
            float2 gradient=lerp(normal,v/max(.001,length(v)),blend);
            normal=gradient/max(.001,length(gradient));
        }
        if(trayProgress>=.98 && local.y>trayHeight+5 && local.y<trayHeight+40 && local.x>=0 && local.x<264) {
            float4 tip=overlay(float2(local.x,184+local.y-trayHeight),log2(max(scale,2.)/scale));
            if(tip.a>0){
                uint4 t=round(saturate(tip)*255);
                outputPixels[index]=(t.a<<24)|(t.r<<16)|(t.g<<8)|t.b;
                return;
            }
        }
        if(d>18){outputPixels[index]=0;return;}
    }
    float visibility=smoothstep(0,.095,growth);
    float coverage=saturate(.5-d*scale);
    float shadow=0;
    if(coverage<1) {
        float lum=luminance(background(pixel));
        float distance=max(0,d);
        float reach=topBar>0?18:10;
        shadow=(.21+.18*lum+.10*normal.y)*exp(-distance*(topBar>0?.19:.29))*(1-smoothstep(reach*.55,reach,d));
    }
    float3 color=0;
    if(coverage>0) {
        color=glassColor(pixel,normal,max(0,-d),false);
        if(topBar>0) {
            color=popupColor(color,pixel,local,smoothstep(.43,.88,growth));
        } else if (count>0) {
            uint slot = min(count-1,(uint)max(0,floor((pixel.x-22*scale)/pitch)));
            float x = (pixel.x-22*scale-(slot+.5)*pitch)/scale;
            color = drawItem(color,float2(x,p.y),slot);
        } else {
            float crossDist = max(min(abs(p.x),abs(p.y))-1.25,max(abs(p.x),abs(p.y))-10);
            color = lerp(color,1,saturate(.5-crossDist*scale));
        }
    }
    uint alpha = round(255*lerp(shadow,1,coverage)*visibility);
    uint3 rgb = round(saturate(color)*255*coverage*visibility);
    outputPixels[id.y*(uint)resolution.x+id.x]=(alpha<<24)|(rgb.r<<16)|(rgb.g<<8)|rgb.b;
}
