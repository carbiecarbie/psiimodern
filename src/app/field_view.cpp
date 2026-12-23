// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/field_view.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
namespace {
#define HEAD "#version 330 core\n"
#define QUAD "const vec2 Q[4]=vec2[4](vec2(0,0),vec2(1,0),vec2(0,1),vec2(1,1));\n"
// The camera looks straight down at the ground, which never moves. Only
// what stands above it grows away from the middle of the screen.
#define CAMERA R"(
uniform vec2 middle;uniform float lean;
vec4 project(vec3 P,float order) {
    vec2 r=P.xy-middle;
    float w=1.-lean*P.z/300.;
    return vec4(r.x/160.,(P.z-r.y)/112.,-order/1400.*w,w);
}
)"
#define INKS R"(
uniform sampler2D inks;
vec4 one(sampler2D t,ivec2 p) {
    int i=int(texelFetch(t,clamp(p,ivec2(0),textureSize(t,0)-1),0).r*255.+.5);
    return i==64 || (i&63)==0?vec4(0):vec4(texelFetch(inks,ivec2(i&63,0),0).rgb,1);
}
// Sharp pixels at any size. Only the edge between two of them is blended.
vec4 pick(sampler2D t,vec2 u) {
    vec2 f=max(fwidth(u),vec2(1e-4)),i=floor(u-.5),a=clamp((u-i-1.)/f+.5,0.,1.);
    ivec2 p=ivec2(i);
    return mix(mix(one(t,p),one(t,p+ivec2(1,0)),a.x),mix(one(t,p+ivec2(0,1)),one(t,p+ivec2(1,1)),a.x),a.y);
}
int entry(sampler2D t,vec2 u) {return int(texelFetch(t,ivec2(floor(u)),0).r*255.+.5)&63;}
)"
#define LIGHT R"(
uniform sampler2D shade_near,shade_wide,pipes,spill;
uniform float k,shade,corners,overhead,glow,emit,face;uniform vec2 plane;uniform vec3 leader,tint;uniform vec2 region;
// How much of the light above is behind a pipe. The shadow falls to the
// south east, farther for what is lower.
float covered(vec3 P) {
    vec2 u=(P.xy-middle)/(1.-P.z/300.)+vec2(160,112)+plane-vec2(14,27)*(1.-P.z/150.);
    float a=0.;
    for(int i=0;i<9;i++) a+=textureLod(pipes,(u+(vec2(i%3,i/3)-1.)*2.2)/vec2(512,256),1.2).a;
    return a/9.;
}
// kind: 0 ground, 1 front, 2 top, 3 side, 4 slope, 5 liquid, 6 figure
vec3 lit(vec3 c,vec3 P,int kind,float shine) {
    vec2 s=(P.xy-middle)/vec2(560,464)+.5;
    float near_=kind==0?texture(shade_near,s).r:kind==6?texture(shade_near,s).r*.7:0.;
    float wide=kind==0?texture(shade_wide,s).r:0.;
    float over=overhead>0.?covered(P)*overhead*(kind==6?.55:1.):0.;
    float d=(1.-shade*near_)*(1.-corners*wide)*(1.-over);
    float side=kind==1?mix(1.,.9*mix(.72,1.,smoothstep(0.,14.,P.z)),face*k):kind==2?1.+.049*k:
        kind==4?mix(1.,mix(.62,1.07,smoothstep(0.,10.,P.z)),face*k):1.;
    vec2 q=(P.xy-leader.xy)*vec2(1.,1.25);
    vec3 L=mix(vec3(1),tint,k)+leader.z*k*exp(-dot(q,q)/9000.)*vec3(1.05,.86,.6);
    L*=d*side;
    L+=glow*k*texture(spill,P.xy/region).rgb*(kind==1?1.25:1.)*(kind==2?.35:1.);
    return c*mix(L,vec3(1),shine)+c*shine*emit*k;
}
)"
constexpr const char* cover_all=HEAD QUAD R"(
out vec2 t;
void main() {t=Q[gl_VertexID];gl_Position=vec4(t*2.-1.,0,1);}
)";
// The distant picture under some floors, in its original place.
constexpr const char* sheet_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art,inks;uniform vec2 plane;
vec4 one(ivec2 p) {
    int i=int(texelFetch(art,ivec2(p.x&511,p.y&255),0).r*255.+.5)&63;
    return i==0?vec4(0):vec4(texelFetch(inks,ivec2(i,0),0).rgb,1);
}
void main() {
    vec2 u=vec2(t.x,1.-t.y)*vec2(320,224)+plane;
    vec2 f=max(fwidth(u),vec2(1e-4)),i=floor(u-.5),a=clamp((u-i-1.)/f+.5,0.,1.);
    ivec2 p=ivec2(i);
    o=mix(mix(one(p),one(p+ivec2(1,0)),a.x),mix(one(p+ivec2(0,1)),one(p+1),a.x),a.y);
}
)";
// The ground, and once more for what lies sunken below it.
constexpr const char* ground_vertex=HEAD QUAD CAMERA R"(
uniform vec2 region;uniform float sunk;out vec3 P;out vec2 uv;
void main() {
    uv=Q[gl_VertexID]*region;
    P=vec3(uv.x,uv.y-sunk,-sunk);
    gl_Position=project(P,-690.);
}
)";
constexpr const char* ground_source=HEAD CAMERA INKS LIGHT R"(
in vec3 P;in vec2 uv;out vec4 o;
uniform sampler2D art;uniform float sunk;
void main() {
    vec4 c=pick(art,uv);
    if(c.a<.01) discard;
    vec3 v=c.rgb/c.a;
    if(sunk>0.) v=entry(art,uv)>=61?lit(v,P,5,.8):v*.45;
    else v=lit(v,P,0,0.);
    o=vec4(v*c.a,c.a);
}
)";
constexpr const char* solid_vertex=HEAD CAMERA R"(
layout(location=0) in vec3 p;layout(location=1) in vec2 u;
layout(location=2) in vec3 a;layout(location=3) in vec3 b;
layout(location=4) in vec4 d;layout(location=5) in vec2 m;layout(location=6) in float twist;
out vec3 P;out vec2 uv;flat out int side;flat out float dark;
void main() {
    vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);
    P=p+a*q.x+b*q.y+vec3(0,twist,twist)*q.x*q.y;
    uv=u+d.xy*q.x+d.zw*q.y;
    side=int(m.x);dark=m.y/255.;
    // A side repeats one column of the picture. Stay in its middle.
    if(side==3 || side==4) uv.x+=.5;
    gl_Position=project(P,P.y-middle.y+P.z*.02+(side==2?0.:.01));
}
)";
constexpr const char* solid_source=HEAD CAMERA INKS LIGHT R"(
in vec3 P;in vec2 uv;flat in int side;flat in float dark;out vec4 o;
uniform sampler2D art;uniform vec2 lamps;uniform float only;
void main() {
    // The second time, only what the cartridge puts over the figures.
    if(only>0. && texelFetch(art,clamp(ivec2(floor(uv)),ivec2(0),textureSize(art,0)-1),0).r*255.<64.5) discard;
    vec4 c=pick(art,uv);
    if(c.a<.5) discard;
    float i=float(entry(art,uv));
    bool lamp=i>=lamps.x && i<=lamps.y;
    o=vec4(lit(c.rgb/c.a*(lamp?1.:mix(1.,dark,k)),P,side==5?4:min(side,3),lamp?k:0.),1);
}
)";
constexpr const char* figure_vertex=HEAD QUAD CAMERA R"(
uniform vec4 place;uniform vec2 from;uniform float order;
out vec2 uv;out vec3 P;
void main() {
    vec2 a=Q[gl_VertexID];
    // Its feet are on the ground, so it keeps its place and its size.
    P=vec3(place.x+a.x*place.z,place.y+place.w-1.,(1.-a.y)*place.w);
    uv=from+a*place.zw;
    vec4 c=project(vec3(P.x,place.y+place.w,0),place.y+place.w-middle.y+order);
    c.y+=P.z/112.;
    gl_Position=c;
}
)";
constexpr const char* figure_source=HEAD CAMERA INKS LIGHT R"(
in vec2 uv;in vec3 P;out vec4 o;
uniform sampler2D art;uniform vec4 place;uniform vec2 from;
void main() {
    vec2 e=clamp(uv,from+.01,from+place.zw-.01);
    vec4 c=pick(art,e);
    if(c.a<.5) discard;
    o=vec4(lit(c.rgb/c.a,P,6,0.),1);
}
)";
// Overhead pipes are their picture repeated in thin layers. Each layer
// keeps only what is thick enough to reach it, which rounds them.
constexpr const char* cover_vertex=HEAD QUAD R"(
uniform float lean,layers,thick;uniform vec2 plane;
out vec2 u;out float s;
void main() {
    s=float(gl_InstanceID)/max(layers-1.,1.);
    vec2 r=(Q[gl_VertexID]-.5)*900.;
    float w=.5-s*thick/300.;
    u=2.*r+vec2(160,112)+plane;
    gl_Position=vec4(r.x/160.,-r.y/112.,-.9*w,w);
}
)";
constexpr const char* cover_source=HEAD R"(
in vec2 u;in float s;out vec4 o;
uniform sampler2D pipes,relief;uniform float k,soft,round_;uniform vec3 tint;
vec2 sharp(vec2 u) {
    vec2 f=max(fwidth(u),vec2(1e-4)),i=floor(u-.5)+.5;
    return i+clamp((u-i-.5)/f+.5,0.,1.);
}
void main() {
    vec2 size=vec2(512,256);
    vec4 c=vec4(0),h=round_>0.?texture(relief,u/size):vec4(.5,.5,0,0);
    if(soft<.05) c=textureLod(pipes,sharp(u)/size,0.);
    else {
        for(int i=0;i<16;i++) {
            float a=float(i)*2.399963,r=sqrt((float(i)+.5)/16.)*soft;
            c+=textureLod(pipes,sharp(u+vec2(cos(a),sin(a))*r)/size,0.);
        }
        c/=16.;
    }
    if(s>0.) c*=smoothstep(s-.12,s+.06,h.b);
    if(c.a<.004) discard;
    float y=h.g*2.-1.,x=h.r*2.-1.;
    vec3 v=c.rgb*(1.+round_*(-.38*y-.12*x));
    v+=round_*c.a*.16*pow(max(0.,1.-abs(y+.45)*1.8),3.)*vec3(.8,.9,1.);
    o=vec4(v*mix(vec3(1),tint,k),c.a);
}
)";
// Shadows on the ground, seen from above. The light comes from the north
// west, so each point falls to the south east by its height.
constexpr const char* cast_vertex=HEAD R"(
layout(location=0) in vec3 p;layout(location=1) in vec2 u;layout(location=2) in vec3 a;layout(location=3) in vec3 b;
layout(location=4) in vec4 d;layout(location=5) in vec2 m;layout(location=6) in float twist;
uniform vec2 middle;out vec2 uv;
void main() {
    vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1);
    vec3 P=p+a*q.x+b*q.y+vec3(0,twist,twist)*q.x*q.y;
    uv=u+d.xy*q.x+d.zw*q.y+vec2(m.x>2.5 && m.x<4.5?.5:0.,0);
    gl_Position=vec4((P.xy+P.z*vec2(.62,.42)-middle)/vec2(280,232),0,1);
}
)";
constexpr const char* cast_source=HEAD R"(
in vec2 uv;out vec4 o;uniform sampler2D art;
void main() {
    ivec2 p=clamp(ivec2(floor(uv)),ivec2(0),textureSize(art,0)-1);
    if((int(texelFetch(art,p,0).r*255.+.5)&63)==0) discard;
    o=vec4(1,0,0,1);
}
)";
constexpr const char* cast_figure_vertex=HEAD QUAD R"(
uniform vec4 place;uniform vec2 middle,from;out vec2 uv;
void main() {
    vec2 a=Q[gl_VertexID];
    uv=from+a*place.zw;
    vec2 g=vec2(place.x+a.x*place.z,place.y+place.w-1.)+(1.-a.y)*place.w*.8*vec2(.62,-.084);
    gl_Position=vec4((g-middle)/vec2(280,232),0,1);
}
)";
constexpr const char* cast_figure_source=HEAD R"(
in vec2 uv;out vec4 o;uniform sampler2D art;
void main() {if(texelFetch(art,ivec2(uv),0).r==0.) discard;o=vec4(1,0,0,1);}
)";
constexpr const char* blur_source=HEAD R"(
in vec2 t;out vec4 o;uniform sampler2D art;uniform vec2 pixel;
void main() {
    vec4 c=vec4(0);
    float n=0.;
    for(int i=-6;i<=6;i++) {float w=exp(-float(i*i)/14.);c+=w*texture(art,t+pixel*float(i));n+=w;}
    o=c/n;
}
)";
constexpr const char* down_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art;uniform vec2 pixel;uniform float threshold;
void main() {
    vec3 c=vec3(0);
    for(int i=0;i<4;i++) {
        vec3 v=min(texture(art,t+(vec2(i&1,i>>1)*2.-1.)*pixel*.75).rgb,vec3(4));
        if(threshold>0.) v*=clamp((max(v.r,max(v.g,v.b))-threshold)/.4,0.,1.);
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
        vec2 d=vec2(i&1,i>>1)*2.-1.,e=i<2?vec2(d.x,0):vec2(0,d.x);
        c+=texture(art,t+d*pixel).rgb*2.+texture(art,t+e*pixel*1.4).rgb;
    }
    o=vec4(c/16.*.8,1);
}
)";
constexpr const char* final_source=HEAD R"(
in vec2 t;out vec4 o;
uniform sampler2D art,bloom;uniform float k,blooming,edges;
void main() {
    vec3 c=texture(art,t).rgb;
    if(blooming>0.) c+=texture(bloom,t).rgb*blooming*k;
    vec2 q=t*2.-1.;
    c*=1.-edges*k*smoothstep(.5,2.1,dot(q*q,1.+q.yx*q.yx*.5));
    c=mix(c,c/(1.+max(c-.92,0.)*.7),k);
    o=vec4(c,1);
}
)";
constexpr float ground_w=FieldPicture::width,ground_h=FieldPicture::height;

