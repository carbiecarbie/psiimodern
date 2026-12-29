// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/battle_view.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
namespace {
// Shared pieces of shader source. Every shape is a strip of four corners
// numbered by the graphics card, so there are no vertex buffers.
#define HEAD "#version 330 core\n"
#define QUAD "const vec2 Q[4]=vec2[4](vec2(0,0),vec2(1,0),vec2(0,1),vec2(1,1));\n"
#define CAMERA R"(
uniform vec3 eye;uniform vec2 turn;uniform vec4 lens;uniform vec2 lens2;
vec4 project(vec3 P) {
    vec3 d=P-eye;
    vec3 v=vec3(d.x*turn.x-d.z*turn.y,d.y,d.x*turn.y+d.z*turn.x);
    return vec4(v.z*lens.x+lens.z*v.x,v.z*lens.y+lens.w*v.y,v.z*lens2.x+lens2.y,v.z);
}
)"
#define LIGHTS "uniform vec4 light_at[4];uniform vec3 light_color[4];uniform int light_count;\n"
// Four repeatable random numbers for a pixel or a spark.
#define CHANCE R"(
vec4 chance(uint n) {
    uvec4 v=uvec4(n,n^0x9e3779b9u,n*0x85ebca6bu,n+0xc2b2ae35u)*1664525u+1013904223u;
    v.x+=v.y*v.w;v.y+=v.z*v.x;v.z+=v.x*v.y;v.w+=v.y*v.z;
    v^=v>>16u;
    v.x+=v.y*v.w;v.y+=v.z*v.x;v.z+=v.x*v.y;v.w+=v.y*v.z;
    return vec4(v>>8u)/16777215.;
}
)"
constexpr const char* cover=HEAD QUAD R"(
out vec2 t;
void main() {t=Q[gl_VertexID];gl_Position=vec4(t*2.-1.,0,1);}
)";

