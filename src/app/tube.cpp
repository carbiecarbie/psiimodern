// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/tube.h"
#include <algorithm>
#include <cmath>

namespace psii::app {
namespace {
constexpr const char* cover=R"(#version 330 core
void main() {gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}
)";
// Each game line becomes a continuous wave, nearly as wide as the output. Color
// has less detail than brightness, as in a video cable. The result is light.
constexpr const char* signal_source=R"(#version 330 core
uniform sampler2D source;
uniform vec4 area;      // the picture inside the source: corner and size
uniform vec2 grid;      // game pixels across, lines down
uniform float columns;
uniform vec2 spread;    // softness of brightness and of color, in game pixels
uniform int scene;
out vec4 color;
vec3 split(vec3 c) {
    return vec3(dot(c,vec3(.299,.587,.114)),dot(c,vec3(.596,-.274,-.322)),dot(c,vec3(.211,-.523,.312)));
}
void main() {
    vec2 at=gl_FragCoord.xy;
    float x=at.x/columns*grid.x;
    vec3 sum=vec3(0),weight=vec3(0),wide=-.5/vec3(spread.x*spread.x,vec2(spread.y*spread.y));
    if(scene==0) for(int i=-3;i<=3;++i) {
        float p=floor(x)+.5+float(i),d=p-x;
        vec3 c=texelFetch(source,ivec2(clamp(p,.5,grid.x-.5),at.y),0).rgb,w=exp(wide*d*d);
        sum+=split(c)*w;weight+=w;
    }
    // A 3D scene has many rows and columns for each game pixel. Average
    // them as light, or its small bright details would grow dark.
    else for(int i=-4;i<=4;++i) {
        float d=float(i)*.5;
        vec3 c=vec3(0),w=exp(wide*d*d);
        for(int j=0;j<4;++j) {
            vec2 u=vec2(clamp(x+d,0.,grid.x),at.y+(float(j)-1.5)*.25)/grid;
            c+=pow(texture(source,area.xy+area.zw*u).rgb,vec3(2.2));
        }
        sum+=split(c*.25)*w;weight+=w;
    }
    vec3 s=sum/weight;
    vec3 rgb=max(vec3(s.x+.956*s.y+.621*s.z,s.x-.272*s.y-.647*s.z,s.x-1.106*s.y+1.703*s.z),0.);
    color=vec4(scene==0?pow(min(rgb,1.),vec3(2.2)):rgb,1);
}
)";
// Light scattered inside the glass, in a very small picture. Runs twice.
constexpr const char* scatter_source=R"(#version 330 core
uniform sampler2D source;
uniform vec2 size,axis;
out vec4 color;
void main() {
    vec2 uv=gl_FragCoord.xy/size;
    vec3 s=vec3(0);
    float t=0.;
    for(int i=-6;i<=6;++i) {
        float w=exp(-.5*float(i*i)/6.25)*(1.-float(i*i)/49.); // no edge where it ends
        s+=w*texture(source,uv+axis*float(i)/size).rgb;
        t+=w;
    }
    color=vec4(s/t,1);
}
)";
// The beam draws every line and the phosphors split it. Neither changes the
// average light, so there is nothing to brighten afterwards.
constexpr const char* beam_source=R"(#version 330 core
uniform sampler2D signal,glow;
uniform vec4 dest;      // the lines in output pixels, y down
uniform float height,lines;
uniform vec2 beam;      // thickness for dark and for bright light, in lines
uniform vec3 mask;      // strength of the stripes and slots, stripe period in pixels
uniform float halo;
out vec4 color;
void main() {
    vec2 uv=(vec2(gl_FragCoord.x,height-gl_FragCoord.y)-dest.xy)/dest.zw;
    if(any(lessThan(uv,vec2(0))) || any(greaterThan(uv,vec2(1)))) {color=vec4(0,0,0,1);return;}
    float y=uv.y*lines,first=floor(y)-1.,pixel=lines/dest.w;
    vec3 light=vec3(0);
    for(int i=0;i<3;++i) {
        float line=first+float(i),d=y-line-.5;
        if(line<0. || line>=lines) continue;
        vec3 c=textureLod(signal,vec2(uv.x,(line+.5)/lines),0.).rgb;
        // One output pixel covers part of a line. Its size joins the beam's,
        // so sizes that are not whole multiples give no bands.
        vec3 s=mix(vec3(beam.x),vec3(beam.y),sqrt(min(c,1.))),v=s*s+pixel*pixel/12.;
        light+=c*exp(-.5*d*d/v)/sqrt(6.2831853*v);
    }
    light=mix(light,textureLod(glow,uv,0.).rgb,halo);
    vec2 at=gl_FragCoord.xy;
    vec3 stripe=cos(6.2831853*(at.x/mask.z-vec3(1,3,5)/6.));
    float slot=cos(6.2831853*(at.y/(mask.z*3.)+.5*mod(floor(at.x/mask.z),2.)));
    // A bright phosphor has no room left to shine more. The pattern fades there.
    vec3 room=clamp((1./max(light,vec3(1e-3))-1.)/(mask.x+mask.y+1e-4),0.,1.);
    light*=1.+(mask.x*stripe+mask.y*slot)*room;
    color=vec4(pow(clamp(light,0.,1.),vec3(1./2.2)),1);
}
)";
} // namespace

