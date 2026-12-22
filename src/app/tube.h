// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/gl.h"

namespace psii::app {
// A cathode ray tube in three small steps: the signal of each line, the
// light scattered in the glass and the beam behind its phosphors. Use it
// only while its context is current and the caller has borrowed it.
class TubeView {
public:
    struct Frame {
        int width{},height{};
        SDL_Rect dest;          // the 320 x 224 picture
        bool television{};      // softer color and coarser phosphors
        bool whole{};           // the scene also fills the borders
    };
    explicit TubeView(Gl&);
    ~TubeView();
    TubeView(const TubeView&)=delete;
    TubeView& operator=(const TubeView&)=delete;
    // The console's own picture, and black around it.
    void flat(GLuint picture,const Frame&,GLuint screen);
    // Whatever is on the given surface. Outside the picture turns black.
    void scene(const Frame&,GLuint screen);
private:
    struct Surface {GLuint texture{},target{};int width{},height{};};
    Gl& gl;
    GLuint signal{},scatter{},beam{};
    Surface copy{},lines{},glow[2]{};
    void size(Surface&,int w,int h,GLint inside);
    void draw(GLuint source,const Frame&,GLuint screen,bool scene);
    void release();
};
} // namespace psii::app
