// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/battle_view.h"
#include "app/field_view.h"
#include "app/gl.h"
#include "app/tube.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace psii::app {
namespace {
// The version of the current context, 33 for OpenGL 3.3. Zero before 3.0.
int gl_version() {
    GLint major{},minor{};
    if(const auto get=reinterpret_cast<decltype(&::glGetIntegerv)>(SDL_GL_GetProcAddress("glGetIntegerv"))) {
        get(GL_MAJOR_VERSION,&major);
        get(GL_MINOR_VERSION,&minor);
    }
    return major*10+minor;
}
SDL_Renderer* create_es(SDL_Window* window) {
    // SDL keeps a version 3 request only for a window that already has OpenGL.
    // Its first try gives one that has, with version 2.
    for(int i=0;i<2;++i) {
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
        for(auto part:{SDL_GL_RED_SIZE,SDL_GL_GREEN_SIZE,SDL_GL_BLUE_SIZE}) SDL_GL_SetAttribute(part,8);
        SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,"opengles2",SDL_HINT_OVERRIDE);
        auto* made=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED);
        SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
        SDL_GL_ResetAttributes();
        SDL_RendererInfo info{};
        if(!made) return nullptr;
        if(!SDL_GetRendererInfo(made,&info) && std::string_view(info.name)=="opengles2" && gl_version()>=30) return made;
        SDL_DestroyRenderer(made);
    }
    SDL_SetError("OpenGL ES 3 is not available");
    return nullptr;
}
SDL_Renderer* create_opengl(SDL_Window* window,bool watched) {
    SDL_GL_ResetAttributes();
    if(watched) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,SDL_GL_CONTEXT_ROBUST_ACCESS_FLAG);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION,SDL_GL_CONTEXT_RESET_LOSE_CONTEXT);
    }
    // Override also beats an environment variable. Resetting the hint
    // afterwards gives the player's own choice back to Standard.
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER,"opengl",SDL_HINT_OVERRIDE);
    auto* made=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED);
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    SDL_GL_ResetAttributes();
    SDL_RendererInfo info{};
    // The hint is a preference. SDL can succeed with another driver.
    if(made && (SDL_GetRendererInfo(made,&info) || std::string_view(info.name)!="opengl")) {
        SDL_DestroyRenderer(made);
        SDL_SetError("OpenGL renderer unavailable");
        return nullptr;
    }
    return made;
}
// Ask to be told about a driver reset. SDL reports none for OpenGL, so
// without this the window could freeze unnoticed. SDL then names version 2.1
// in its request, and a driver may refuse it or give exactly that. A plain
// request names no version and gets the newest one.
SDL_Renderer* create_opengl(SDL_Window* window) {
    if(mobile) return create_es(window);
    if(auto* made=create_opengl(window,true)) {
        if(gl_version()>=33) return made;
        SDL_DestroyRenderer(made);
    }
    return create_opengl(window,false);
}
// A driver chosen in the environment beats the software flag. Only then
// ask by index, since SDL also stops batching commands when it gets one.
SDL_Renderer* create_software(SDL_Window* window) {
    const char* chosen=SDL_GetHint(SDL_HINT_RENDER_DRIVER);
    if(!chosen || !*chosen) return SDL_CreateRenderer(window,-1,SDL_RENDERER_SOFTWARE);
    SDL_RendererInfo info{};
    for(int i=0;i<SDL_GetNumRenderDrivers();++i)
        if(!SDL_GetRenderDriverInfo(i,&info) && std::string_view(info.name)=="software")
            return SDL_CreateRenderer(window,i,SDL_RENDERER_SOFTWARE);
    SDL_SetError("Software renderer unavailable");
    return nullptr;
}