TubeView::TubeView(Gl& g):gl(g) {
    try {
        signal=gl.link(cover,signal_source);
        scatter=gl.link(cover,scatter_source);
        beam=gl.link(cover,beam_source);
        gl.glUseProgram(beam);
        gl.glUniform1i(gl.glGetUniformLocation(beam,"glow"),1);
        for(auto& s:glow) size(s,160,112,GL_RGBA16F);
    } catch(...) {release();throw;}
}
TubeView::~TubeView() {release();}
void TubeView::release() {
    for(auto* s:{&copy,&lines,&glow[0],&glow[1]}) {
        if(s->target) gl.glDeleteFramebuffers(1,&s->target);
        if(s->texture) gl.glDeleteTextures(1,&s->texture);
        *s={};
    }
    for(auto id:{signal,scatter,beam}) if(id) gl.glDeleteProgram(id);
}
void TubeView::size(Surface& s,int w,int h,GLint inside) {
    if(s.width==w && s.height==h) return;
    s.width=s.height=0;
    if(!s.texture) gl.glGenTextures(1,&s.texture);
    gl.glBindTexture(GL_TEXTURE_2D,s.texture);
    for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_LINEAR);
    for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T}) gl.glTexParameteri(GL_TEXTURE_2D,key,GL_CLAMP_TO_EDGE);
    gl.glTexImage2D(GL_TEXTURE_2D,0,inside,w,h,0,GL_RGBA,inside==GL_RGBA8?GL_UNSIGNED_BYTE:GL_HALF_FLOAT,nullptr);
    if(!s.target) gl.glGenFramebuffers(1,&s.target);
    gl.glBindFramebuffer(GL_FRAMEBUFFER,s.target);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.texture,0);
    if(gl.glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete tube surface");
    s.width=w;
    s.height=h;
}
void TubeView::flat(GLuint picture,const Frame& f,GLuint screen) {draw(picture,f,screen,false);}
void TubeView::scene(const Frame& f,GLuint screen) {
    size(copy,f.width,f.height,GL_RGBA8);
    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER,screen);
    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER,copy.target);
    gl.glBlitFramebuffer(0,0,f.width,f.height,0,0,f.width,f.height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    draw(copy.texture,f,screen,true);
}
void TubeView::draw(GLuint source,const Frame& f,GLuint screen,bool scene) {
    // Lines that continue into the borders keep the height and the place
    // of the picture's own, so nothing jumps when a battle fills the window.
    const float across=f.dest.w/320.f,down=f.dest.h/224.f;
    auto border=[&](int pixels,float cell) {return f.whole?int(std::ceil(std::max(0,pixels)/cell)):0;};
    const int left=border(f.dest.x,across),above=border(f.dest.y,down);
    const int columns=320+left+border(f.width-f.dest.x-f.dest.w,across),rows=224+above+border(f.height-f.dest.y-f.dest.h,down);
    const float x=f.dest.x-left*across,y=f.dest.y-above*down,w=columns*across,h=rows*down;
    // Six samples describe this soft wave. More would only cost time in 4K.
    size(lines,std::max(1,std::min(int(std::lround(w)),columns*6)),rows,GL_RGBA16F);
    GLuint program{};
    auto at=[&](const char* name) {return gl.glGetUniformLocation(program,name);};
    auto pass=[&](const Surface& to,GLuint from) {
        gl.glBindFramebuffer(GL_FRAMEBUFFER,to.target);
        gl.glViewport(0,0,to.width,to.height);
        gl.glBindTexture(GL_TEXTURE_2D,from);
        gl.glDrawArrays(GL_TRIANGLES,0,3);
    };
    const bool tv=f.television;
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glUseProgram(program=signal);
    gl.glUniform4f(at("area"),x/f.width,1-y/f.height,w/f.width,-h/f.height);
    gl.glUniform2f(at("grid"),float(columns),float(rows));
    gl.glUniform1f(at("columns"),float(lines.width));
    // A line in 3D can be thinner than a game pixel. With the full softness
    // its color would leave it and only gray would stay.
    gl.glUniform2f(at("spread"),tv?.55f:.40f,!tv?.40f:scene?.75f:1.3f);
    gl.glUniform1i(at("scene"),scene);
    pass(lines,source);

    gl.glUseProgram(program=scatter);
    gl.glUniform2f(at("size"),160,112);
    gl.glUniform2f(at("axis"),1,0);
    pass(glow[0],lines.texture);
    gl.glUniform2f(at("axis"),0,1);
    pass(glow[1],glow[0].texture);

    // Below four output rows per line there is no room for phosphors.
    const float fade=std::clamp((down-2)/2,0.f,1.f);
    gl.glUseProgram(program=beam);
    gl.glUniform4f(at("dest"),x,y,w,h);
    gl.glUniform1f(at("height"),float(f.height));
    gl.glUniform1f(at("lines"),float(rows));
    gl.glUniform2f(at("beam"),tv?.27f:.23f,tv?.44f:.40f);
    gl.glUniform3f(at("mask"),(tv?.38f:.34f)*fade,tv?.16f*fade:0.f,std::max(3.f,std::round(f.dest.w/(tv?520.f:720.f))));
    // A 3D scene brings its own glow.
    gl.glUniform1f(at("halo"),(tv?.06f:.04f)*(scene?.5f:1.f));
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D,glow[1].texture);
    gl.glActiveTexture(GL_TEXTURE0);
    pass({0,screen,f.width,f.height},lines.texture);
}
} // namespace psii::app