// The light that pools and small lamps leave on what is around them, one
// value for every four pixels. The palette gives its color.
std::vector<std::uint8_t> spilled(const FieldPicture& p) {
    constexpr int w=FieldPicture::width/4,h=FieldPicture::height/4;
    std::vector<float> sum(w*h*3);
    for(int y=0;y<FieldPicture::height;++y) for(int x=0;x<FieldPicture::width;++x) {
        const auto ink=p.drawn[y*FieldPicture::width+x]&63;
        const bool lamp=p.lamps && (ink==46 || ink==47),pool=p.ground[y*FieldPicture::width+x]==FieldPicture::hole;
        if(!lamp && !pool) continue;
        auto* to=&sum[3*(y/4*w+x/4)];
        to[0]+=lamp?.05f:0;to[1]+=lamp?.018f:.045f;to[2]+=lamp?.004f:.06f;
    }
    std::vector<float> next(sum.size());
    for(int reach:{3,4,3}) for(int step:{3,3*w}) {
        const int size=step==3?w:h,other=step==3?h:w,stride=step==3?3*w:3;
        for(int i=0;i<other;++i) for(int c=0;c<3;++c) {
            auto at=[&](int n) {return stride*i+step*std::clamp(n,0,size-1)+c;};
            float total=0;
            for(int n=-reach;n<=reach;++n) total+=sum[at(n)];
            for(int n=0;n<size;++n) {
                next[at(n)]=total/(2*reach+1);
                total+=sum[at(n+reach+1)]-sum[at(n-reach)];
            }
        }
        sum.swap(next);
    }
    std::vector<std::uint8_t> out(w*h*4,255);
    for(int i=0;i<w*h;++i) for(int c=0;c<3;++c)
        out[4*i+c]=std::uint8_t(std::clamp(sum[3*i+c]*382,0.f,255.f));
    return out;
}
// A pipe runs along its longer side. Round it across the shorter one.
std::vector<std::uint8_t> rounded(const std::array<std::uint8_t,512*256>& ink) {
    std::vector<std::uint8_t> out(512*256*4);
    // How many points continue in each direction, at most twelve.
    auto runs=[&](int dx,int dy) {
        std::vector<std::uint8_t> n(512*256);
        for(int pass=0;pass<2;++pass) for(int i=0;i<256;++i) for(int j=0;j<512;++j) {
            const int y=dy>0?255-i:i,x=dx>0?511-j:j,at=y*512+x,by=((y+dy)&255)*512+((x+dx)&511);
            n[at]=ink[by]?std::min(12,n[by]+1):0;
        }
        return n;
    };
    const auto up=runs(0,-1),down=runs(0,1),west=runs(-1,0),east=runs(1,0);
    for(int i=0;i<512*256;++i) {
        if(!ink[i]) continue;
        const bool across=up[i]+down[i]<west[i]+east[i];
        const int a=across?up[i]:west[i],b=across?down[i]:east[i];
        const float f=(a+.5f)/(a+b+1)*2-1,radius=(a+b+1)/2.f;
        out[4*i]=std::uint8_t(128+(across?0:127*f));
        out[4*i+1]=std::uint8_t(128+(across?127*f:0));
        out[4*i+2]=std::uint8_t(255*std::sqrt(1-f*f)*(.8f+.2f*std::min(1.f,radius/5)));
        out[4*i+3]=255;
    }
    return out;
}
} // namespace