constexpr const char* vertex_source=R"(#version 330 core
void main() {
    // One triangle that covers the window.
    vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.;
    gl_Position=vec4(p,0,1);
}
)";
// Integer arithmetic keeps every enlarged pixel identical to SDL's copy.
constexpr const char* fragment_source=R"(#version 330 core
uniform sampler2D picture;
uniform ivec4 dest;
uniform int height;
out vec4 color;
void main() {
    ivec2 at=ivec2(gl_FragCoord.x,float(height)-gl_FragCoord.y)-dest.xy;
    bool inside=all(greaterThanEqual(at,ivec2(0))) && all(lessThan(at,dest.zw));
    color=vec4(inside?texelFetch(picture,at*ivec2(320,224)/dest.zw,0).rgb:vec3(0),1);
}
)";
} // namespace

SDL_Renderer* create_renderer(SDL_Window* window,Backend kind) {
    if(kind==Backend::Shaders) return create_opengl(window);
    if(kind==Backend::Software) return create_software(window);
    return SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED);
}

struct ShaderPass::Pass:Gl {
    GLuint program{},vertices{},picture{},many{},one{},samples{},resolved{};
    GLint dest{},height_at{};
    int width{},height{},sampling{};
    bool watched{};                 // the driver tells when it resets
    bool fine=true;                 // four samples of floating point color work
    std::unique_ptr<BattleView> battle;
    std::unique_ptr<FieldView> field;
    std::unique_ptr<TubeView> glass;

