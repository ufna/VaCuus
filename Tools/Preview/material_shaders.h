// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
#pragma once
#include <string_view>

// Known stand-ins only. A catalog selects a preset, never supplies executable GLSL.
// "uv" is the brush UV. "panel" stays continuous even across sliced or repeated cells.
namespace MaterialShaders
{
constexpr int Mode(std::string_view value)
{
    constexpr std::string_view names[]{"missing","gradient","box","glass","plasma","holo","frost","shield","loot","liquid","prism"};
    for (int i=0; i<int(sizeof(names)/sizeof(*names)); i++) if (names[i]==value) return i;
    return 0;
}

constexpr auto Vertex = R"GL(#version 330
layout(location=0) in vec2 position;
layout(location=1) in vec4 color;
layout(location=2) in vec2 texcoord;
uniform bool layer;
uniform mat4 transform;
uniform vec2 translation;
uniform vec4 box;
out vec4 vertex;
out vec2 uv;
out vec2 panel;
void main() {
    if (layer) {
        vec2 corner=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
        gl_Position=vec4(corner*2.-1.,0.,1.);
        uv=panel=corner;
        vertex=vec4(1.);
        return;
    }
    gl_Position=transform*vec4(position+translation,0.,1.);
    uv=texcoord;
    panel=box.z>0. ? (position-box.xy)/box.zw : uv;
    vertex=color;
}
)GL";

constexpr auto Pixel = R"GL(#version 330
in vec4 vertex;
in vec2 uv;
in vec2 panel;
uniform int effect;
uniform bool layer;
uniform vec4 box;
uniform vec4 tint;
uniform float time;
uniform float power;
out vec4 result;

float band(float x, float sharpness) { return exp(-abs(x)*sharpness); }
float hash(vec2 p) { return fract(dot(p,vec2(.3183099,.3678794))); }