constexpr const char* sky_source=HEAD R"(
in vec2 t;out vec4 o;
uniform float horizon,k,strength;uniform vec3 back,tint;
void main() {
    float y=t.y-horizon,d=abs(y);
    vec3 c=vec3(.004,.006,.05)+vec3(.02,.05,.34)*exp(-max(y,0.)*7.)+vec3(.05,.16,.75)*exp(-d*30.)*.55;
    o=vec4(mix(back,c*strength,k)+tint*exp(-d*4.)*k,1);
}
)";
// The original's own sky, for the battle that has one, far behind.
constexpr const char* scenery_vertex=HEAD QUAD CAMERA R"(
uniform float ground;out vec2 at;
void main() {
    vec2 a=Q[gl_VertexID];
    at=vec2(mix(-640.,960.,a.x),a.y*ground);
    const float z=14.;
    gl_Position=project(vec3((at.x-160.)*z/260.,1.-(at.y-38.)*z/260.,z));
}
)";
constexpr const char* scenery_source=HEAD R"(
in vec2 at;out vec4 o;
uniform sampler2D art;uniform float level;
void main() {
    vec2 u=vec2(mod(at.x,320.),clamp(at.y,0.,223.));
    vec2 f=max(fwidth(at),vec2(1e-3));
    vec2 i=floor(u-.5)+.5;
    u=i+clamp((u-i-.5)/f+.5,0.,1.);
    vec4 c=texture(art,u/vec2(320,224));
    o=vec4(c.rgb*c.a*level*1.4,c.a);
}
)";
constexpr const char* floor_vertex=HEAD QUAD CAMERA R"(
out vec3 P;
void main() {
    vec2 a=Q[gl_VertexID];
    P=vec3(mix(-40.,40.,a.x),0,mix(eye.z-1.,eye.z+42.,a.y));
    gl_Position=project(P);
}
)";
constexpr const char* floor_source=HEAD LIGHTS R"(
in vec3 P;out vec4 o;
uniform vec3 eye,back,grid;uniform float k,time,level,strength;
uniform vec4 wave[6];uniform vec3 wave_color[6];uniform int wave_count;
uniform vec4 shadow[8];uniform int shadow_count;
float line(float v,float w) {
    float f=fwidth(v),d=abs(fract(v-.5)-.5),a=max(w,f*.6);
    return (1.-smoothstep(a-f*.6,a+f*.6,d))*min(1.,w/a+.25);
}
void main() {
    vec2 g=vec2(P.x*3.+.5,(P.z-1.494)/.507);
    if(P.z-eye.z<.03) discard;
    const float w=.013;
    float l=max(line(g.x,w*1.6),line(g.y,w));
    vec2 d=abs(fract(g-.5)-.5);
    float halo=exp(-d.x*13.)+exp(-d.y*13.);
    float fog=exp(-max(length(P-eye)-3.,0.)*.2);
    vec3 blue=mix(grid,vec3(.10,.26,1.25)*level,k);
    float edge=mix(1.-step(4.5,P.z),1.,k);
    float shade=1.;
    for(int i=0;i<shadow_count;i++) {
        vec2 q=(P.xz-shadow[i].xy)*vec2(shadow[i].w,1.9);
        shade*=1.-.8*shadow[i].z*k*exp(-dot(q,q)*22.);
    }
    vec3 c=mix(back,vec3(.004,.007,.045)*strength,k);
    c=mix(c,blue*mix(1.,.85,k),l*edge*mix(1.,fog*shade,k));
    c+=k*blue*halo*.055*fog*shade;
    float pulse=.5+.5*sin(P.z*1.4-time*1.6);
    pulse*=pulse;pulse*=pulse;pulse*=pulse;pulse=pulse*pulse*pulse;
    c+=k*blue*l*pulse*.9*fog;
    for(int i=0;i<wave_count;i++) {
        float r=length(P.xz-wave[i].xy),a=wave[i].z;
        float u=(r-a*3.6)*3.4;
        float b=exp(-u*u)*exp(-a*2.2)*wave[i].w;
        c+=k*wave_color[i]*b*(l*3.+halo*.3+.10);
    }
    if(light_count>0) {
        vec3 V=normalize(eye-P),R=reflect(-V,vec3(0,1,0));
        for(int i=0;i<light_count;i++) {
            vec3 L=light_at[i].xyz-P;
            float r2=dot(L,L),a=light_at[i].w/(1.+r2*7.);
            c+=k*light_color[i]*a*(.10+l*1.5+halo*.16)*shade;
            c+=k*light_color[i]*light_at[i].w*pow(max(dot(R,normalize(L)),0.),60.)*.5;
        }
    }
    o=vec4(c,1);
}
)";
// A figure is its picture repeated in thin layers. Each layer keeps only
// the pixels thick enough to reach it, which rounds the outline.
constexpr const char* figure_vertex=HEAD QUAD CAMERA R"(
uniform vec4 box;uniform vec2 size;uniform float z,step_,mirror;uniform int layers;
out vec2 uv;out vec3 P;out float s;
void main() {
    vec2 a=Q[gl_VertexID];
    float n=float(gl_InstanceID-layers);
    s=abs(n)/float(max(layers,1));
    P=vec3(mix(box.x,box.z,a.x),mix(box.y,box.w,a.y),z-n*step_);
    if(mirror>0.) P.y=-P.y;
    uv=a*size;
    gl_Position=project(P);
}
)";
constexpr const char* figure_source=HEAD LIGHTS R"(
in vec2 uv;in vec3 P;in float s;out vec4 o;
uniform sampler2D art,relief;uniform vec2 size;
uniform float k,mirror,alpha,glowing,sheer;uniform vec4 flash,fade;
float edge_fade() {
    vec2 e=vec2(1);
    if(fade.x>0.) e.x*=smoothstep(0.,fade.x,uv.x);
    if(fade.z>0.) e.x*=smoothstep(0.,fade.z,size.x-uv.x);
    if(fade.y>0.) e.y*=smoothstep(0.,fade.y,uv.y);
    if(fade.w>0.) e.y*=smoothstep(0.,fade.w,size.y-uv.y);
    return mix(1.,e.x*e.y,k);
}
void main() {
    vec2 whole=size+2.;
    vec4 c;
    if(mirror>0.) {
        float soft=edge_fade();
        float b=.6+6.*abs(P.y);
        c=vec4(0);
        for(int i=-2;i<=2;i++) for(int j=-1;j<=1;j++) {
            vec2 v=clamp(uv+vec2(float(j)*b*.45,float(i)*b*.4),vec2(-.5),size+.5);
            c+=textureLod(art,(v+1.)/whole,0.);
        }
        o=c/15.*mirror*exp(-abs(P.y)*3.2)*soft*alpha;
        return;
    }
    // Sharp pixels at any size, with edges one screen pixel soft.
    // Reject transparent padding before reading the relief texture; textures
    // have no mipmaps, so textureLod(..., 0.) is identical to texture(...).
    vec2 f=max(fwidth(uv),vec2(1e-4)),i=floor(uv-.5)+.5;
    vec2 u=(clamp(i+clamp((uv-i-.5)/f+.5,0.,1.),vec2(-.5),size+.5)+1.)/whole;
    c=textureLod(art,u,0.);
    if(c.a<.01) discard;
    vec4 h=textureLod(relief,u,0.);
    if(s>0. && h.b<s-.02) discard;
    float soft=edge_fade();
    vec3 color=c.rgb/c.a;
    if(sheer>0.) soft*=mix(1.,smoothstep(0.,.12,max(color.r,max(color.g,color.b))),k);
    if(glowing>0.) color*=1.+.45*k;
    else {
        vec3 N=normalize(vec3((h.rg*2.-1.)*vec2(1.5,-1.5),-1.)),sum=vec3(0);
        for(int n=0;n<light_count;n++) {
            vec3 L=light_at[n].xyz-P;
            float r2=dot(L,L);
            L/=sqrt(r2);
            sum+=light_color[n]*light_at[n].w/(.35+r2*3.)*max(dot(N,L)*.75+.25,0.);
        }
        color=color*(mix(1.,.86+.16*N.y,k)+k*sum*1.1)+k*sum*.07;
    }
    color=mix(color,flash.rgb,flash.a);
    o=vec4(color*soft,mix(1.,soft,step(.001,fade.x+fade.y+fade.z+sheer)))*c.a*alpha;
}
)";
// Every pixel of a figure as a small block that flies into place or away.
constexpr const char* pieces_vertex=HEAD QUAD CAMERA CHANCE R"(
uniform sampler2D art;uniform vec4 base;uniform vec2 size;uniform float progress;
uniform int leaving;uniform vec3 wind;uniform vec4 fade;
out vec3 c;out float a;out vec3 P;
void main() {
    int w=int(size.x);
    ivec2 at=ivec2(gl_InstanceID%w,gl_InstanceID/w);
    vec4 ink=texelFetch(art,at+1,0);
    if(ink.a<.5) {gl_Position=vec4(2,2,2,1);c=P=vec3(0);a=0.;return;}
    vec4 r=chance(uint(gl_InstanceID));
    vec2 p=vec2(at)+.5;
    vec2 span=size*base.w;
    vec3 h=vec3(base.x+p.x*base.w,base.y-p.y*base.w,base.z);
    float S=1.,up=clamp(h.y/max(base.y,.1),0.,1.),big=clamp(span.x/.55,.6,2.5);
    if(leaving==0) {
        float t=clamp(progress*1.8-r.x*.45-up*.35,0.,1.),e=1.-pow(1.-t,3.);
        float angle=(1.-e)*(5.+r.y*5.),far=(1.-e)*(.35+r.z*1.1)*big;
        vec3 from=vec3(base.x+span.x*.5+cos(angle)*far,.02+r.w*.25,h.z+sin(angle)*far*.7);
        P=mix(from,h,e);
        S=mix(.7,1.,e);
        a=smoothstep(0.,.05,t);
        // The same soft edges as the solid figure that takes over.
        vec4 edge=vec4(p,size-p);
        for(int i=0;i<4;i++) if(fade[i]>0.) a*=smoothstep(0.,fade[i],edge[i]);
    } else {
        float t=max(progress-r.x*.28*(1.-up),0.);
        vec3 v=vec3((p.x/size.x-.5)*1.5*big,.7+r.y*1.7,-.9+r.z*1.8)+wind*(.4+r.w);
        P=h+v*t*.75;
        P.y=h.y+v.y*t*.75-2.3*t*t;
        const float low=.006;
        if(P.y<low) P.y=low+abs(P.y-low)*.22*exp(-t);
        P.x+=sin(r.w*20.+t*5.)*.03*t;
        a=1.-smoothstep(.75+r.w*.5,1.25+r.w*.6,t);
        S=mix(1.,.75,min(t,1.));
    }
    c=ink.rgb;
    vec4 q=project(P);
    q.xy+=lens.zw*(Q[gl_VertexID]-.5)*base.w*S*1.04*step(.001,a);
    gl_Position=q;
}
)";
constexpr const char* pieces_source=HEAD LIGHTS R"(
in vec3 c,P;in float a;out vec4 o;
uniform vec3 glow;uniform float alpha;
void main() {
    vec3 sum=vec3(0);
    for(int i=0;i<light_count;i++) {vec3 L=light_at[i].xyz-P;sum+=light_color[i]*light_at[i].w/(.35+dot(L,L)*3.);}
    o=vec4(c*(1.+sum*.8)+glow,1.)*a*alpha;
}
)";
constexpr const char* spark_vertex=HEAD QUAD CAMERA CHANCE R"(
uniform vec3 origin;uniform float age,life,speed,rise,fall,size;uniform int seed;
out float f;out vec2 q;
void main() {
    vec4 r=chance(uint(gl_InstanceID+seed));
    float own=life*(.4+.6*r.x);
    f=clamp(1.-age/own,0.,1.)*smoothstep(0.,.12,age+.03);
    float angle=r.y*6.283,el=r.z*2.-1.,flat_=sqrt(1.-el*el);
    vec3 P=origin+vec3(cos(angle)*flat_,el,sin(angle)*flat_)*speed*(1.-exp(-age*3.))*(.3+r.x)
          +vec3(0,rise*age-fall*age*age,0);
    if(P.y<.005) P.y=.005+abs(P.y)*.3;
    q=Q[gl_VertexID]*2.-1.;
    vec4 p=project(P);
    p.xy+=lens.zw*q*.5*size*step(.001,f)*(.5+.5*f);
    gl_Position=p;
}
)";
constexpr const char* spark_source=HEAD R"(
in float f;in vec2 q;out vec4 o;
uniform vec3 color,hot;
void main() {o=vec4(mix(color,hot,f*f)*f*1.6,0);}
)";
constexpr const char* halo_vertex=HEAD QUAD CAMERA R"(
uniform vec3 origin;uniform float size;out vec2 q;
void main() {
    q=Q[gl_VertexID]*2.-1.;
    vec4 p=project(origin);
    p.xy+=lens.zw*q*size;
    gl_Position=p;
}
)";
constexpr const char* halo_source=HEAD R"(
in vec2 q;out vec4 o;
uniform vec3 color;
void main() {o=vec4(color*pow(max(1.-length(q),0.),2.6),0);}
)";
constexpr const char* dust_vertex=HEAD QUAD CAMERA CHANCE R"(
uniform float time;out vec2 q;out float f;
void main() {
    vec4 r=chance(uint(gl_InstanceID+7000));
    vec3 P=vec3((r.x-.5)*7.,.05+r.y*1.5,.8+r.z*6.);
    P.x+=sin(time*.2+r.w*30.)*.2;
    P.y+=sin(time*.3+r.w*50.)*.06;
    q=Q[gl_VertexID]*2.-1.;
    f=.65+.325*sin(time*.8+r.w*90.);
    vec4 p=project(P);
    p.xy+=lens.zw*q*.0055;
    gl_Position=p.w<.25?vec4(2,2,2,1):p;
}
)";
constexpr const char* dust_source=HEAD R"(
in vec2 q;in float f;out vec4 o;
uniform float level;
void main() {o=vec4(vec3(.12,.3,.9)*max(1.-dot(q,q),0.)*f*.55*level,0);}
)";
constexpr const char* down_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art;uniform vec2 pixel;uniform float threshold;
void main() {
    vec3 c=vec3(0);
    for(int i=0;i<4;i++) {
        vec3 v=texture(art,t+(vec2(i&1,i>>1)*2.-1.)*pixel*.75).rgb;
        if(threshold>0.) v=min(v*clamp((max(v.r,max(v.g,v.b))-threshold)/.35,0.,1.),vec3(4));
        c+=v;
    }
    o=vec4(c*.25,1);
}
)";
constexpr const char* up_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art;uniform vec2 pixel;
void main() {
    vec3 c=texture(art,t).rgb*4.;
    for(int i=0;i<4;i++) {
        vec2 d=vec2(i&1,i>>1)*2.-1.;
        vec2 e=i<2?vec2(d.x,0):vec2(0,d.x);
        c+=texture(art,t+d*pixel).rgb*2.+texture(art,t+e*pixel*1.4).rgb;
    }
    o=vec4(c/16.*.85,1);
}
)";
constexpr const char* final_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art,bloom;uniform float k,blooming,white,red;
void main() {
    vec3 c=texture(art,t).rgb;
    if(blooming>0.) c+=texture(bloom,t).rgb*blooming*k;
    vec2 q=t*2.-1.;
    float v=dot(q*q,q*q);
    c*=1.-.28*k*smoothstep(.4,2.,v);
    c+=vec3(.8,.02,.02)*red*.5*k*smoothstep(.25,1.9,v);
    c=mix(c,c/(1.+max(c-1.,0.)*.55),k);
    c=mix(c,vec3(1),white*k);
    float grain=fract(sin(dot(t,vec2(12.9,78.2)))*43758.5)-.5;
    o=vec4(c+grain/255.*k,1);
}
)";

