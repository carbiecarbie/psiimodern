// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/graphics.h"
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>
#include <array>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace psii::app {
// The OpenGL functions of one context, and a way to borrow it from SDL.
struct Gl {
    SDL_Renderer* renderer;
    SDL_Window* window;
    SDL_GLContext context;

    // Windows ties these addresses to one context. Load them again with
    // every pass and never keep them in static storage.
#define PSII_GL(T,name) T name=load<T>(#name)
    template<class T>
    static T load(const char* name) {
        auto p=SDL_GL_GetProcAddress(name);
        if(!p) throw std::runtime_error(std::string("Missing OpenGL function ")+name);
        return reinterpret_cast<T>(p);
    }
    PSII_GL(PFNGLCREATESHADERPROC,glCreateShader);
    PSII_GL(PFNGLSHADERSOURCEPROC,glShaderSource);
    PSII_GL(PFNGLCOMPILESHADERPROC,glCompileShader);
    PSII_GL(PFNGLGETSHADERIVPROC,glGetShaderiv);
    PSII_GL(PFNGLGETSHADERINFOLOGPROC,glGetShaderInfoLog);
    PSII_GL(PFNGLDELETESHADERPROC,glDeleteShader);
    PSII_GL(PFNGLCREATEPROGRAMPROC,glCreateProgram);
    PSII_GL(PFNGLATTACHSHADERPROC,glAttachShader);
    PSII_GL(PFNGLLINKPROGRAMPROC,glLinkProgram);
    PSII_GL(PFNGLGETPROGRAMIVPROC,glGetProgramiv);
    PSII_GL(PFNGLGETPROGRAMINFOLOGPROC,glGetProgramInfoLog);
    PSII_GL(PFNGLDELETEPROGRAMPROC,glDeleteProgram);
    PSII_GL(PFNGLUSEPROGRAMPROC,glUseProgram);
    PSII_GL(PFNGLGETUNIFORMLOCATIONPROC,glGetUniformLocation);
    PSII_GL(PFNGLUNIFORM1IPROC,glUniform1i);
    PSII_GL(PFNGLUNIFORM4IPROC,glUniform4i);
    PSII_GL(PFNGLUNIFORM1FPROC,glUniform1f);
    PSII_GL(PFNGLUNIFORM2FPROC,glUniform2f);
    PSII_GL(PFNGLUNIFORM3FPROC,glUniform3f);
    PSII_GL(PFNGLUNIFORM4FPROC,glUniform4f);
    PSII_GL(PFNGLUNIFORM3FVPROC,glUniform3fv);
    PSII_GL(PFNGLUNIFORM4FVPROC,glUniform4fv);
    PSII_GL(PFNGLDRAWARRAYSINSTANCEDPROC,glDrawArraysInstanced);
    PSII_GL(PFNGLFRAMEBUFFERTEXTURE2DPROC,glFramebufferTexture2D);
    PSII_GL(PFNGLGENVERTEXARRAYSPROC,glGenVertexArrays);
    PSII_GL(PFNGLBINDVERTEXARRAYPROC,glBindVertexArray);
    PSII_GL(PFNGLDELETEVERTEXARRAYSPROC,glDeleteVertexArrays);
    PSII_GL(PFNGLACTIVETEXTUREPROC,glActiveTexture);
    PSII_GL(PFNGLBINDSAMPLERPROC,glBindSampler);
    PSII_GL(PFNGLBINDBUFFERPROC,glBindBuffer);
    PSII_GL(PFNGLGENBUFFERSPROC,glGenBuffers);
    PSII_GL(PFNGLBUFFERDATAPROC,glBufferData);
    PSII_GL(PFNGLDELETEBUFFERSPROC,glDeleteBuffers);
    PSII_GL(PFNGLVERTEXATTRIBPOINTERPROC,glVertexAttribPointer);
    PSII_GL(PFNGLENABLEVERTEXATTRIBARRAYPROC,glEnableVertexAttribArray);
    PSII_GL(PFNGLGENFRAMEBUFFERSPROC,glGenFramebuffers);
    PSII_GL(PFNGLBINDFRAMEBUFFERPROC,glBindFramebuffer);
    PSII_GL(PFNGLDELETEFRAMEBUFFERSPROC,glDeleteFramebuffers);
    PSII_GL(PFNGLCHECKFRAMEBUFFERSTATUSPROC,glCheckFramebufferStatus);
    PSII_GL(PFNGLFRAMEBUFFERRENDERBUFFERPROC,glFramebufferRenderbuffer);
    PSII_GL(PFNGLBLITFRAMEBUFFERPROC,glBlitFramebuffer);
    PSII_GL(PFNGLGENRENDERBUFFERSPROC,glGenRenderbuffers);
    PSII_GL(PFNGLBINDRENDERBUFFERPROC,glBindRenderbuffer);
    PSII_GL(PFNGLDELETERENDERBUFFERSPROC,glDeleteRenderbuffers);
    PSII_GL(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC,glRenderbufferStorageMultisample);
#undef PSII_GL
    // The oldest functions come the same way, so the player does not have
    // to link OpenGL when this pass is never used.
#define PSII_GL(name) decltype(&::name) name=load<decltype(&::name)>(#name)
    PSII_GL(glGetIntegerv);
    PSII_GL(glGetError);
    PSII_GL(glDisable);
    PSII_GL(glEnable);
    PSII_GL(glBlendFunc);
    PSII_GL(glColorMask);
    PSII_GL(glGenTextures);
    PSII_GL(glBindTexture);
    PSII_GL(glDeleteTextures);
    PSII_GL(glTexParameteri);
    PSII_GL(glTexImage2D);
    PSII_GL(glTexSubImage2D);
    PSII_GL(glPixelStorei);
    PSII_GL(glViewport);
    PSII_GL(glDrawArrays);
    PSII_GL(glGetString);
    PSII_GL(glIsEnabled);
    PSII_GL(glClearColor);
    PSII_GL(glClear);
    PSII_GL(glGetFloatv);
    PSII_GL(glGetBooleanv);
    PSII_GL(glDepthMask);
    PSII_GL(glDepthFunc);
    PSII_GL(glScissor);
#undef PSII_GL
    PFNGLBLENDFUNCSEPARATEPROC glBlendFuncSeparate=load<PFNGLBLENDFUNCSEPARATEPROC>("glBlendFuncSeparate");
    // OpenGL ES 3, the kind phones have. Desktop OpenGL everywhere else.
    const bool es=std::strstr(reinterpret_cast<const char*>(glGetString(GL_VERSION)),"OpenGL ES")!=nullptr;
#define PSII_GL(name) decltype(&::name) name=es?nullptr:load<decltype(&::name)>(#name)
    PSII_GL(glPushAttrib);
    PSII_GL(glPopAttrib);
    PSII_GL(glPushClientAttrib);
    PSII_GL(glPopClientAttrib);
#undef PSII_GL
    using Invalidate=void(APIENTRY*)(GLenum,GLsizei,const GLenum*);
    Invalidate glInvalidateFramebuffer=es?load<Invalidate>("glInvalidateFramebuffer"):nullptr;
    // A phone draws in small tiles and copies them to memory and back. Say
    // what nobody will read again.
    void forget(GLenum target,std::initializer_list<GLenum> parts) {
        if(es) glInvalidateFramebuffer(target,GLsizei(parts.size()),parts.begin());
    }
    // The game's colors are ARGB words. ES cannot read that order, so the
    // texture bound now swaps red and blue whenever it is read.
    GLenum argb() const {return es?GL_RGBA:GL_BGRA;}
    GLenum words() const {return es?GL_UNSIGNED_BYTE:GL_UNSIGNED_INT_8_8_8_8_REV;}
    void swapped() {
        if(!es) return;
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_R,GL_BLUE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_B,GL_RED);
    }
    PFNGLGETGRAPHICSRESETSTATUSARBPROC reset_status{};
    GLuint spare{};                 // four unused numbers

    // For shaders that build their corners from gl_VertexID alone. SDL's kind
    // of context may draw nothing before OpenGL 4.3 unless the first attribute
    // has an array. No shader reads it. Leaves the new object bound.
    GLuint no_vertices() {
        GLuint id{};
        glGenVertexArrays(1,&id);
        glBindVertexArray(id);
        glBindBuffer(GL_ARRAY_BUFFER,spare);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,1,GL_FLOAT,GL_FALSE,0,nullptr);
        return id;
    }

    // SDL remembers what it last asked OpenGL for and skips repeats. Leave
    // each value as we found it, including on the way out of a failure.
    struct Borrow {
        Gl& g;
        GLint program{},vertices{},read{},drawn{},render{},array{},unpack{},sampler{},unit{};
        // ES has no stack for these. SDL uses the first few textures at most.
        static constexpr GLenum switches[]{GL_BLEND,GL_SCISSOR_TEST,GL_DEPTH_TEST,GL_CULL_FACE,GL_STENCIL_TEST,GL_DITHER};
        static constexpr GLenum stores[]{GL_UNPACK_ALIGNMENT,GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS};
        static constexpr int units=6;
        bool on[std::size(switches)]{};
        GLint textures[units]{},store[std::size(stores)]{},view[4]{},box[4]{},mix[4]{};
        GLfloat clear[4]{};
        GLboolean paint[4]{},deep{};
        GLint depth{};
        void remember() {
            for(std::size_t i=0;i<std::size(switches);++i) on[i]=g.glIsEnabled(switches[i]);
            for(std::size_t i=0;i<std::size(stores);++i) g.glGetIntegerv(stores[i],&store[i]);
            for(int i=0;i<units;++i) {
                g.glActiveTexture(GL_TEXTURE0+i);
                g.glGetIntegerv(GL_TEXTURE_BINDING_2D,&textures[i]);
            }
            g.glGetIntegerv(GL_VIEWPORT,view);
            g.glGetIntegerv(GL_SCISSOR_BOX,box);
            const GLenum parts[]{GL_BLEND_SRC_RGB,GL_BLEND_DST_RGB,GL_BLEND_SRC_ALPHA,GL_BLEND_DST_ALPHA};
            for(int i=0;i<4;++i) g.glGetIntegerv(parts[i],&mix[i]);
            g.glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);
            g.glGetBooleanv(GL_COLOR_WRITEMASK,paint);
            g.glGetBooleanv(GL_DEPTH_WRITEMASK,&deep);
            g.glGetIntegerv(GL_DEPTH_FUNC,&depth);
        }
        void restore() {
            for(std::size_t i=0;i<std::size(switches);++i) on[i]?g.glEnable(switches[i]):g.glDisable(switches[i]);
            for(std::size_t i=0;i<std::size(stores);++i) g.glPixelStorei(stores[i],store[i]);
            for(int i=0;i<units;++i) {
                g.glActiveTexture(GL_TEXTURE0+i);
                g.glBindTexture(GL_TEXTURE_2D,textures[i]);
            }
            g.glViewport(view[0],view[1],view[2],view[3]);
            g.glScissor(box[0],box[1],box[2],box[3]);
            g.glBlendFuncSeparate(mix[0],mix[1],mix[2],mix[3]);
            g.glClearColor(clear[0],clear[1],clear[2],clear[3]);
            g.glColorMask(paint[0],paint[1],paint[2],paint[3]);
            g.glDepthMask(deep);
            g.glDepthFunc(depth);
        }
        explicit Borrow(Gl& gl):g(gl) {
            g.glGetIntegerv(GL_CURRENT_PROGRAM,&program);
            g.glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vertices);
            g.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
            g.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&drawn);
            g.glGetIntegerv(GL_RENDERBUFFER_BINDING,&render);
            g.glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);
            g.glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
            g.glGetIntegerv(GL_ACTIVE_TEXTURE,&unit);
            if(g.es) remember();
            else {
                g.glPushAttrib(GL_ALL_ATTRIB_BITS);
                g.glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
            }
            g.glActiveTexture(GL_TEXTURE0);
            g.glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
            g.glBindSampler(0,0);
            g.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
            for(auto off:switches) g.glDisable(off);
            if(!g.es) for(auto off:{GL_ALPHA_TEST,GL_FRAMEBUFFER_SRGB,GL_COLOR_LOGIC_OP}) g.glDisable(off);
            g.glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        }
        ~Borrow() {
            g.glBindSampler(0,sampler);
            g.glBindVertexArray(vertices);
            g.glUseProgram(program);
            g.glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawn);
            g.glBindRenderbuffer(GL_RENDERBUFFER,render);
            if(g.es) restore();
            else {
                g.glPopClientAttrib();
                g.glPopAttrib();
            }
            g.glBindBuffer(GL_ARRAY_BUFFER,array);
            g.glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
            g.glActiveTexture(unit);
        }
    };

    bool clean() const {
        // A dead context can report errors forever. Never wait for quiet.
        bool ok=true;
        for(int i=0;i<16 && glGetError()!=GL_NO_ERROR;++i) ok=false;
        return ok;
    }
    GLuint shader(GLenum kind,const char* source) {
        const auto id=glCreateShader(kind);
        static constexpr std::string_view head="#version 330 core\n";
        const char* parts[]{es?"#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n":head.data(),
                            source+head.size()};
        if(std::string_view(source).substr(0,head.size())!=head) throw std::logic_error("Shader without its version");
        glShaderSource(id,2,parts,nullptr);
        glCompileShader(id);
        GLint ok{};
        glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(ok) return id;
        std::array<char,1024> log{};
        glGetShaderInfoLog(id,log.size()-1,nullptr,log.data());
        glDeleteShader(id);
        throw std::runtime_error(std::string("Shader rejected: ")+log.data());
    }
    GLuint link(const char* vertex,const char* fragment) {
        const auto v=shader(GL_VERTEX_SHADER,vertex);
        GLuint f{};
        try {f=shader(GL_FRAGMENT_SHADER,fragment);}
        catch(...) {glDeleteShader(v);throw;}
        const auto program=glCreateProgram();
        glAttachShader(program,v);
        glAttachShader(program,f);
        glLinkProgram(program);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok{};
        glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if(ok) return program;
        std::array<char,1024> log{};
        glGetProgramInfoLog(program,log.size()-1,nullptr,log.data());
        glDeleteProgram(program);
        throw std::runtime_error(std::string("Shader link rejected: ")+log.data());
    }
    explicit Gl(SDL_Renderer* r):renderer(r),window(SDL_RenderGetWindow(r)),context(SDL_GL_GetCurrentContext()) {}
    Gl(const Gl&)=delete;
    Gl& operator=(const Gl&)=delete;
};
} // namespace psii::app