void main() {
    vec2 p=uv*2.-1.;
    float r=length(p);
    float aa=max(.002,max(fwidth(p.x),fwidth(p.y)));
    float t=time;
    float v=clamp(power,0.,1.);
    vec3 dye=tint.rgb;
    float a=1.;
    vec3 rgb=dye*(.37+.65*v)*(.64+.36*panel.x)+.16*panel.y;
    if (effect==0) {
        rgb=mix(vec3(.23,.04,.16),vec3(.92,.11,.5),step(.5,fract((gl_FragCoord.x+gl_FragCoord.y)/14.)));
    } else if (effect==2) {
        // Match M_VaCuusDemo_RoundedBox's 12% UV-space edge and continuous fill.
        float width=max(fwidth(r),.00001);
        float outer=clamp(.5+(1.-r)/width,0.,1.);
        float inner=clamp(.5+(.76-r)/width,0.,1.);
        float ring=outer-inner;
        vec3 fill=mix(dye,vec3(.8,.48,.91),panel.x);
        a=inner*.85+ring;
        rgb=(fill*inner*.85+vec3(1.,.92,.58)*ring)/max(a,.0001);
    } else if (effect==3) {
        rgb=mix(vec3(.085,.18,.27),vec3(.22,.37,.45),panel.y);
        a=.72;
    } else if (effect==4) {
        float angle=atan(p.y,p.x+.00001);
        float arc=6.*angle+12.*r-2.7*t;
        float noise=.05*sin(arc+.5*sin(p.x*9.+t))+.021*sin(31.*p.y+4.*t);
        float edge=r-.56-.09*v+noise;
        float beam=band(sin(arc*.5+noise*5.),9.);
        float core=exp(-r*r*22.);
        float rim=band(edge,27.);
        float body=1.-smoothstep(-.02,.04,edge);
        float halo=band(edge,6.);
        rgb=dye*(.6+v)*(rim+body*(.18+beam)+halo*.6)+vec3(.07,.01,.28)+core*1.6+rim*rim*.69;
        a=body+halo*1.5;
    } else if (effect==5) {
        p.y+=.1+.04*sin(t*1.7);
        float theta=t*.63;
        float span=1.-abs(p.y)/.6;
        float edge=abs(p.x)-span*.57*max(abs(sin(theta)),abs(cos(theta)));
        float facet=p.x-.28*span*sin(2.*theta);
        float body=1.-smoothstep(-aa,aa,edge);
        float stepLight=.74+.26*sin(p.y*218.+t*9.);
        float crosshair=min(abs(facet),abs(p.y-.095+.15*abs(facet)));
        float rings=length(vec2(p.x,(p.y-.78)*5.));
        float lines=band(edge,51.)+band(crosshair,94.)*body+band(rings-.55,51.)+band(rings-.42,45.);
        float lit=body*(.4+.22*sign(facet)*sin(2.*theta)-.22*p.y+band(p.y-.52*sin(1.6*t),24.));
        rgb=dye*(.45+v)*(.25+stepLight*(lines+lit))+.63*lines;
        a=lines+lit*.45+body*.48+exp(-r*r*4.)*.23;
    } else if (effect==6) {
        vec2 st=p*5.2;
        float first=10., second=10., facet=0.;
        for(int j=-1;j<=1;j++) for(int i=-1;i<=1;i++) {
            vec2 cell=vec2(i,j);
            vec2 h=fract((floor(st)+cell)*vec2(.3183,.3679));
            h=fract((h+dot(h,h.yx+19.19))*37.17);
            vec2 d=cell+.15+.7*h-fract(st);
            float dst=dot(d,d);
            second=min(second,max(first,dst));
            facet=dst<first?h.x:facet;
            first=min(first,dst);
        }
        float veins=band(second-first,21.);
        float front=r+.08*facet+.067*sin(13.*p.x+7.*p.y)-(.82-.68*v+.055*sin(1.8*t));
        rgb=dye*(.23+facet*.55+veins)+.6*band(front,17.)+.36*veins;
        a=smoothstep(-.12,.06,front)*(1.-smoothstep(.8,.92,r))*(.47+facet*.5+veins);
    } else if (effect==7) {
        float sphere=sqrt(max(0.,1.-r*r/(.76*.76)));
        vec2 q=p*(7.2-sphere*2.2)+vec2(.08,-.11)*t;
        vec2 grid=vec2(1.,1.73205);
        vec2 x=(fract(q/grid)-.5)*grid, y=(fract(q/grid+.5)-.5)*grid;
        vec2 cell=abs(dot(x,x)<dot(y,y)?x:y);
        float f=.5-max(cell.x,dot(cell,vec2(.5,.866)));
        float lines=1.-smoothstep(.012,.024+aa*3.,abs(f));
        float shock=band(length(p+vec2(.18,.21))-1.6*fract(t*.45),18.);
        float rim=band(r-.76,42.);
        rgb=dye*(.55+v)*(.45+.34*lines+.8*rim+shock)+.3*rim+.58*shock;
        a=(1.-smoothstep(.76-aa,.76+aa,r))*(.22+.56*lines+shock+.25*(1.-sphere))+rim;
    } else if (effect==8) {
        vec2 q=abs(p);
        float d=max(max(q.x,q.y)-.7,(q.x+q.y-1.19)*.707);
        float edge=min(abs(d),abs(d+.064));
        float flash=band(p.x+p.y*.66-1.45*sin(t*1.32),17.);
        vec2 spark=(p+vec2(0.,t*.3))*6.;
        float glint=band(length(fract(spark)-.5),12.)*step(.5,hash(floor(spark)));
        float glow=band(edge,56.)+band(edge,11.)*(.46+.2*sin(t*3.+q.y*24.)+flash)+glint*3.;
        rgb=dye*(.38+v)*(.42+glow)+glow*glow*.21;
        a=(.14+glow)*(1.-smoothstep(.12,.25,d));
    } else if (effect==9) {
        float wave=(sin(7.*p.x+t*2.7)+.6*sin(13.*p.x-t*3.9))*.046;
        float depth=p.y-wave-(.5-v)*1.62;
        float fill=smoothstep(-aa,aa,depth), rear=smoothstep(-aa,aa,depth+wave*1.7+.05);
        vec2 q=(p+vec2(0.,t*.19))*7.;
        q.y+=7.*fract(floor(q.x)*.3347);
        float bubble=band(length(fract(q)-.5)-.08,48.)*step(.52,hash(floor(q)));
        float rim=band(r-.75,45.);
        rgb=dye*(.13+.32*rear+fill*(.61-.35*p.y+.4*bubble)+.68*rim)+rim*.49+.58*band(depth,82.);
        a=(1.-smoothstep(.75-aa,.75+aa,r))*(.19+.52*rear+fill*.4+band(depth,82.))+rim;
    } else if(effect==10) {
        vec2 q=layer ? (gl_FragCoord.xy-box.xy)/box.zw : uv;
        if(layer) q.y=1.-q.y;
        rgb=mix(vec3(1.),.27+dye*(.54+.46*cos(q.x*5.8+q.y*2.8-t+vec3(0.,2.1,4.2))),v);
    }
    a=layer ? 1. : clamp(a,0.,1.)*tint.a;
    result=vertex*vec4(clamp(rgb,0.,1.)*a,a);
}
)GL";
}