// How far each pixel is from the edge gives the thickness. Together with
// the shading painted by the artists it also gives a direction to light.
std::vector<std::uint8_t> emboss(const Cutout& c) {
    const int w=c.w+2,h=c.h+2;
    std::vector<float> depth(std::size_t(w)*h);
    auto at=[&](int x,int y)->float& {return depth[std::size_t(y)*w+x];};
    for(int y=0;y<c.h;++y) for(int x=0;x<c.w;++x) at(x+1,y+1)=c.ink[y*c.w+x]?8.f:0.f;
    for(int y=1;y<h-1;++y) for(int x=1;x<w-1;++x)
        at(x,y)=std::min({at(x,y),at(x-1,y)+1,at(x,y-1)+1,at(x-1,y-1)+1.4f,at(x+1,y-1)+1.4f});
    for(int y=h-2;y>0;--y) for(int x=w-2;x>0;--x)
        at(x,y)=std::min({at(x,y),at(x+1,y)+1,at(x,y+1)+1,at(x+1,y+1)+1.4f,at(x-1,y+1)+1.4f});
    std::vector<float> round(depth.size());
    for(int y=1;y<h-1;++y) for(int x=1;x<w-1;++x) {
        float sum=0;
        for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) sum+=at(x+i,y+j);
        round[std::size_t(y)*w+x]=sum/9;
    }
    auto shade=[&](int x,int y) {
        const auto v=c.color[std::clamp(y,0,c.h-1)*c.w+std::clamp(x,0,c.w-1)];
        return ((v>>16&255)*.3f+(v>>8&255)*.6f+(v&255)*.1f)/255;
    };
    std::vector<std::uint8_t> out(depth.size()*4,0);
    for(std::size_t i=0;i<depth.size();++i) out[4*i]=out[4*i+1]=128;
    for(int y=0;y<c.h;++y) for(int x=0;x<c.w;++x) {
        if(!c.ink[y*c.w+x]) continue;
        const std::size_t i=std::size_t(y+1)*w+x+1;
        const float nx=(round[i-1]-round[i+1])*.32f+(shade(x-1,y)-shade(x+1,y))*.55f;
        const float ny=(round[i-w]-round[i+w])*.32f+(shade(x,y-1)-shade(x,y+1))*.55f;
        const float edge=1-depth[i]/8;
        out[4*i]=std::uint8_t(128+127*std::clamp(nx,-1.f,1.f));
        out[4*i+1]=std::uint8_t(128+127*std::clamp(ny,-1.f,1.f));
        out[4*i+2]=std::uint8_t(255*std::sqrt(std::max(0.f,1-edge*edge)));
        out[4*i+3]=255;
    }
    return out;
}
float smooth(float a,float b,float x) {
    x=std::clamp((x-a)/(b-a),0.f,1.f);
    return x*x*(3-2*x);
}
} // namespace

