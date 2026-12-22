// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/battle_scene.h"

namespace psii::app {
struct Vec3 {float x{},y{},z{};};
inline Vec3 operator*(Vec3 v,float s) {return {v.x*s,v.y*s,v.z*s};}

// Everything the 3D view shows, as plain numbers. The floor is y=0, the
// original camera stands at (0,1,0) looking along z, and at that spot
// every figure covers exactly its original pixels.
namespace space {
constexpr float focal=260,horizon=38;
inline float x(float px,float z) {return (px-160)*z/focal;}
inline float y(float px,float z) {return 1-(px-horizon)*z/focal;}
// Where something stands whose feet touch this line of the picture.
inline float ground(float px) {return focal/(px-horizon);}
}

struct Stage {
    struct Camera {float x{},y=1,z{},look{},shift{};} camera;
    struct Light {Vec3 at;float power{};Vec3 color;};
    struct Wave {float x{},z{},age=9,power{};Vec3 color;};
    struct Shadow {float x{},z{},strength{},width=1;};
    struct Sprite {
        Picture picture;
        float px{},py{},z{};            // original corner and chosen depth
        float dx{},thickness{},alpha=1,reflection{};
        int layers{};
        bool glowing{};                 // gives light instead of receiving it
        Vec3 flash;
        float flashing{};
        std::array<float,4> fade{};     // soft left, top, right, bottom edges
        float built=1;                  // below 1 it is still assembling
        bool nearby{};                  // a party member close to the camera
        bool sheer{};                   // black pixels vanish into a black sky
    };
    struct Burst {Picture picture;float px{},py{},z{},age{};Vec3 wind,color;};
    struct Sparks {Vec3 at;float age{},life{},speed{},rise{},fall{},size{};Vec3 color,hot;int count{};};
    struct Glow {Vec3 at;float size{};Vec3 color;};
    std::array<Light,4> lights{};
    std::array<Wave,6> waves{};
    std::array<Shadow,8> shadows{};
    std::vector<Sprite> sprites;        // far to near
    std::vector<Burst> bursts;
    std::vector<Sparks> sparks;
    std::vector<Glow> glows;
    Vec3 jolt;                          // the shake of a blow
    float time{},white{},level=1,red{},sky=1;
    Vec3 back;
    bool steady=true;                   // no fade in progress
    // The last battle has a sky of its own. Null until it has been seen.
    std::shared_ptr<const std::array<std::uint32_t,320*224>> scenery;
};

// Turns the pictures of one battle into a staged scene. Pure arithmetic:
// the same pictures always give the same scene.
class Director {
public:
    // frames is game time since the last picture, seconds is real time.
    const Stage& update(const BattlePicture&,unsigned frames,float seconds,bool calm);
    void reset() {*this=Director{};}
    const Stage& stage() const {return now;}
private:
    struct Foe {
        bool here{},gone{};
        unsigned hit{},missing{};
        float z{},age=99;
        Figure last;
        Vec3 color;
    };
    Stage now;
    std::array<Foe,8> foes{};
    std::array<unsigned,8> member_hit{};
    std::array<std::uint64_t,64> effect_seen{};
    Stage::Camera speed{};
    bool started{},acting{};
    float arrived{},shake{},hold{},action{},red{},red_x{},hand{};
    int side=-1;
    unsigned actor{},wave_at{};
    Stage::Camera aim{};
    Vec3 blow;                          // color of the latest effect
    float blow_age=9;
    void wave(float x,float z,float power,Vec3 color);
    void light(Vec3 at,float power,Vec3 color);
    void sparks(Stage::Sparks);
};

// One of everything, to get the drawing code ready before play needs it.
Stage rehearsal();
} // namespace psii::app
