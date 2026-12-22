// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <cstdint>
#include <memory>
#include <span>

namespace psii::app {
struct Stage;
struct FieldPicture;
// Standard is the renderer the player has always used. Shaders is SDL's
// OpenGL renderer with a 3.3 context, so our own passes can share its frame.
enum class Backend { Standard, Shaders, Software };

// SDL may recreate the native window to add OpenGL. The SDL_Window, its
// place on screen and the audio device survive. Null leaves SDL's error set.
SDL_Renderer* create_renderer(SDL_Window*,Backend);

// Draws with OpenGL between SDL's own commands and puts back every state
// that SDL remembers. Create and destroy it while its renderer exists.
class ShaderPass {
    struct Pass;
    std::unique_ptr<Pass> gl;
public:
    explicit ShaderPass(SDL_Renderer*);
    ~ShaderPass();
    ShaderPass(const ShaderPass&)=delete;
    ShaderPass& operator=(const ShaderPass&)=delete;
    // Cover the window with the game picture at dest and black around it.
    // False means nothing on screen can be trusted and SDL must be rebuilt.
    bool draw(std::span<const std::uint32_t,320*224> picture,SDL_Rect dest);
    // Fill the window with a staged battle. A depth of zero reproduces the
    // flat original. The windows of the game are drawn later, by SDL.
    bool draw(const Stage&,SDL_Rect dest,float depth,bool high);
    // The same for exploration. It fills dest and leaves the rest alone.
    bool draw(const FieldPicture&,SDL_Rect dest,float depth,bool high);
    // The flat picture as a tube shows it, with black around it.
    bool tube(std::span<const std::uint32_t,320*224> picture,SDL_Rect dest,bool television);
    // The same for a scene already in the window. A battle also fills the
    // borders. Draw anything that has to stay sharp afterwards.
    bool tube(SDL_Rect dest,bool television,bool whole);
    // Reports a graphics driver that reset underneath us.
    bool lost();
};
} // namespace psii::app