BattleView::BattleView(Gl& g):gl(g) {
    try {
        const std::pair<const char*,const char*> sources[Count]{
            {cover,sky_source},{scenery_vertex,scenery_source},{floor_vertex,floor_source},
            {figure_vertex,figure_source},{pieces_vertex,pieces_source},{spark_vertex,spark_source},
            {halo_vertex,halo_source},{dust_vertex,dust_source},{cover,down_source},{cover,up_source},
            {cover,final_source}};
        for(int i=0;i<Count;++i) {
            programs[i].id=gl.link(sources[i].first,sources[i].second);
            current=&programs[i];
            gl.glUseProgram(current->id);
            for(auto name:{"art","relief","bloom"})
                if(at(name)>=0) gl.glUniform1i(at(name),std::string_view(name)=="art"?0:1);
        }
    } catch(...) {release();throw;}
}
BattleView::~BattleView() {release();}
void BattleView::release() {
    for(auto& p:programs) if(p.id) gl.glDeleteProgram(p.id);
    for(auto* set:{&colors,&reliefs}) for(auto& [k,v]:*set) gl.glDeleteTextures(1,&v.texture);
    if(scenery) gl.glDeleteTextures(1,&scenery);
    for(auto& l:levels) {
        gl.glDeleteFramebuffers(1,&l.target);
        gl.glDeleteTextures(1,&l.texture);
    }
    levels.clear();
}

