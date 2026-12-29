// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/battle_stage.h"
#include "app/gl.h"
#include <string_view>
#include <unordered_map>
#include <vector>

namespace psii::app {
// Draws a stage with OpenGL. It decides nothing about the battle. Use it
// only while its context is current and the caller has borrowed it.
class BattleView {
public:
    struct Frame {
        int width{},height{};
        SDL_Rect dest;                  // where the flat picture would go
        float depth=1;                  // 0 flat, 1 full
        bool high=true;
        SDL_Rect screen;                // where the finished scene goes, from the bottom
    };
    explicit BattleView(Gl&);
    ~BattleView();
    BattleView(const BattleView&)=delete;
    BattleView& operator=(const BattleView&)=delete;
    void scene(const Stage&,const Frame&);
    void finish(const Stage&,const Frame&,GLuint scene,GLuint screen);
private:
    enum Kind { Sky,Scenery,Floor,Figure,Pieces,Spark,Halo,Dust,Down,Up,Final,Count };
    struct Program {
        GLuint id{};
        std::unordered_map<std::string_view,GLint> places;
    };
    struct Skin {GLuint texture{};std::uint64_t used{};bool steady{};};
    struct Level {GLuint texture{},target{};int width{},height{};};
    Gl& gl;
    std::array<Program,Count> programs{};
    std::unordered_map<std::uint64_t,Skin> colors,reliefs;
    std::vector<Level> levels;
    GLuint scenery{};
    std::shared_ptr<const std::array<std::uint32_t,320*224>> scenery_seen;
    int scenery_ground{};
    std::uint64_t drawn{};
    Program* current{};
    // This frame's camera and lights, ready for the shaders.
    Stage::Camera camera;
    float turn[2]{},lens[4]{},lens2[2]{},horizon{};
    float light_at[16]{},light_color[12]{};
    int light_count{};

    GLint at(const char* name);
    void set(const char*,float);
    void set(const char*,int);
    void set(const char*,float,float);
    void set(const char*,float,float,float,float);
    void set(const char*,Vec3);
    void use(Kind,bool lit=false,float strength=1);
    void skin(const Cutout&,bool steady);
    void prune(std::unordered_map<std::uint64_t,Skin>&);
    void figure(const Stage::Sprite&,float k,bool mirrored,float alpha);
    void pieces(const Cutout&,float px,float py,float z,float progress,bool leaving,Vec3 wind,Vec3 glow,float alpha,
                const std::array<float,4>& fade);
    void chain(int width,int height);
    void release();
};
} // namespace psii::app
