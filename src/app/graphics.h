// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace psii::app {
struct Stage;
struct FieldPicture;
// Phones draw with OpenGL ES 3 and computers with OpenGL 3.3. A test can ask a
// computer for the kind of a phone. A scene is never taller than the limit
// there, counted in the height of the 320 x 224 picture. The finished scene is
// then enlarged to its place. Zero means no limit.
#ifdef __ANDROID__
inline constexpr bool mobile=true;
inline int scene_limit=672;
#else
inline bool mobile=false;
inline int scene_limit=0;
#endif
// Standard is the renderer the player has always used. Shaders is SDL's
// OpenGL renderer in the version above, so our own passes can share its frame.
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
    // Fill the window, or just the room given, with a staged battle. A depth
    // of zero reproduces the flat original. The windows of the game are drawn
    // later, by SDL.
    bool draw(const Stage&,SDL_Rect dest,float depth,bool high,std::optional<SDL_Rect> room={});
    // The same for exploration. It fills dest and leaves the rest alone.
    bool draw(const FieldPicture&,SDL_Rect dest,float depth,bool high);
    // The flat picture as a tube shows it, with black around it.
    bool tube(std::span<const std::uint32_t,320*224> picture,SDL_Rect dest,bool television);
    // The same for a scene already in the window. A battle also fills the
    // borders. Draw anything that has to stay sharp afterwards.
    bool tube(SDL_Rect dest,bool television,bool whole);
    // Some phones refuse the surface that the High quality needs. Everything
    // is drawn in Light there.
    bool fine() const;
    std::string driver() const;     // its name and version, for a report
    // Reports a graphics driver that reset underneath us.
    bool lost();
};
} // namespace psii::app