GLint BattleView::at(const char* name) {
    auto [it,fresh]=current->places.try_emplace(name,-1);
    if(fresh) it->second=gl.glGetUniformLocation(current->id,name);
    return it->second;
}
void BattleView::set(const char* n,float v) {gl.glUniform1f(at(n),v);}
void BattleView::set(const char* n,int v) {gl.glUniform1i(at(n),v);}
void BattleView::set(const char* n,float a,float b) {gl.glUniform2f(at(n),a,b);}
void BattleView::set(const char* n,float a,float b,float c,float d) {gl.glUniform4f(at(n),a,b,c,d);}
void BattleView::set(const char* n,Vec3 v) {gl.glUniform3f(at(n),v.x,v.y,v.z);}

void BattleView::use(Kind kind,bool lit,float strength) {
    current=&programs[kind];
    gl.glUseProgram(current->id);
    set("eye",Vec3{camera.x,camera.y,camera.z});
    set("turn",turn[0],turn[1]);
    set("lens",lens[0],lens[1],lens[2],lens[3]);
    set("lens2",lens2[0],lens2[1]);
    if(!lit) return;
    set("light_count",light_count);
    if(!light_count) return;
    float scaled[16];
    for(int i=0;i<light_count*4;++i) scaled[i]=light_at[i]*(i%4==3?strength:1);
    gl.glUniform4fv(at("light_at"),light_count,scaled);
    gl.glUniform3fv(at("light_color"),light_count,light_color);
}