    // Four samples of floating point color, then one of the same format,
    // since OpenGL 3.3 only merges samples between equal formats. The last
    // copy converts to the window. Both follow the output size. Without
    // samples (a count of 0) everything is drawn into the second one.
    void surfaces(int w,int h,int count) {
        if(w==width && h==height && count==sampling) return;
        width=height=0;
        bool first=true;
        if(count) {
            glBindFramebuffer(GL_FRAMEBUFFER,many);
            glBindRenderbuffer(GL_RENDERBUFFER,samples);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER,count,GL_RGBA16F,w,h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,samples);
            first=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        }
        glBindFramebuffer(GL_FRAMEBUFFER,one);
        glBindTexture(GL_TEXTURE_2D,resolved);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_HALF_FLOAT,nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,resolved,0);
        if(!first || glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete drawing surface");
        width=w;
        height=h;
        sampling=count;
    }
    // High also needs depth with the samples and a smaller format for the glow.
    bool extras() {
        GLuint depth{},glow{};
        glGenRenderbuffers(1,&depth);
        glBindRenderbuffer(GL_RENDERBUFFER,depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT24,width,height);
        glBindFramebuffer(GL_FRAMEBUFFER,many);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        bool good=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,0);
        glDeleteRenderbuffers(1,&depth);
        glGenTextures(1,&glow);
        glBindTexture(GL_TEXTURE_2D,glow);
        glTexImage2D(GL_TEXTURE_2D,0,GL_R11F_G11F_B10F,width,height,0,GL_RGB,GL_HALF_FLOAT,nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER,one);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,glow,0);
        good&=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,resolved,0);
        glDeleteTextures(1,&glow);
        return good;
    }
    void release() {
        if(!SDL_GL_MakeCurrent(window,context)) {
            battle.reset();
            field.reset();
            glass.reset();
            if(program) glDeleteProgram(program);
            if(vertices) glDeleteVertexArrays(1,&vertices);
            if(spare) glDeleteBuffers(1,&spare);
            if(picture) glDeleteTextures(1,&picture);
            const GLuint frames[]{many,one};
            glDeleteFramebuffers(2,frames);
            if(samples) glDeleteRenderbuffers(1,&samples);
            if(resolved) glDeleteTextures(1,&resolved);
        }
    }
    explicit Pass(SDL_Renderer* r):Gl(r) {
        GLint notice{};
        clean();
        const int version=context?gl_version():0;
        if(version<(es?30:33)) throw std::runtime_error(std::string(es?"OpenGL ES 3":"OpenGL 3.3")+" is not available. The driver offers "+
            (version?std::to_string(version/10)+'.'+std::to_string(version%10):std::string("an older version")));
        clean();
        glGetIntegerv(GL_RESET_NOTIFICATION_STRATEGY_ARB,&notice);
        clean();
        for(auto name:{"glGetGraphicsResetStatus","glGetGraphicsResetStatusARB"})
            if(!reset_status) reset_status=reinterpret_cast<PFNGLGETGRAPHICSRESETSTATUSARBPROC>(SDL_GL_GetProcAddress(name));
        // Many drivers, AMD's on Windows among them, cannot. The drawing is the
        // same. Only the recovery from a reset is missing.
        watched=notice==GL_LOSE_CONTEXT_ON_RESET_ARB && reset_status;
        try {
            Borrow state(*this);
            program=link(vertex_source,fragment_source);
            dest=glGetUniformLocation(program,"dest");
            height_at=glGetUniformLocation(program,"height");
            glUseProgram(program);
            glUniform1i(glGetUniformLocation(program,"picture"),0);
            glGenBuffers(1,&spare);
            glBindBuffer(GL_ARRAY_BUFFER,spare);
            glBufferData(GL_ARRAY_BUFFER,4*sizeof(float),std::array<float,4>{}.data(),GL_STATIC_DRAW);
            vertices=no_vertices();
            glGenFramebuffers(1,&many);
            glGenFramebuffers(1,&one);
            glGenRenderbuffers(1,&samples);
            for(auto* id:{&resolved,&picture}) {
                glGenTextures(1,id);
                glBindTexture(GL_TEXTURE_2D,*id);
                for(auto key:{GL_TEXTURE_MIN_FILTER,GL_TEXTURE_MAG_FILTER})
                    glTexParameteri(GL_TEXTURE_2D,key,id==&picture?GL_NEAREST:GL_LINEAR);
                for(auto key:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D,key,GL_CLAMP_TO_EDGE);
            }
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,320,224,0,argb(),words(),nullptr);
            swapped();
            int w{},h{};
            if(SDL_GetRendererOutputSize(renderer,&w,&h)) throw std::runtime_error(SDL_GetError());
            // A whole window of samples is a lot of memory on a phone, where
            // the scenes are smaller. Only ask whether it can have them.
            if(!es) surfaces(w,h,4);
            else try {
                surfaces(16,16,4);
                const bool good=extras();
                fine=clean() && good;
            } catch(const std::runtime_error&) {fine=false;}
            if(!fine) {
                clean();
                surfaces(16,16,0);
            }
            if(!clean()) throw std::runtime_error("OpenGL setup failed");
        } catch(...) {release();throw;}
    }
    ~Pass() {release();}
    bool lost() {return watched && reset_status()!=GL_NO_ERROR;}

    // SDL batches its commands. Send the ones that came first, then leave
    // every state as it was. False means the screen cannot be trusted.
    template<class Work>
    bool run(Work work) {
        int w{},h{};
        if(SDL_RenderFlush(renderer) || SDL_GL_MakeCurrent(window,context) ||
           lost() || SDL_GetRendererOutputSize(renderer,&w,&h)) return false;
        if(w<1 || h<1) return true;
        // An error left by SDL belongs to SDL. Judge only this pass.
        clean();
        try {
            Borrow state(*this);
            glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            for(auto key:{GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS}) glPixelStorei(key,0);
            if(!es) glPixelStorei(GL_UNPACK_SWAP_BYTES,0);
            glViewport(0,0,w,h);
            glBindVertexArray(vertices);
            work(w,h,GLuint(state.drawn));
        } catch(const std::exception& e) {
            SDL_SetError("%s",e.what());
            return false;
        }
        if(clean() && !lost()) return true;
        SDL_SetError("OpenGL pass failed");
        return false;
    }
    // A phone may still refuse the full size of what it accepted in small.
    // Light needs less, so draw that instead of losing the 3D.
    template<class Draw>
    bool lighter(bool high,Draw draw) {
        high&=fine;
        if(draw(high)) return true;
        if(!es || !high || lost()) return false;
        fine=false;
        return draw(false);
    }
    void merge(int w,int h) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER,many);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,one);
        glBlitFramebuffer(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        forget(GL_READ_FRAMEBUFFER,{GL_COLOR_ATTACHMENT0});
    }
};

ShaderPass::ShaderPass(SDL_Renderer* renderer):gl(std::make_unique<Pass>(renderer)) {}
ShaderPass::~ShaderPass()=default;