FieldView::FieldView(Gl& g):gl(g) {
    try {
        const std::pair<const char*,const char*> sources[Count]{
            {cover_all,sheet_source},{ground_vertex,ground_source},{solid_vertex,solid_source},
            {figure_vertex,figure_source},{cover_vertex,cover_source},{cast_vertex,cast_source},
            {cast_figure_vertex,cast_figure_source},{cover_all,blur_source},{cover_all,down_source},
            {cover_all,up_source},{cover_all,final_source}};
        for(int i=0;i<Count;++i) programs[i].id=gl.link(sources[i].first,sources[i].second);
        empty=gl.no_vertices();
        gl.glGenVertexArrays(1,&pieces);
        gl.glGenBuffers(1,&buffer);
        gl.glBindVertexArray(pieces);
        gl.glBindBuffer(GL_ARRAY_BUFFER,buffer);
        const struct {GLint size;GLenum type;std::size_t at;} parts[]{
            {3,GL_SHORT,offsetof(Plate,x)},{2,GL_SHORT,offsetof(Plate,u)},{3,GL_BYTE,offsetof(Plate,a)},
            {3,GL_BYTE,offsetof(Plate,b)},{4,GL_BYTE,offsetof(Plate,du)},{2,GL_UNSIGNED_BYTE,offsetof(Plate,side)},
            {1,GL_BYTE,offsetof(Plate,twist)}};
        for(GLuint i=0;i<std::size(parts);++i) {
            gl.glEnableVertexAttribArray(i);
            gl.glVertexAttribPointer(i,parts[i].size,parts[i].type,GL_FALSE,sizeof(Plate),reinterpret_cast<void*>(parts[i].at));
            glVertexAttribDivisor(i,1);
        }
        gl.glBindVertexArray(empty);
        gl.glGenTextures(Arts,art.data());
        for(int i=0;i<Arts;++i) {
            gl.glBindTexture(GL_TEXTURE_2D,art[i]);
            const bool smooth=i>=Spill,wrap=i==Plane || i>=Round;
            gl.glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,smooth?GL_LINEAR:GL_NEAREST);
            gl.glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,
                               i==Round?GL_LINEAR_MIPMAP_LINEAR:smooth?GL_LINEAR:GL_NEAREST);
            for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T})
                gl.glTexParameteri(GL_TEXTURE_2D,key,wrap?GL_REPEAT:GL_CLAMP_TO_EDGE);
        }
        const int sizes_[][2]{{1120,928},{560,464},{560,464},{140,116},{140,116}};
        for(int i=0;i<5;++i) shadow[i]=surface(sizes_[i][0],sizes_[i][1],GL_R8,GL_UNSIGNED_BYTE);
    } catch(...) {release();throw;}
}
FieldView::~FieldView() {release();}
void FieldView::release() {
    for(auto& p:programs) if(p.id) gl.glDeleteProgram(p.id);
    for(auto id:{empty,pieces}) if(id) gl.glDeleteVertexArrays(1,&id);
    if(buffer) gl.glDeleteBuffers(1,&buffer);
    gl.glDeleteTextures(Arts,art.data());
    for(auto& s:shadow) drop(s);
    for(auto& s:glow) drop(s);
    if(many) gl.glDeleteFramebuffers(1,&many);
    for(auto id:{samples,depths}) if(id) gl.glDeleteRenderbuffers(1,&id);
}
void FieldView::drop(Surface& s) {
    if(s.target) gl.glDeleteFramebuffers(1,&s.target);
    if(s.texture) gl.glDeleteTextures(1,&s.texture);
    s={};
}