// Bind a figure's colors and its relief, sending them only when new. The
// one pixel border keeps the smoothed edge inside the texture.
void BattleView::skin(const Cutout& c,bool steady) {
    auto send=[&](Skin& s,const void* pixels) {
        if(!s.texture) gl.glGenTextures(1,&s.texture);
        gl.glBindTexture(GL_TEXTURE_2D,s.texture);
        for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_LINEAR);
        for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_CLAMP_TO_EDGE);
        gl.glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,c.w+2,c.h+2,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    };
    gl.glActiveTexture(GL_TEXTURE1);
    auto& relief=reliefs[c.shape];
    // A white or dark fade hides the painted shading. Do it again after.
    if(!relief.texture || (steady && !relief.steady)) {
        send(relief,emboss(c).data());
        relief.steady=steady;
    }
    gl.glBindTexture(GL_TEXTURE_2D,relief.texture);
    relief.used=drawn;
    gl.glActiveTexture(GL_TEXTURE0);
    auto& color=colors[c.look];
    if(!color.texture) {
        std::vector<std::uint8_t> pixels(std::size_t(c.w+2)*(c.h+2)*4);
        for(int y=0;y<c.h;++y) for(int x=0;x<c.w;++x) {
            if(!c.ink[y*c.w+x]) continue;
            const auto v=c.color[y*c.w+x];
            auto* to=&pixels[4*(std::size_t(y+1)*(c.w+2)+x+1)];
            to[0]=v>>16&255;to[1]=v>>8&255;to[2]=v&255;to[3]=255;
        }
        send(color,pixels.data());
    }
    gl.glBindTexture(GL_TEXTURE_2D,color.texture);
    color.used=drawn;
}
void BattleView::prune(std::unordered_map<std::uint64_t,Skin>& set) {
    while(set.size()>128) {
        auto oldest=std::ranges::min_element(set,{},[](const auto& v){return v.second.used;});
        if(oldest->second.used==drawn) return;
        gl.glDeleteTextures(1,&oldest->second.texture);
        set.erase(oldest);
    }
}

void BattleView::figure(const Stage::Sprite& s,float k,bool mirrored,float alpha) {
    const auto& c=*s.picture;
    const float z=s.z;
    set("size",float(c.w),float(c.h));
    set("box",space::x(s.px,z)+s.dx*k,space::y(s.py,z),space::x(s.px+c.w,z)+s.dx*k,space::y(s.py+c.h,z));
    set("z",z);
    const int layers=mirrored || k<=0?0:s.layers;
    set("layers",layers);
    set("step_",layers?s.thickness*z/space::focal/layers*k:0.f);
    set("mirror",mirrored?s.reflection*k:0.f);
    set("alpha",alpha);
    set("glowing",s.glowing?1.f:0.f);
    set("sheer",s.sheer?1.f:0.f);
    set("flash",s.flash.x,s.flash.y,s.flash.z,s.flashing*k);
    set("fade",s.fade[0],s.fade[1],s.fade[2],s.fade[3]);
    set("k",k);
    gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,2*layers+1);
}
void BattleView::pieces(const Cutout& c,float px,float py,float z,float progress,bool leaving,Vec3 wind,Vec3 glow,float alpha,
                        const std::array<float,4>& fade) {
    set("size",float(c.w),float(c.h));
    set("base",space::x(px,z),space::y(py,z),z,z/space::focal);
    set("progress",progress);
    set("leaving",leaving?1:0);
    set("wind",wind);
    set("glow",glow);
    set("alpha",alpha);
    set("fade",fade[0],fade[1],fade[2],fade[3]);
    gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,c.w*c.h);
}