bool ShaderPass::fine() const {
    return gl->fine;
}
std::string ShaderPass::driver() const {
    const auto text=[&](GLenum key) {
        const auto* s=reinterpret_cast<const char*>(gl->glGetString(key));
        return std::string(s?s:"unknown");
    };
    return text(GL_RENDERER)+", "+text(GL_VERSION);
}
bool ShaderPass::lost() {
    return gl->lost();
}

bool ShaderPass::draw(std::span<const std::uint32_t,320*224> pixels,SDL_Rect dest) {
    auto& g=*gl;
    return g.run([&](int w,int h,GLuint screen) {
        g.surfaces(w,h,g.es?0:4);
        g.glBindTexture(GL_TEXTURE_2D,g.picture);
        g.glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,224,g.argb(),g.words(),pixels.data());
        g.glBindFramebuffer(GL_FRAMEBUFFER,g.sampling?g.many:g.one);
        g.glUseProgram(g.program);
        g.glUniform4i(g.dest,dest.x,dest.y,dest.w,dest.h);
        g.glUniform1i(g.height_at,h);
        g.glDrawArrays(GL_TRIANGLES,0,3);
        // Two steps: merge the samples, then convert for the window.
        if(g.sampling) g.merge(w,h);
        g.glBindFramebuffer(GL_READ_FRAMEBUFFER,g.one);
        g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER,screen);
        g.glBlitFramebuffer(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    });
}

bool ShaderPass::draw(const Stage& stage,SDL_Rect dest,float depth,bool high,std::optional<SDL_Rect> room) {
    auto& g=*gl;
    return g.lighter(high,[&](bool best) {return g.run([&](int w,int h,GLuint screen) {
        if(!g.battle) g.battle=std::make_unique<BattleView>(g);
        const auto all=room.value_or(SDL_Rect{0,0,w,h});
        const double s=scene_limit?std::min(1.,double(scene_limit)/dest.h):1;
        auto place=[&](int v) {return int(std::lround(v*s));};
        auto size=[&](int v) {return std::max(1,place(v));};
        const BattleView::Frame frame{size(all.w),size(all.h),
            {place(dest.x-all.x),place(dest.y-all.y),size(dest.w),size(dest.h)},depth,best,
            {all.x,h-all.y-all.h,all.w,all.h}};
        g.surfaces(frame.width,frame.height,best?4:0);
        g.glBindFramebuffer(GL_FRAMEBUFFER,best?g.many:g.one);
        g.forget(GL_FRAMEBUFFER,{GL_COLOR_ATTACHMENT0});
        g.glViewport(0,0,frame.width,frame.height);
        g.battle->scene(stage,frame);
        if(best) g.merge(frame.width,frame.height);
        g.battle->finish(stage,frame,g.resolved,screen);
    });});
}

bool ShaderPass::draw(const FieldPicture& picture,SDL_Rect dest,float depth,bool high) {
    auto& g=*gl;
    return g.lighter(high,[&](bool best) {return g.run([&](int w,int h,GLuint screen) {
        if(!g.field) g.field=std::make_unique<FieldView>(g);
        g.field->draw(picture,{w,h,dest,depth,best},screen);
    });});
}

bool ShaderPass::tube(std::span<const std::uint32_t,320*224> pixels,SDL_Rect dest,bool television) {
    auto& g=*gl;
    return g.run([&](int w,int h,GLuint screen) {
        if(!g.glass) g.glass=std::make_unique<TubeView>(g);
        g.glBindTexture(GL_TEXTURE_2D,g.picture);
        g.glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,224,g.argb(),g.words(),pixels.data());
        g.glass->flat(g.picture,{w,h,dest,television,false},screen);
    });
}

bool ShaderPass::tube(SDL_Rect dest,bool television,bool whole) {
    auto& g=*gl;
    return g.run([&](int w,int h,GLuint screen) {
        if(!g.glass) g.glass=std::make_unique<TubeView>(g);
        g.glass->scene({w,h,dest,television,whole},screen);
    });
}
} // namespace psii::app
