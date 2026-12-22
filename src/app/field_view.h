// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/field_scene.h"
#include "app/gl.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace psii::app {
// Draws an exploration scene with OpenGL. It decides nothing about it. Use
// it only while its context is current and the caller has borrowed it.
class FieldView {
public:
    struct Frame {
        int width{},height{};
        SDL_Rect dest;                  // where the flat picture would go
        float depth=1;                  // 0 flat, 1 full
        bool high=true;
    };
    explicit FieldView(Gl&);
    ~FieldView();
    FieldView(const FieldView&)=delete;
    FieldView& operator=(const FieldView&)=delete;
    // Fills dest on the given surface. The rest is left as it was.
    void draw(const FieldPicture&,const Frame&,GLuint screen);
private:
    enum Kind { Sheet,Ground,Solid,Figure,Cover,Cast,CastFigure,Blur,Down,Up,Final,Count };
    struct Program {
        GLuint id{};
        std::unordered_map<std::string,GLint> places;
    };
    struct Surface {GLuint texture{},target{};int width{},height{};};
    Gl& gl;
#define PSII_GL(T,name) T name=Gl::load<T>(#name)
    PSII_GL(PFNGLGENBUFFERSPROC,glGenBuffers);
    PSII_GL(PFNGLBUFFERDATAPROC,glBufferData);
    PSII_GL(PFNGLDELETEBUFFERSPROC,glDeleteBuffers);
    PSII_GL(PFNGLVERTEXATTRIBPOINTERPROC,glVertexAttribPointer);
    PSII_GL(PFNGLENABLEVERTEXATTRIBARRAYPROC,glEnableVertexAttribArray);
    PSII_GL(PFNGLVERTEXATTRIBDIVISORPROC,glVertexAttribDivisor);
    PSII_GL(PFNGLGENERATEMIPMAPPROC,glGenerateMipmap);
#undef PSII_GL
#define PSII_GL(name) decltype(&::name) name=Gl::load<decltype(&::name)>(#name)
    PSII_GL(glDepthFunc);
    PSII_GL(glDepthMask);
    PSII_GL(glClear);
    PSII_GL(glClearColor);
#undef PSII_GL
    std::array<Program,Count> programs{};
    Program* current{};
    GLuint empty{},pieces{},buffer{};
    GLsizei count{};
    // The drawn map, the ground, the second plane, the figures, the palette,
    // the light that pools and lamps spill, and the pipes ready to round.
    enum Art { Drawn,Floor,Plane,People,Inks,Spill,Round,Relief,Arts };
    std::array<GLuint,Arts> art{};
    std::array<Surface,5> shadow{};
    std::vector<Surface> glow;
    GLuint samples{},depths{},many{};
    int width{},height{},sampling=-1;
    std::uint64_t shape{},cover{},cover_look{};
    std::array<std::uint8_t,512*256> people{};
    std::array<std::array<int,2>,80> where{};

    GLint at(const char* name);
    void set(const char*,float);
    void set(const char*,int);
    void set(const char*,float,float);
    void set(const char*,float,float,float);
    void set(const char*,float,float,float,float);
    void use(Kind);
    void bind(const char* name,int unit,GLuint texture);
    void image(Art,int w,int h,GLint inside,GLenum format,const void* pixels);
    Surface surface(int w,int h,GLint inside,GLenum type);
    void drop(Surface&);
    void sizes(int w,int h,int samples_);
    void send(const FieldPicture&);
    void quad(int copies=1);
    void release();
};
} // namespace psii::app