void BattleView::scene(const Stage& s,const Frame& f) {
    ++drawn;
    const float k=f.depth,time=s.time;
    const float across=f.dest.w/320.f,down=f.dest.h/224.f;
    camera=s.camera;
    // A slow breath and the jolt of a blow, on top of the aimed camera.
    camera.x+=std::sin(time*.5f)*.03f+s.jolt.x;
    camera.y=std::max(.12f,camera.y+std::sin(time*.37f)*.01f+s.jolt.y);
    float angle=std::atan2(camera.look-camera.x,space::focal/82-camera.z)*.86f*k;
    camera.x*=k;camera.y=1+(camera.y-1)*k;camera.z*=k;camera.shift*=k;
    turn[0]=std::cos(angle);turn[1]=std::sin(angle);
    const float middle=f.dest.y+down*(space::horizon+camera.shift);
    lens[0]=2*(f.dest.x+across*160)/f.width-1;
    lens[1]=1-2*middle/f.height;
    lens[2]=2*across*space::focal/f.width;
    lens[3]=2*down*space::focal/f.height;
    constexpr float near_=.03f,far_=60;
    lens2[0]=(far_+near_)/(far_-near_);
    lens2[1]=-2*far_*near_/(far_-near_);
    horizon=1-middle/f.height;
    light_count=0;
    for(int i=0;i<4;++i) {
        const auto& l=s.lights[i];
        const float power=l.power*k*s.level;
        // A zero-power light contributes 0 to every lit shader.
        if(power==0.f) continue;
        const float at_[]{l.at.x,l.at.y,l.at.z,power},color[]{l.color.x,l.color.y,l.color.z};
        std::copy_n(at_,4,light_at+4*light_count);
        std::copy_n(color,3,light_color+3*light_count);
        ++light_count;
    }

    use(Sky);
    set("horizon",horizon);
    set("k",k);
    set("strength",s.sky*s.level);
    set("back",s.back*s.level);
    set("tint",Vec3{.45f*s.red,.01f*s.red,.01f*s.red});
    gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    if(s.scenery) {
        gl.glActiveTexture(GL_TEXTURE0);
        if(!scenery) {
            gl.glGenTextures(1,&scenery);
            gl.glBindTexture(GL_TEXTURE_2D,scenery);
            for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_LINEAR);
            gl.glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            gl.glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            gl.glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,320,224,0,gl.argb(),gl.words(),nullptr);
            gl.swapped();
        } else {
            gl.glBindTexture(GL_TEXTURE_2D,scenery);
        }
        // s.scenery is an immutable shared_ptr; keep a copy so pointer identity
        // proves the pixels have not changed and skips re-scanning and upload.
        if(s.scenery!=scenery_seen) {
            const auto& art=*s.scenery;
            int ground=0;
            for(;ground<150;++ground)
                if(std::count(art.begin()+320*ground,art.begin()+320*(ground+1),0u)<20) break;
            scenery_ground=ground;
            scenery_seen=s.scenery;
            gl.glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,224,gl.argb(),gl.words(),art.data());
        }
        use(Scenery);
        set("ground",float(scenery_ground));
        set("level",s.level);
        gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    }
    gl.glDisable(GL_BLEND);
    use(Floor,true);
    set("k",k);
    set("time",time);
    set("level",s.level);
    set("strength",s.sky);
    set("back",s.back*s.level);
    set("grid",Vec3{0,0,.573f*s.level});
    float a[24],b[18],c[32];
    int wave_count=0,shadow_count=0;
    if(k!=0.f) {
        for(int i=0;i<6;++i) {
            const auto& w=s.waves[i];
            if(w.power==0.f) continue;
            const float v[]{w.x,w.z,w.age,w.power},color[]{w.color.x,w.color.y,w.color.z};
            std::copy_n(v,4,a+4*wave_count);
            std::copy_n(color,3,b+3*wave_count);
            ++wave_count;
        }
        for(int i=0;i<8;++i) {
            const auto& q=s.shadows[i];
            if(q.strength==0.f) continue;
            const float v[]{q.x,q.z,q.strength,q.width};
            std::copy_n(v,4,c+4*shadow_count);
            ++shadow_count;
        }
    }
    set("wave_count",wave_count);
    set("shadow_count",shadow_count);
    if(wave_count) {
        gl.glUniform4fv(at("wave"),wave_count,a);
        gl.glUniform3fv(at("wave_color"),wave_count,b);
    }
    if(shadow_count) gl.glUniform4fv(at("shadow"),shadow_count,c);
    gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    gl.glEnable(GL_BLEND);

    // While a figure assembles, its blocks turn into the solid one.
    auto solid=[&](const Stage::Sprite& q) {return k<.999f?1.f:smooth(.94f,1,q.built);};
    if(f.high && k>.01f) {
        use(Figure);
        for(const auto& q:s.sprites) if(q.reflection>0) {
            skin(*q.picture,s.steady);
            figure(q,k,true,solid(q)*(1+(q.alpha-1)*k));
        }
    }
    const float close=smooth(.6f,.85f,1.47f-camera.z);
    auto draw=[&](const Stage::Sprite& q) {
        skin(*q.picture,s.steady);
        const float whole=solid(q);
        if(whole<1) {
            use(Pieces,true);
            pieces(*q.picture,q.px,q.py,q.z,q.built,false,{},Vec3{.1f,.4f,1.3f}*((1-q.built)*.9f*s.level),q.alpha,q.fade);
        }
        if(whole<=0) return;
        // Someone this close to a light would drown in it.
        use(Figure,true,q.nearby?.28f:1.f);
        const float alpha=1+((q.nearby?close:q.alpha)-1)*k;
        if(alpha>.004f) figure(q,k,false,alpha*whole);
    };
    auto nearby=std::ranges::find_if(s.sprites,[](const auto& q){return q.z<2.2f;});
    for(auto it=s.sprites.begin();it!=nearby;++it) draw(*it);
    if(k>.01f) {
        for(const auto& q:s.bursts) {
            skin(*q.picture,s.steady);
            use(Pieces,true);
            pieces(*q.picture,q.px,q.py,q.z,q.age,true,q.wind,q.color*(std::exp(-q.age*4)*.45f*k),1,{});
        }
        gl.glBlendFunc(GL_ONE,GL_ONE);
        int seed=0;
        for(const auto& q:s.sparks) {
            use(Spark);
            set("origin",q.at);
            set("age",q.age);set("life",q.life);set("speed",q.speed);
            set("rise",q.rise);set("fall",q.fall);set("size",q.size);
            set("seed",seed+=1000);
            set("color",q.color*(k*s.level));set("hot",q.hot*(k*s.level));
            gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,q.count);
        }
        if(k>.9f) {
            use(Dust);
            set("time",time);
            set("level",s.level);
            gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,130);
        }
        gl.glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    }
    for(auto it=nearby;it!=s.sprites.end();++it) draw(*it);
    if(k>.01f) {
        gl.glBlendFunc(GL_ONE,GL_ONE);
        use(Halo);
        for(const auto& q:s.glows) {
            set("origin",q.at);
            set("size",q.size);
            set("color",q.color*(k*s.level));
            gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        }
    }
    gl.glDisable(GL_BLEND);
    prune(colors);
    prune(reliefs);
}