GLint FieldView::at(const char* name) {
    auto [it,fresh]=current->places.try_emplace(name,-1);
    if(fresh) it->second=gl.glGetUniformLocation(current->id,name);
    return it->second;
}
void FieldView::set(const char* n,float v) {gl.glUniform1f(at(n),v);}
void FieldView::set(const char* n,int v) {gl.glUniform1i(at(n),v);}
void FieldView::set(const char* n,float a,float b) {gl.glUniform2f(at(n),a,b);}
void FieldView::set(const char* n,float a,float b,float c) {gl.glUniform3f(at(n),a,b,c);}
void FieldView::set(const char* n,float a,float b,float c,float d) {gl.glUniform4f(at(n),a,b,c,d);}
void FieldView::use(Kind kind) {
    current=&programs[kind];
    gl.glUseProgram(current->id);
}
void FieldView::bind(const char* name,int unit,GLuint texture) {
    if(at(name)<0) return;
    gl.glActiveTexture(GL_TEXTURE0+unit);
    gl.glBindTexture(GL_TEXTURE_2D,texture);
    set(name,unit);
    gl.glActiveTexture(GL_TEXTURE0);
}
void FieldView::quad(int copies) {gl.glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,copies);}
void FieldView::image(Art which,int w,int h,GLint inside,GLenum format,const void* pixels) {
    gl.glBindTexture(GL_TEXTURE_2D,art[which]);
    gl.glTexImage2D(GL_TEXTURE_2D,0,inside,w,h,0,format,GL_UNSIGNED_BYTE,pixels);
}
FieldView::Surface FieldView::surface(int w,int h,GLint inside,GLenum type) {
    Surface s{0,0,w,h};
    gl.glGenTextures(1,&s.texture);
    gl.glBindTexture(GL_TEXTURE_2D,s.texture);
    for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_LINEAR);
    for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_CLAMP_TO_EDGE);
    gl.glTexImage2D(GL_TEXTURE_2D,0,inside,w,h,0,GL_RGBA,type,nullptr);
    gl.glGenFramebuffers(1,&s.target);
    gl.glBindFramebuffer(GL_FRAMEBUFFER,s.target);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.texture,0);
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE) return s;
    drop(s);
    throw std::runtime_error("Incomplete exploration surface");
}
// The picture before the glow, with depth and several samples, then the
// merged one and its smaller copies. All follow the size on screen.
void FieldView::sizes(int w,int h,int count_) {
    if(w==width && h==height && count_==sampling) return;
    width=height=0;
    for(auto& s:glow) drop(s);
    glow.clear();
    if(!many) {
        gl.glGenFramebuffers(1,&many);
        gl.glGenRenderbuffers(1,&samples);
        gl.glGenRenderbuffers(1,&depths);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER,many);
    gl.glBindRenderbuffer(GL_RENDERBUFFER,samples);
    gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER,count_,GL_RGBA16F,w,h);
    gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,samples);
    gl.glBindRenderbuffer(GL_RENDERBUFFER,depths);
    gl.glRenderbufferStorageMultisample(GL_RENDERBUFFER,count_,GL_DEPTH_COMPONENT24,w,h);
    gl.glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depths);
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete exploration surface");
    glow.push_back(surface(w,h,GL_RGBA16F,GL_HALF_FLOAT));
    if(count_) for(int i=0,a=w,b=h;i<5;++i) {
        a=std::max(2,a>>1);b=std::max(2,b>>1);
        glow.push_back(surface(a,b,GL_R11F_G11F_B10F,GL_HALF_FLOAT));
    }
    width=w;height=h;sampling=count_;
}

// Send only what changed since the last picture.
void FieldView::send(const FieldPicture& p) {
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    image(Inks,64,1,GL_RGBA8,GL_BGRA,p.palette.data());
    if(shape!=p.shape || !count) {
        shape=p.shape;
        image(Drawn,FieldPicture::width,FieldPicture::height,GL_R8,GL_RED,p.raised.data());
        image(Floor,FieldPicture::width,FieldPicture::height,GL_R8,GL_RED,p.ground.data());
        image(Spill,FieldPicture::width/4,FieldPicture::height/4,GL_RGBA8,GL_RGBA,spilled(p).data());
        gl.glBindBuffer(GL_ARRAY_BUFFER,buffer);
        // One plate that nobody sees keeps the buffer valid on empty ground.
        const Plate nothing{};
        count=GLsizei(std::max<std::size_t>(1,p.plates.size()));
        gl.glBufferData(GL_ARRAY_BUFFER,count*sizeof(Plate),p.plates.empty()?&nothing:p.plates.data(),GL_DYNAMIC_DRAW);
    }
    auto look=p.cover_shape;
    const bool overhead=p.kind==FieldPicture::Pipes || p.kind==FieldPicture::Haze;
    if(overhead) for(auto c:p.palette) look=(look^c)*0xff51afd7ed558ccdu,look^=look>>32;
    const bool plane=cover!=p.cover_shape;
    if(plane) {
        cover=p.cover_shape;
        image(Plane,512,256,GL_R8,GL_RED,p.cover.data());
    }
    if(overhead && (plane || cover_look!=look)) {
        std::vector<std::uint32_t> color(512*256);
        for(std::size_t i=0;i<color.size();++i) if(const auto ink=p.cover[i]&63) color[i]=p.palette[ink]|0xff000000u;
        image(Round,512,256,GL_RGBA8,GL_BGRA,color.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        if(plane && p.kind==FieldPicture::Pipes) image(Relief,512,256,GL_RGBA8,GL_RGBA,rounded(p.cover).data());
    }
    cover_look=look;
    // Shelves of figures, with an empty line between them.
    int x=0,y=0,tall=0;
    std::size_t n=0;
    for(const auto& f:p.figures) {
        if(x+f.w>512) {x=0;y+=tall+1;tall=0;}
        where[n]={0,-1};
        if(f.w<=512 && y+f.h<=256) {
            for(int j=0;j<f.h;++j) std::copy_n(&f.ink[j*f.w],f.w,&people[512*(y+j)+x]);
            where[n]={x,y};
            x+=f.w;tall=std::max(tall,f.h);
        }
        ++n;
    }
    image(People,512,256,GL_R8,GL_RED,people.data());
}

void FieldView::draw(const FieldPicture& p,const Frame& f,GLuint screen) {
    // How much each place leans, how dark its shadows are, and the color
    // and glow of its light. Bigger scenes need less.
    struct Look {float lean,cast,corners,face,glow,bloom,edges;std::array<float,3> tint;};
    constexpr Look looks[]{
        {.70f,.44f,.42f,.70f,.35f,.14f,.14f,{1.f,1.02f,1.06f}},
        {.42f,.42f,.42f,.62f,0.f,.04f,.10f,{1.04f,1.03f,1.f}},
        {.55f,.42f,.42f,.66f,0.f,.06f,.14f,{1.02f,1.02f,1.02f}},
        {.50f,.42f,.42f,.62f,0.f,.04f,.10f,{1.02f,1.02f,1.03f}},
        {.40f,.40f,.40f,.60f,0.f,.04f,.10f,{1.04f,1.03f,1.f}}};
    const auto& look=looks[p.scale];
    const float k=f.depth,mx=p.x+160.f,my=p.y+112.f;
    sizes(f.dest.w,f.dest.h,f.high?4:0);
    send(p);
    gl.glBindVertexArray(empty);
    gl.glDisable(GL_BLEND);
    auto place=[&](const Standing& s) {set("place",float(p.x+s.x),float(p.y+s.y),float(s.w),float(s.h));};
    // Shadows first. They only depend on where the screen is.
    if(k>0) {
        gl.glBindFramebuffer(GL_FRAMEBUFFER,shadow[0].target);
        gl.glViewport(0,0,shadow[0].width,shadow[0].height);
        glClearColor(0,0,0,0);
        glClear(GL_COLOR_BUFFER_BIT);
        use(Cast);
        set("middle",mx,my);
        bind("art",0,art[Drawn]);
        gl.glBindVertexArray(pieces);
        quad(count);
        gl.glBindVertexArray(empty);
        use(CastFigure);
        set("middle",mx,my);
        bind("art",0,art[People]);
        for(std::size_t i=0;i<p.figures.size();++i) {
            if(where[i][1]<0) continue;
            place(p.figures[i]);
            set("from",float(where[i][0]),float(where[i][1]));
            quad();
        }
        use(Blur);
        const struct {int from,to;float x,y;} steps[]{{0,1,.55f/560,0},{1,2,0,.55f/464},{2,3,1.5f/140,0},{3,4,0,1.5f/116}};
        for(const auto& s:steps) {
            if(!f.high && s.from==2) break;
            const auto& to=shadow[s.to];
            gl.glBindFramebuffer(GL_FRAMEBUFFER,to.target);
            gl.glViewport(0,0,to.width,to.height);
            bind("art",0,shadow[s.from].texture);
            set("pixel",s.x,s.y);
            quad();
        }
    }

    gl.glBindFramebuffer(GL_FRAMEBUFFER,many);
    gl.glViewport(0,0,width,height);
    const auto back=p.backdrop;
    glDepthMask(GL_TRUE);
    glClearColor((back>>16&255)/255.f,(back>>8&255)/255.f,(back&255)/255.f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    if(p.kind==FieldPicture::Under) {
        use(Sheet);
        bind("art",0,art[Plane]);
        bind("inks",1,art[Inks]);
        set("plane",float(p.cover_x),float(p.cover_y));
        quad();
    }
    const bool pipes=p.kind==FieldPicture::Pipes;
    const Standing* first=nullptr;
    for(const auto& s:p.figures) if(s.leader) {first=&s;break;}
    auto world=[&](Kind kind,GLuint picture) {
        use(kind);
        set("middle",mx,my);
        set("lean",look.lean*k);
        bind("art",0,picture);
        bind("inks",1,art[Inks]);
        bind("shade_near",2,shadow[2].texture);
        bind("shade_wide",3,shadow[4].texture);
        bind("pipes",4,art[Round]);
        bind("spill",5,art[Spill]);
        set("k",k);
        set("shade",look.cast*k);
        set("tint",look.tint[0],look.tint[1],look.tint[2]);
        set("face",look.face);
        set("corners",f.high?look.corners*k:0.f);
        set("overhead",pipes?.40f*k:0.f);
        set("glow",look.glow);
        set("emit",.06f);
        set("plane",float(p.cover_x),float(p.cover_y));
        set("region",ground_w,ground_h);
        set("leader",first?float(p.x+first->x+8):0.f,first?float(p.y+first->y+24):0.f,first && p.scale==FieldPicture::Indoors?.08f:0.f);
    };
    world(Ground,art[Drawn]);
    if(p.liquid) {
        set("sunk",7.f);
        quad();
    }
    bind("art",0,art[Floor]);
    set("sunk",0.f);
    quad();
    gl.glDisable(GL_BLEND);
    gl.glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    auto solids=[&](bool only) {
        world(Solid,art[Drawn]);
        set("lamps",p.lamps?46.f:-1.f,p.lamps?47.f:-1.f);
        set("only",only?1.f:0.f);
        gl.glBindVertexArray(pieces);
        quad(count);
        gl.glBindVertexArray(empty);
    };
    solids(false);
    // Figures go over everything except what the cartridge marks to cover
    // them. Back to front, in the console's own order.
    glDepthMask(GL_FALSE);
    for(const bool high:{false,true}) {
        gl.glDisable(GL_DEPTH_TEST);
        world(Figure,art[People]);
        for(std::size_t i=p.figures.size();i-->0;) {
            if(where[i][1]<0 || p.figures[i].high!=high) continue;
            place(p.figures[i]);
            set("from",float(where[i][0]),float(where[i][1]));
            set("order",.02f);
            quad();
        }
        gl.glEnable(GL_DEPTH_TEST);
        if(!high) solids(true);
    }
    glDepthMask(GL_TRUE);
    gl.glDisable(GL_DEPTH_TEST);
    if(pipes || p.kind==FieldPicture::Haze) {
        gl.glEnable(GL_BLEND);
        use(Cover);
        bind("pipes",0,art[Round]);
        bind("relief",1,art[Relief]);
        // Haze and leaves are flat, in their own place and without a shadow.
        const int layers=k<=0 || !pipes?1:f.high?10:4;
        set("layers",float(layers));
        set("thick",pipes?3.5f*k:0.f);
        set("plane",float(p.cover_x),float(p.cover_y));
        set("k",k);
        set("tint",look.tint[0],look.tint[1],look.tint[2]);
        set("soft",pipes && f.high?.35f*k:0.f);
        set("round_",pipes?.55f*k:0.f);
        quad(layers);
        gl.glDisable(GL_BLEND);
    }

    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER,many);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER,glow[0].target);
    gl.glBlitFramebuffer(0,0,width,height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    const bool shining=f.high && k>0;
    if(shining) {
        use(Down);
        for(std::size_t i=1;i<glow.size();++i) {
            const auto &from=glow[i-1],&to=glow[i];
            gl.glBindFramebuffer(GL_FRAMEBUFFER,to.target);
            gl.glViewport(0,0,to.width,to.height);
            bind("art",0,from.texture);
            set("pixel",1.f/from.width,1.f/from.height);
            set("threshold",i==1?.8f:0.f);
            quad();
        }
        use(Up);
        gl.glEnable(GL_BLEND);
        gl.glBlendFunc(GL_ONE,GL_ONE);
        for(std::size_t i=glow.size()-1;i>1;--i) {
            const auto &from=glow[i],&to=glow[i-1];
            gl.glBindFramebuffer(GL_FRAMEBUFFER,to.target);
            gl.glViewport(0,0,to.width,to.height);
            bind("art",0,from.texture);
            set("pixel",1.f/from.width,1.f/from.height);
            quad();
        }
        gl.glDisable(GL_BLEND);
    }
    gl.glBindFramebuffer(GL_FRAMEBUFFER,screen);
    gl.glViewport(f.dest.x,f.height-f.dest.y-f.dest.h,f.dest.w,f.dest.h);
    use(Final);
    bind("art",0,glow[0].texture);
    bind("bloom",1,shining?glow[1].texture:glow[0].texture);
    set("k",k);
    set("blooming",shining?look.bloom:0.f);
    set("edges",look.edges);
    quad();
}
} // namespace psii::app