void BattleView::chain(int width,int height) {
    if(!levels.empty() && levels[0].width==std::max(2,width>>1) && levels[0].height==std::max(2,height>>1)) return;
    for(auto& l:levels) {
        gl.glDeleteFramebuffers(1,&l.target);
        gl.glDeleteTextures(1,&l.texture);
    }
    levels.clear();
    for(int i=0;i<6;++i) {
        width=std::max(2,width>>1);height=std::max(2,height>>1);
        auto& l=levels.emplace_back(Level{0,0,width,height});
        gl.glGenTextures(1,&l.texture);
        gl.glBindTexture(GL_TEXTURE_2D,l.texture);
        for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_LINEAR);
        for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_CLAMP_TO_EDGE);
        gl.glTexImage2D(GL_TEXTURE_2D,0,GL_R11F_G11F_B10F,width,height,0,GL_RGB,GL_HALF_FLOAT,nullptr);
        gl.glGenFramebuffers(1,&l.target);
        gl.glBindFramebuffer(GL_FRAMEBUFFER,l.target);
        gl.glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,l.texture,0);
        if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete glow surface");
    }
}
// Glow: shrink the bright parts step by step, then add them back up.
void BattleView::finish(const Stage& s,const Frame& f,GLuint scene,GLuint screen) {
    gl.glActiveTexture(GL_TEXTURE0);
    const bool glow=f.high && f.depth>0;
    if(glow) {
        chain(f.width,f.height);
        use(Down);
        GLuint from=scene;
        int w=f.width,h=f.height;
        for(std::size_t i=0;i<levels.size();++i) {
            const auto& l=levels[i];
            gl.glBindFramebuffer(GL_FRAMEBUFFER,l.target);
            gl.forget(GL_FRAMEBUFFER,{GL_COLOR_ATTACHMENT0});
            gl.glViewport(0,0,l.width,l.height);
            gl.glBindTexture(GL_TEXTURE_2D,from);
            set("pixel",1.f/w,1.f/h);
            set("threshold",i?0.f:.95f);
            gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            from=l.texture;w=l.width;h=l.height;
        }
        use(Up);
        gl.glEnable(GL_BLEND);
        gl.glBlendFunc(GL_ONE,GL_ONE);
        for(std::size_t i=levels.size()-1;i>0;--i) {
            const auto& small=levels[i];
            const auto& l=levels[i-1];
            gl.glBindFramebuffer(GL_FRAMEBUFFER,l.target);
            gl.glViewport(0,0,l.width,l.height);
            gl.glBindTexture(GL_TEXTURE_2D,small.texture);
            set("pixel",1.f/small.width,1.f/small.height);
            gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        }
        gl.glDisable(GL_BLEND);
        gl.glActiveTexture(GL_TEXTURE1);
        gl.glBindTexture(GL_TEXTURE_2D,levels[0].texture);
        gl.glActiveTexture(GL_TEXTURE0);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER,screen);
    gl.glViewport(f.screen.x,f.screen.y,f.screen.w,f.screen.h);
    gl.glBindTexture(GL_TEXTURE_2D,scene);
    use(Final);
    set("k",f.depth);
    set("blooming",glow?.42f:0.f);
    set("white",s.white);
    set("red",s.red);
    gl.glDrawArrays(GL_TRIANGLE_STRIP,0,4);
}
} // namespace psii::app
